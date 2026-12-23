#include "bench_uart.h"
#include "update_slots.h"
#include <algorithm>
#include <cstring>

using daisy::DaisySeed;
using daisy::QSPIHandle;
using daisy::UartHandler;

namespace {
using namespace update;

constexpr size_t chunkSize = 128;
constexpr uint32_t chunkTimeoutMs = 1000;
uint8_t DSY_SDRAM_BSS stagedImage[maxSize];

struct Slots {
    int confirmed = -1;
    int pending = -1;
    uint32_t generation = 0;
};

const uint8_t* flashImage(QSPIHandle& flash, unsigned slot) {
    return static_cast<const uint8_t*>(flash.GetData(slotOffsets[slot] + imageOffset));
}

Slots scanSlots(QSPIHandle& flash) {
    Slots slots;
    uint32_t confirmedGeneration = 0;
    uint32_t pendingGeneration = 0;
    const auto* owner = static_cast<const uint8_t*>(flash.GetData(reservation));
    if (readLittleEndian(owner) != set) {
        return slots;
    }
    for (unsigned slot = 0; slot < 2; ++slot) {
        const Manifest manifest = readManifest(flash, slot);
        if (!validManifest(manifest)) {
            continue;
        }
        slots.generation = std::max(slots.generation, manifest.generation);
        const uint8_t* image = flashImage(flash, slot);
        if (!hasSramVectors(image, manifest.size) || crc32(image, manifest.size) != manifest.imageCrc) {
            continue;
        }
        if (manifest.attempted == set && manifest.confirmed == set
            && manifest.generation > confirmedGeneration) {
            confirmedGeneration = manifest.generation;
            slots.confirmed = slot;
        }
        if (manifest.attempted == erased && manifest.confirmed == erased
            && manifest.generation > pendingGeneration) {
            pendingGeneration = manifest.generation;
            slots.pending = slot;
        }
    }
    if (pendingGeneration <= confirmedGeneration) {
        slots.pending = -1;
    }
    return slots;
}

bool reserveFlash(QSPIHandle& flash) {
    const auto* start = static_cast<const uint8_t*>(flash.GetData(reservation));
    if (readLittleEndian(start) == set) {
        return true;
    }
    if (!std::all_of(start, start + (flashEnd - reservation),
                     [](uint8_t value) { return value == 0xFF; })) {
        return false;
    }
    uint32_t marker = set;
    if (flash.WritePage(reservation, sizeof(marker), reinterpret_cast<uint8_t*>(&marker))
        != QSPIHandle::OK) {
        return false;
    }
    return readLittleEndian(start) == set;
}

// No resident code may use its AXI RAM globals once the copy starts. The
// resident and app both use the DTCM stack. This tail call never returns.
[[noreturn]] __attribute__((naked, noinline))
void copyAndJump(const uint8_t*, uint32_t, uint32_t) {
    asm volatile(
        "mov r3, r2\n"
        "1: ldrb r12, [r0], #1\n"
        "strb r12, [r3], #1\n"
        "subs r1, #1\n"
        "bne 1b\n"
        "dsb\n"
        "ldr r3, =0xE000ED08\n" // VTOR
        "str r2, [r3]\n"
        "ldr r0, [r2, #0]\n"
        "ldr r1, [r2, #4]\n"
        "msr msp, r0\n"
        "dsb\n"
        "isb\n"
        "cpsie i\n"
        "bx r1\n");
}

void bootApplication(DaisySeed& seed, UartHandler& serial) {
    const Slots slots = scanSlots(seed.qspi);
    const bool trial = slots.pending >= 0
        && markSlot(seed.qspi, slots.pending, offsetof(Manifest, attempted));
    const int slot = trial ? slots.pending : slots.confirmed;
    if (slot < 0) {
        sendLine(serial, "BOOT RESCUE\n");
        return;
    }

    const Manifest manifest = readManifest(seed.qspi, slot);
    uint8_t report[] = "BOOT ? OK\n";
    report[5] = uint8_t('A' + slot);
    if (trial) {
        report[7] = 'T';
        report[8] = 'R';
    }
    serial.BlockingTransmit(report, sizeof(report) - 1, 50);

    daisy::System::InitBackupSram();
    daisy::boot_info.version = daisy::System::BootInfo::Version::v6_1;
    handoff().slot = trial ? uint32_t(slot) : erased;
    handoff().generation = manifest.generation;
    const uint8_t* image = flashImage(seed.qspi, slot);
    seed.DeInit();
    __disable_irq();
    SysTick->CTRL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    for (unsigned i = 0; i < sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0]); ++i) {
        NVIC->ICER[i] = 0xFFFFFFFF;
        NVIC->ICPR[i] = 0xFFFFFFFF;
    }
    copyAndJump(image, manifest.size, appBase);
}

void writeLittleEndian(uint8_t* data, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        data[i] = uint8_t(value >> (8 * i));
    }
}

bool sendStatus(UartHandler& serial, uint8_t status) {
    return serial.BlockingTransmit(&status, 1, 10) == UartHandler::Result::OK;
}

void persistImage(QSPIHandle& flash, UartHandler& serial, uint32_t size, uint32_t crc) {
    if (!hasSramVectors(stagedImage, size)) {
        sendStatus(serial, 'V');
        return;
    }
    if (!reserveFlash(flash)) {
        sendStatus(serial, 'Q');
        return;
    }
    const Slots slots = scanSlots(flash);
    if (slots.generation == erased - 1) {
        sendStatus(serial, 'Q');
        return;
    }
    const unsigned destination = slots.confirmed == 0 ? 1 : 0;
    const uint32_t metadata = slotOffsets[destination];
    const uint32_t image = metadata + imageOffset;
    // Invalidate the destination before erasing its payload. The confirmed
    // bank stays available if power or reset interrupts any of these writes.
    if (flash.Erase(metadata, metadata + sectorSize) != QSPIHandle::OK
        || flash.Erase(image, image + size) != QSPIHandle::OK
        || flash.Write(image, size, stagedImage) != QSPIHandle::OK
        || std::memcmp(flashImage(flash, destination), stagedImage, size) != 0) {
        sendStatus(serial, 'Q');
        return;
    }
    if (!sendStatus(serial, uint8_t('A' + destination))) {
        return;
    }

    uint8_t command;
    if (serial.BlockingReceive(&command, 1, 8000) != UartHandler::Result::OK || command != 'Y') {
        return;
    }
    Manifest manifest{slots.generation + 1, size, crc, 0, erased, erased, erased};
    manifest.manifestCrc = crc32(&manifest, offsetof(Manifest, manifestCrc));
    const uint32_t prefixLength = offsetof(Manifest, magic);
    uint32_t magic = manifestMagic;
    const bool written = flash.WritePage(metadata, prefixLength,
                                        reinterpret_cast<uint8_t*>(&manifest)) == QSPIHandle::OK
        && flash.WritePage(metadata + prefixLength, sizeof(magic),
                           reinterpret_cast<uint8_t*>(&magic)) == QSPIHandle::OK;
    const Manifest readback = readManifest(flash, destination);
    sendStatus(serial, written && validManifest(readback) ? 'P' : 'Q');
}

void receiveFirmware(QSPIHandle& flash, UartHandler& serial) {
    uint8_t ready[] = "RX_READY_V2\n";
    if (serial.BlockingTransmit(ready, sizeof(ready) - 1, 20)
        != UartHandler::Result::OK) {
        return;
    }

    // The header contains the magic, image length, and CRC-32 of the image.
    uint8_t header[12];
    if (serial.BlockingReceive(header, sizeof(header), 6000)
        != UartHandler::Result::OK) {
        sendStatus(serial, 'T');
        return;
    }
    if (std::memcmp(header, "T3K2", 4) != 0) {
        sendStatus(serial, 'M');
        return;
    }
    const size_t imageSize = readLittleEndian(header + 4);
    const uint32_t expectedCrc = readLittleEndian(header + 8);
    if (imageSize == 0 || imageSize > sizeof(stagedImage)) {
        sendStatus(serial, 'L');
        return;
    }
    if (!sendStatus(serial, 'A')) {
        return;
    }

    // An acknowledgement lets the sender know when to send the next chunk.
    for (size_t offset = 0; offset < imageSize; offset += chunkSize) {
        const size_t length = std::min(chunkSize, imageSize - offset);
        if (serial.BlockingReceive(stagedImage + offset, length, chunkTimeoutMs)
            != UartHandler::Result::OK) {
            sendStatus(serial, 'T');
            return;
        }
        if (!sendStatus(serial, 'A')) {
            return;
        }
    }

    const uint32_t actualCrc = crc32(stagedImage, imageSize);
    const bool crcMatches = actualCrc == expectedCrc;
    uint8_t result[9] = {uint8_t(crcMatches ? 'K' : 'C')};
    writeLittleEndian(result + 1, imageSize);
    writeLittleEndian(result + 5, actualCrc);
    if (serial.BlockingTransmit(result, sizeof(result), 20) != UartHandler::Result::OK
        || !crcMatches) {
        return;
    }

    // Return one chunk per request so the host can verify the staged bytes.
    for (size_t offset = 0; offset < imageSize; offset += chunkSize) {
        uint8_t request;
        if (serial.BlockingReceive(&request, 1, chunkTimeoutMs)
            != UartHandler::Result::OK || request != 'R') {
            return;
        }
        const size_t length = std::min(chunkSize, imageSize - offset);
        if (serial.BlockingTransmit(stagedImage + offset, length, 50)
            != UartHandler::Result::OK) {
            return;
        }
    }

    uint8_t command;
    if (serial.BlockingReceive(&command, 1, chunkTimeoutMs) == UartHandler::Result::OK
        && command == 'W') {
        persistImage(flash, serial, imageSize, actualCrc);
    }
}
} // namespace

int main() {
    DaisySeed seed;
    seed.Init();
    // Flash verification must see physical reads after erase/program operations.
    SCB_DisableDCache();

    daisy::GPIO installRequest;
    // The breadboard's pull-up defines the normal boot level.
    installRequest.Init(daisy::seed::D12, daisy::GPIO::Mode::INPUT,
                        daisy::GPIO::Pull::NOPULL);
    const bool requestReleasedAtBoot = installRequest.Read();

    UartHandler serial;
    if (!initBenchUart(serial)) {
        seed.SetLed(false);
        for (;;) {}
    }

    uint8_t startupReport[] = {'D', '1', '2', '=',
                              uint8_t(requestReleasedAtBoot ? 'H' : 'L'), '\n'};
    serial.BlockingTransmit(startupReport, sizeof(startupReport), 10);
    seed.SetLed(true);
    if (!requestReleasedAtBoot) {
        receiveFirmware(seed.qspi, serial);
        // The ESP restarts the board with the request released when done.
        for (;;) {
            __WFI();
        }
    }

    bootApplication(seed, serial);
    echoBytes(serial);
}
