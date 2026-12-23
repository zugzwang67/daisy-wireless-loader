// XIAO ESP32-S3 reset, request transistor, and UART tests.
// Use the 10-second request test with its collector on a dummy load.
// Build for XIAO ESP32S3 with USB CDC on boot enabled.

#include <Arduino.h>
#include <driver/gpio.h>
#include "daisy_update_link.h"

constexpr gpio_num_t resetTestPin = GPIO_NUM_1;    // XIAO D0
constexpr gpio_num_t requestTestPin = GPIO_NUM_2;  // XIAO D1
constexpr unsigned long measurementTimeMs = 10000;
constexpr unsigned long resetPulseMs = 50;
constexpr unsigned long uartBaud = 115200;
constexpr int uartReceivePin = 44;  // XIAO D7
constexpr int uartTransmitPin = 43; // XIAO D6
HardwareSerial daisyUart(1);

bool testActive = false;
unsigned long testStartedAt = 0;

void releaseOutputs() {
  gpio_set_level(resetTestPin, 0);
  gpio_set_level(requestTestPin, 0);
  testActive = false;
}

void startTest(gpio_num_t pin, const char* message) {
  releaseOutputs();
  gpio_set_level(pin, 1);
  testStartedAt = millis();
  testActive = true;
  Serial.println(message);
}

void discardUartInput() {
  while (daisyUart.available()) {
    daisyUart.read();
  }
}

int readUartByte(unsigned long startedAt, unsigned long timeoutMs) {
  int received = daisyUart.read();
  while (received < 0 && millis() - startedAt < timeoutMs) {
    delay(1);
    received = daisyUart.read();
  }
  return received;
}

int probeDaisy(uint8_t value, unsigned long timeoutMs) {
  discardUartInput();
  daisyUart.write(value);
  return readUartByte(millis(), timeoutMs);
}

void runDaisyResetTest() {
  releaseOutputs();
  if (probeDaisy(0xA6, 100) != 0xA6) {
    Serial.println("RESET FAIL: Daisy did not echo before the pulse. D0 stayed LOW.");
    return;
  }

  const unsigned long pulseStart = millis();
  gpio_set_level(resetTestPin, 1);
  delay(5);
  const int replyDuringReset = probeDaisy(0x37, 15);
  while (millis() - pulseStart < resetPulseMs) {
    delay(1);
  }
  gpio_set_level(resetTestPin, 0);

  for (unsigned attempt = 0; attempt < 40; ++attempt) {
    const uint8_t probe = static_cast<uint8_t>(0x70 + attempt);
    if (probeDaisy(probe, 50) == probe) {
      if (replyDuringReset < 0) {
        Serial.println("RESET PASS: Daisy echoed before, was silent during, and echoed again after the 50 ms pulse.");
      } else {
        Serial.println("RESET FAIL: Daisy sent data while D0 was HIGH. Check the reset wire.");
      }
      return;
    }
  }
  Serial.println("RESET FAIL: No echo after releasing D0. D0 is LOW.");
}

int readDaisyStartupReport() {
  constexpr char prefix[] = "D12=";
  constexpr size_t prefixLength = sizeof(prefix) - 1;
  constexpr unsigned long timeoutMs = 1500;
  const unsigned long startedAt = millis();
  size_t matched = 0;
  while (millis() - startedAt < timeoutMs) {
    const int received = readUartByte(startedAt, timeoutMs);
    if (received < 0) {
      break;
    }
    if (matched == prefixLength && (received == 'H' || received == 'L')) {
      if (readUartByte(startedAt, timeoutMs) == '\n') {
        return received;
      }
      matched = 0;
    } else if (matched < prefixLength && received == prefix[matched]) {
      ++matched;
    } else {
      matched = (received == prefix[0]) ? 1 : 0;
    }
  }
  return -1;
}

bool checkDaisyStartupRequest(bool assertRequest) {
  releaseOutputs();
  discardUartInput();
  gpio_set_level(requestTestPin, assertRequest);
  delay(5);
  gpio_set_level(resetTestPin, 1);
  delay(resetPulseMs);
  gpio_set_level(resetTestPin, 0);
  const int reportedLevel = readDaisyStartupReport();
  releaseOutputs();

  const char* requestState = assertRequest ? "asserted" : "released";
  if (reportedLevel < 0) {
    Serial.printf("REQUEST FAIL: no Daisy startup report with request %s.\n", requestState);
    return false;
  }
  const bool observedHigh = reportedLevel == 'H';
  Serial.printf("Request %s: Daisy read %s at startup.\n", requestState,
                observedHigh ? "HIGH" : "LOW");
  if (observedHigh == assertRequest) {
    Serial.println("REQUEST FAIL: Daisy read the wrong level at startup.");
    return false;
  }
  return true;
}

DaisyBootReport waitForAppStartup() {
  DaisyBootReport report;
  if (!checkDaisyStartupRequest(false)) {
    return report;
  }
  char line[64];
  size_t used = 0;
  const unsigned long startedAt = millis();
  while (millis() - startedAt < 2000) {
    const int byte = readUartByte(startedAt, 2000);
    if (byte < 0) {
      break;
    }
    if (byte == '\n') {
      line[used] = '\0';
      Serial.println(line);
      if (strcmp(line, "BOOT RESCUE") == 0) {
        report.state = DaisyBootState::rescue;
        return report;
      }
      if (used == 9 && strncmp(line, "BOOT ", 5) == 0
          && (line[5] == 'A' || line[5] == 'B') && line[6] == ' '
          && (strcmp(line + 7, "TR") == 0 || strcmp(line + 7, "OK") == 0)) {
        report.slot = line[5];
        report.trial = line[7] == 'T';
      }
      if (used > 10 && strncmp(line, "APP READY ", 10) == 0 && report.slot) {
        report.state = DaisyBootState::ready;
        snprintf(report.app, sizeof(report.app), "%s", line + 10);
        return report;
      }
      used = 0;
    } else if (used < sizeof(line) - 1) {
      line[used++] = static_cast<char>(byte);
    }
  }
  return report;
}

DaisyBootOutcome bootDaisyWithFallback() {
  DaisyBootReport boot = waitForAppStartup();
  if (boot.state != DaisyBootState::timeout) {
    return {boot, false};
  }
  Serial.println("APP TIMEOUT: XIAO is resetting Daisy for recovery.");
  return {waitForAppStartup(), true};
}

void bridgeFirmwareTransfer() {
  constexpr unsigned long idleTimeoutMs = 6000;
  uint8_t buffer[128];
  if (checkDaisyStartupRequest(true)) {
    unsigned long lastTraffic = millis();
    while (Serial && millis() - lastTraffic < idleTimeoutMs) {
      size_t count = 0;
      while (count < sizeof(buffer) && Serial.available()) {
        const int byte = Serial.read();
        if (byte < 0) {
          break;
        }
        buffer[count++] = static_cast<uint8_t>(byte);
      }
      if (count > 0) {
        daisyUart.write(buffer, count);
        lastTraffic = millis();
      }

      count = 0;
      while (count < sizeof(buffer) && daisyUart.available()) {
        const int byte = daisyUart.read();
        if (byte < 0) {
          break;
        }
        buffer[count++] = static_cast<uint8_t>(byte);
      }
      if (count > 0) {
        Serial.write(buffer, count);
        lastTraffic = millis();
      }
      delay(1);
    }
  }

  if (bootDaisyWithFallback().boot.state != DaisyBootState::timeout) {
    Serial.println("BRIDGE CLOSED");
  } else {
    Serial.println("BRIDGE FAIL: Daisy did not return to normal startup.");
  }
}

void runInstallRequestTest() {
  releaseOutputs();
  if (probeDaisy(0xB6, 100) != 0xB6) {
    Serial.println("REQUEST FAIL: Daisy did not echo before the test.");
    return;
  }
  if (checkDaisyStartupRequest(false) && checkDaisyStartupRequest(true)
      && checkDaisyStartupRequest(false)) {
    Serial.println("REQUEST PASS: Daisy sampled HIGH, LOW, HIGH across three boots.");
  }
}

void runUartEchoTest() {
  releaseOutputs();
  constexpr size_t packetSize = 64;
  constexpr unsigned packetCount = 20;
  constexpr unsigned long replyTimeoutMs = 250;
  discardUartInput();

  for (unsigned packet = 0; packet < packetCount; ++packet) {
    uint8_t bytes[packetSize];
    for (size_t i = 0; i < packetSize; ++i) {
      bytes[i] = static_cast<uint8_t>(i * 71 + packet * 31);
    }

    daisyUart.write(bytes, sizeof(bytes));
    daisyUart.flush();
    const unsigned long startedAt = millis();
    for (size_t i = 0; i < packetSize; ++i) {
      const int received = readUartByte(startedAt, replyTimeoutMs);
      if (received < 0) {
        Serial.printf("UART FAIL: packet %u timed out after %u of %u bytes\n",
                      packet + 1, unsigned(i), unsigned(packetSize));
        return;
      }
      if (received != bytes[i]) {
        Serial.printf("UART FAIL: packet %u byte %u expected %02X, got %02X\n",
                      packet + 1, unsigned(i + 1), unsigned(bytes[i]),
                      unsigned(received));
        return;
      }
    }
    delay(10);
    if (daisyUart.available()) {
      Serial.printf("UART FAIL: unexpected extra bytes after packet %u\n",
                    packet + 1);
      return;
    }
  }
  Serial.printf("UART PASS: %u packets, %u bytes matched at %lu baud (8N1)\n",
                packetCount, packetCount * unsigned(packetSize), uartBaud);
}

void setup() {
  releaseOutputs();
  gpio_set_direction(resetTestPin, GPIO_MODE_OUTPUT);
  gpio_set_direction(requestTestPin, GPIO_MODE_OUTPUT);
  Serial.begin(115200);
  daisyUart.begin(uartBaud, SERIAL_8N1, uartReceivePin, uartTransmitPin);
  startWifiUpdater();
}

void loop() {
  pollWifiUpdater();
  if (wifiUpdateBusy()) {
    delay(5);
    return;
  }

  if (testActive && millis() - testStartedAt >= measurementTimeMs) {
    releaseOutputs();
    Serial.println("Both outputs LOW. Collectors should read about 3.3 V.");
  }

  switch (Serial.read()) {
    case '1':
    case 'r':
      runDaisyResetTest();
      break;
    case '2':
      startTest(requestTestPin, "D1 HIGH for 10 seconds. Measure Q2 collector.");
      break;
    case '0':
      releaseOutputs();
      Serial.println("Both outputs LOW. Collectors should read about 3.3 V.");
      break;
    case '?':
      Serial.println("r = reset, 2 = request transistor meter test, i = install request at startup, 0 = release, u = UART echo, f = firmware transfer, b = boot app, w = Wi-Fi access.");
      break;
    case 'i':
      runInstallRequestTest();
      break;
    case 'u':
      runUartEchoTest();
      break;
    case 'f':
      bridgeFirmwareTransfer();
      break;
    case 'b':
      Serial.println(bootDaisyWithFallback().boot.state != DaisyBootState::timeout
                       ? "BOOT COMPLETE" : "BOOT FAIL");
      break;
    case 'w':
      printWifiUpdaterAccess();
      break;
  }
  delay(5);
}
