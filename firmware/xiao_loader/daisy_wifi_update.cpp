#include "daisy_update_link.h"
#include "daisy_update_page.h"

#include <Preferences.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_rom_crc.h>

namespace {
constexpr size_t maxImageSize = 256 * 1024;
constexpr size_t chunkSize = 128;
constexpr size_t maxPresetSize = 128 * 1024;
constexpr size_t minPresetSize = 64 + 4 * 64;
constexpr char wifiName[] = "Daisy-Updater";
constexpr char uploadHeader[] = "X-Daisy-Upload";
constexpr char tokenHeader[] = "X-Daisy-Pairing";
constexpr char localAddress[] = "192.168.4.1";
constexpr char pedalHostname[] = "daisy-pedal";

struct NetworkSettings {
  char ssid[33];
  char password[65];
};

enum class State { idle, busy, installed, rolledBack, recovery, failed };

struct Status {
  State state;
  char message[208];
  uint32_t transfer;
};

struct Upload {
  bool started = false;
  bool completed = false;
  size_t size = 0;
  int error = 0;
};

struct InstallResult {
  char slot = '\0';
  const char* error = nullptr;
};

WebServer server(80);
portMUX_TYPE statusLock = portMUX_INITIALIZER_UNLOCKED;
Status status{State::idle, "Ready for a firmware file.", 0};
Upload upload;
TaskHandle_t updaterTask = nullptr;
uint8_t* image = nullptr;
size_t imageSize = 0;
bool installingPresets = false;
uint32_t activeTransfer = 0;
String wifiPassword;
String pairingToken;
NetworkSettings network{};
bool joinRequested = false;
bool advertised = false;
bool webStarted = false;

Status getStatus() {
  portENTER_CRITICAL(&statusLock);
  const Status snapshot = status;
  portEXIT_CRITICAL(&statusLock);
  return snapshot;
}

void publish(State state, const char* message) {
  Status next{state, {}, activeTransfer};
  snprintf(next.message, sizeof(next.message), "%s", message);
  portENTER_CRITICAL(&statusLock);
  status = next;
  portEXIT_CRITICAL(&statusLock);
  Serial.println(message);
}

const char* stateName(State state) {
  switch (state) {
    case State::idle: return "idle";
    case State::busy: return "busy";
    case State::installed: return "installed";
    case State::rolledBack: return "rolled-back";
    case State::recovery: return "recovery";
    case State::failed: return "failed";
  }
  return "failed";
}

uint32_t littleEndian(const uint8_t* bytes) {
  return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8)
       | (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
}

void putLittleEndian(uint8_t* bytes, uint32_t value) {
  for (unsigned i = 0; i < 4; ++i) {
    bytes[i] = static_cast<uint8_t>(value >> (8 * i));
  }
}

bool readBytes(uint8_t* output, size_t size, unsigned long timeout) {
  const unsigned long started = millis();
  for (size_t i = 0; i < size; ++i) {
    const int byte = readUartByte(started, timeout);
    if (byte < 0) {
      return false;
    }
    output[i] = static_cast<uint8_t>(byte);
  }
  return true;
}

bool hasSramVectors() {
  if (upload.size < 8 || littleEndian(image) != 0x20020000) {
    return false;
  }
  const uint32_t entry = littleEndian(image + 4);
  return (entry & 1) && entry >= 0x24000008 && entry < 0x24000000 + upload.size;
}

InstallResult installImage() {
  publish(State::busy, "Starting the Daisy installer…");
  const char ready[] = "RX_READY_V2\n";
  uint8_t reply[chunkSize];
  if (!checkDaisyStartupRequest(true) || !readBytes(reply, sizeof(ready) - 1, 1500)
      || memcmp(reply, ready, sizeof(ready) - 1) != 0) {
    return {0, "Daisy did not enter its UART installer."};
  }

  publish(State::busy, "Sending firmware to Daisy over UART…");
  const uint32_t crc = esp_rom_crc32_le(0, image, imageSize);
  uint8_t header[12] = {'T', '3', 'K', '2'};
  putLittleEndian(header + 4, imageSize);
  putLittleEndian(header + 8, crc);
  daisyUart.write(header, sizeof(header));
  if (readUartByte(millis(), 1000) != 'A') {
    return {0, "Daisy rejected the transfer header."};
  }
  for (size_t offset = 0; offset < imageSize; offset += chunkSize) {
    const size_t length = min(chunkSize, imageSize - offset);
    daisyUart.write(image + offset, length);
    if (readUartByte(millis(), 1200) != 'A') {
      return {0, "Daisy stopped acknowledging the UART transfer."};
    }
  }
  if (!readBytes(reply, 9, 2000) || reply[0] != 'K'
      || littleEndian(reply + 1) != imageSize || littleEndian(reply + 5) != crc) {
    return {0, "Daisy reported a different image size or CRC."};
  }

  publish(State::busy, "Reading back the staged firmware…");
  for (size_t offset = 0; offset < imageSize; offset += chunkSize) {
    const size_t length = min(chunkSize, imageSize - offset);
    daisyUart.write('R');
    if (!readBytes(reply, length, 1200) || memcmp(reply, image + offset, length) != 0) {
      return {0, "Daisy's RAM readback differed from the uploaded file."};
    }
  }

  publish(State::busy, "Writing and verifying the inactive flash slot…");
  daisyUart.write('W');
  const int slot = readUartByte(millis(), 7500);
  if (slot != 'A' && slot != 'B') {
    return {0, "Daisy could not verify the flash write."};
  }
  daisyUart.write('Y');
  if (readUartByte(millis(), 1500) != 'P') {
    return {0, "Daisy did not acknowledge the trial-boot commit."};
  }
  return {static_cast<char>(slot), nullptr};
}

void installPresetBank() {
  while (daisyUart.available()) {
    daisyUart.read();
  }
  // Runtime preset protocol in preset_slots.h. The existing bootloader
  // protocol stays available for complete firmware images.
  daisyUart.write('N');
  if (readUartByte(millis(), 800) != 'P') {
    publish(State::failed, "Daisy is not running the wireless preset firmware.");
    return;
  }
  uint8_t header[8];
  putLittleEndian(header, imageSize);
  putLittleEndian(header + 4, esp_rom_crc32_le(0, image, imageSize));
  daisyUart.write(header, sizeof(header));
  if (readUartByte(millis(), 800) != 'A') {
    publish(State::failed, "Daisy rejected the preset bank size.");
    return;
  }
  publish(State::busy, "Sending presets to Daisy…");
  for (size_t offset = 0; offset < imageSize; offset += chunkSize) {
    daisyUart.write(image + offset, min(chunkSize, imageSize - offset));
    if (readUartByte(millis(), 1000) != 'A') {
      publish(State::failed, "Preset transfer was interrupted.");
      return;
    }
  }
  publish(State::busy, "Verifying and saving the presets…");
  const int result = readUartByte(millis(), 12000);
  if (result == 'I') {
    publish(State::installed, "Preset bank saved and active.");
  } else if (result == 'V') {
    publish(State::failed, "Daisy rejected the preset bank.");
  } else {
    publish(State::failed, "Daisy did not confirm the preset write. Resend the bank to retry.");
  }
}

void runUpdate(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (installingPresets) {
      installPresetBank();
      continue;
    }
    const InstallResult install = installImage();
    publish(State::busy, "Restarting Daisy and checking which app boots…");
    const DaisyBootOutcome outcome = bootDaisyWithFallback();
    const DaisyBootReport& boot = outcome.boot;
    char message[208];
    if (boot.state == DaisyBootState::ready && !outcome.retried
        && boot.trial && install.slot == boot.slot) {
      snprintf(message, sizeof(message), "Installed slot %c. Running %s.", boot.slot, boot.app);
      publish(State::installed, message);
    } else if (boot.state == DaisyBootState::ready && !boot.trial
               && install.slot && install.slot != boot.slot) {
      snprintf(message, sizeof(message),
               "Rolled back to slot %c. Running %s.", boot.slot, boot.app);
      publish(State::rolledBack, message);
    } else if (boot.state == DaisyBootState::rescue) {
      publish(State::recovery, "Daisy is in recovery. Upload a working firmware file to retry.");
    } else if (boot.state == DaisyBootState::ready) {
      snprintf(message, sizeof(message), "%s Daisy is running %s from slot %c.",
               install.error ? install.error : "The trial boot could not be confirmed.",
               boot.app, boot.slot);
      publish(State::failed, message);
    } else {
      publish(State::failed, "Daisy did not report ready after the recovery reset.");
    }
  }
}

bool localHost() {
  const String host = server.hostHeader();
  return server.client().localIP() == WiFi.softAPIP()
         && (host == localAddress || host == "192.168.4.1:80");
}

bool pairedClient() {
  if (pairingToken.length() != 32) return false;
  const String supplied = server.header(tokenHeader);
  if (supplied.length() != pairingToken.length()) return false;
  uint8_t different = 0;
  for (size_t i = 0; i < pairingToken.length(); ++i) {
    different |= supplied[i] ^ pairingToken[i];
  }
  return different == 0;
}

bool allowedUpload(bool bank) {
  return server.header(uploadHeader) == "1" && (bank ? pairedClient() : localHost());
}

void collectUpload(bool bank) {
  const HTTPUpload& part = server.upload();
  switch (part.status) {
    case UPLOAD_FILE_START:
      if (!allowedUpload(bank)) {
        upload.error = 403;
      } else if (wifiUpdateBusy()) {
        upload.error = 409;
      } else if (upload.started || part.name != (bank ? "preset" : "firmware")) {
        upload.error = 400;
      } else {
        upload.started = true;
      }
      break;
    case UPLOAD_FILE_WRITE:
      if (upload.started && !upload.error) {
        if (part.currentSize > (bank ? maxPresetSize : maxImageSize) - upload.size) {
          upload.error = 413;
        } else {
          memcpy(image + upload.size, part.buf, part.currentSize);
          upload.size += part.currentSize;
        }
      }
      break;
    case UPLOAD_FILE_END:
      upload.completed = part.totalSize == upload.size;
      break;
    case UPLOAD_FILE_ABORTED:
      upload.error = 400;
      break;
  }
}

void finishUpload(bool bank) {
  int result = upload.error;
  if (!allowedUpload(bank)) {
    result = 403;
  }
  const bool validImage = bank
      ? upload.size >= minPresetSize && littleEndian(image) == 0x504D414E
        && littleEndian(image + 4) == 2 && littleEndian(image + 8) == 4
      : hasSramVectors();
  if (!result && (!upload.started || !upload.completed || !validImage)) {
    result = 400;
  }
  if (result) {
    const char* message = bank ? "Select one four-slot NAMP v2 preset bank."
                               : "Select one valid Daisy BOOT_SRAM firmware file.";
    if (result == 403) message = bank ? "Check your pedal pairing code."
                                      : "Open the upload page from the Daisy-Updater Wi-Fi network.";
    if (result == 409) message = "An update is already in progress.";
    if (result == 413) message = bank ? "The preset bank exceeds 128 KiB." : "The firmware exceeds 256 KiB.";
    server.send(result, "text/plain", message);
    return;
  }

  imageSize = upload.size;
  installingPresets = bank;
  ++activeTransfer;
  publish(State::busy, "Upload received. Starting update…");
  server.sendHeader("X-Daisy-Transfer", String(activeTransfer));
  server.send(202, "text/plain", "Upload received.");
  xTaskNotifyGive(updaterTask);
}

String savedCode(const char* name, size_t bytes) {
  Preferences preferences;
  const bool opened = preferences.begin("daisy-updater");
  String password = opened ? preferences.getString(name) : String();
  if (password.length() != 2 * bytes) {
    uint8_t random[16];
    esp_fill_random(random, bytes);
    char generated[33];
    for (size_t i = 0; i < bytes; ++i) {
      snprintf(generated + 2 * i, 3, "%02x", unsigned(random[i]));
    }
    password = generated;
    if (opened) {
      preferences.putString(name, password);
    }
  }
  return password;
}

void sendState() {
  const Status snapshot = getStatus();
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Daisy-Transfer", String(snapshot.transfer));
  server.send(200, "text/plain; charset=utf-8",
              String(stateName(snapshot.state)) + '\n' + snapshot.message + '\n');
}

void sendNetworkSettings() {
  if (!localHost()) {
    server.send(403, "text/plain", "Use the Daisy-Updater Wi-Fi network.");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  const String address = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "";
  server.send(200, "text/plain; charset=utf-8", address + '\n' + pairingToken + '\n');
}

void configureNetwork() {
  if (!localHost() || server.header(uploadHeader) != "1") {
    server.send(403, "text/plain", "Use the Daisy-Updater Wi-Fi network.");
    return;
  }
  if (wifiUpdateBusy()) {
    server.send(409, "text/plain", "Wait for the current upload to finish.");
    return;
  }
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 63
      || (password.length() && password.length() < 8)) {
    server.send(400, "text/plain", "Enter a Wi-Fi name and password.");
    return;
  }
  NetworkSettings next{};
  ssid.toCharArray(next.ssid, sizeof(next.ssid));
  password.toCharArray(next.password, sizeof(next.password));
  Preferences settings;
  if (!settings.begin("daisy-updater")
      || settings.putBytes("lan", &next, sizeof(next)) != sizeof(next)) {
    server.send(500, "text/plain", "Could not save the Wi-Fi settings.");
    return;
  }
  network = next;
  joinRequested = true;
  server.send(202, "text/plain", "Wi-Fi settings saved. The pedal is connecting.");
}

void pollNetwork() {
  if (joinRequested && !wifiUpdateBusy()) {
    joinRequested = false;
    WiFi.disconnect();
    WiFi.begin(network.ssid, network.password);
  }
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !advertised) {
    advertised = MDNS.begin(pedalHostname);
    if (advertised) MDNS.addService("http", "tcp", 80);
  } else if (!connected && advertised) {
    MDNS.end();
    advertised = false;
  }
}
} // namespace

bool wifiUpdateBusy() {
  return getStatus().state == State::busy;
}

void startWifiUpdater() {
  image = static_cast<uint8_t*>(ps_malloc(maxImageSize));
  if (!image) {
    Serial.println("Wi-Fi updater needs 256 KiB of PSRAM.");
    return;
  }
  WiFi.persistent(false);
  WiFi.setHostname(pedalHostname);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(true);
  wifiPassword = savedCode("ap-pass", 8);
  pairingToken = savedCode("pair-code", 16);
  if (!WiFi.softAP(wifiName, wifiPassword.c_str(), 1, false, 2)
      || xTaskCreate(runUpdate, "daisy-update", 6144, nullptr, 1, &updaterTask) != pdPASS) {
    WiFi.mode(WIFI_OFF);
    free(image);
    image = nullptr;
    Serial.println("Wi-Fi updater could not start.");
    return;
  }
  Preferences settings;
  if (settings.begin("daisy-updater", true)
      && settings.getBytes("lan", &network, sizeof(network)) == sizeof(network)) {
    network.ssid[sizeof(network.ssid) - 1] = '\0';
    network.password[sizeof(network.password) - 1] = '\0';
    joinRequested = network.ssid[0] != '\0';
  }
  const char* headers[] = {uploadHeader, tokenHeader};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, [] {
    if (!localHost()) {
      server.send(403, "text/plain", "Use http://192.168.4.1/");
      return;
    }
    server.sendHeader("Content-Security-Policy",
        "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
        "connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", daisyUpdatePage);
  });
  server.on("/status", HTTP_GET, [] {
    if (!localHost()) {
      server.send(403, "text/plain", "Use http://192.168.4.1/");
      return;
    }
    sendState();
  });
  server.on("/network", HTTP_GET, sendNetworkSettings);
  server.on("/network", HTTP_POST, configureNetwork);
  server.on("/update", HTTP_POST, [] { finishUpload(false); }, [] { collectUpload(false); });
  server.on("/presets", HTTP_POST, [] { finishUpload(true); }, [] { collectUpload(true); });
  server.on("/presets/status", HTTP_GET, [] {
    if (pairedClient()) {
      sendState();
    } else {
      server.send(403, "text/plain", "Check your pedal pairing code.");
    }
  });
  server.begin();
  webStarted = true;
}

void printWifiUpdaterAccess() {
  if (webStarted) {
    Serial.printf("Wi-Fi SSID: %s\nWi-Fi password: %s\nOpen: http://%s/\n",
                  wifiName, wifiPassword.c_str(), localAddress);
  } else {
    Serial.println("Wi-Fi updater is unavailable.");
  }
}

void pollWifiUpdater() {
  if (webStarted) {
    upload = {};
    server.handleClient();
    pollNetwork();
  }
}
