#pragma once

#include "daisy_seed.h"
#include <cstddef>
#include <cstring>

namespace update {

// Keep the first 7 MiB and the vendor bootloader area available to existing apps.
// Each bank has a metadata sector and a 256 KiB image area.
constexpr uint32_t reservation = 0x75F000;
constexpr uint32_t flashEnd = 0x800000;
constexpr uint32_t slotOffsets[] = {0x760000, 0x7B0000};
constexpr uint32_t imageOffset = 0x10000;
constexpr uint32_t maxSize = 0x40000;
constexpr uint32_t sectorSize = 0x1000;
constexpr uint32_t erased = 0xFFFFFFFF;
constexpr uint32_t set = 0xFFFFFFFE;
constexpr uint32_t manifestMagic = 0x54334B32;
constexpr uint32_t appBase = 0x24000000;

struct Manifest {
    uint32_t generation;
    uint32_t size;
    uint32_t imageCrc;
    uint32_t manifestCrc;
    uint32_t magic;
    uint32_t attempted;
    uint32_t confirmed;
};

// The libDaisy BOOT_SRAM linker reserves the top 32 KiB of AXI SRAM.
struct Handoff {
    uint32_t slot;
    uint32_t generation;
};
inline volatile Handoff& handoff() {
    return *reinterpret_cast<volatile Handoff*>(0x24078000);
}

inline uint32_t readLittleEndian(const uint8_t* data) {
    return uint32_t(data[0]) | (uint32_t(data[1]) << 8)
         | (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
}

inline uint32_t crc32(const void* bytes, size_t size) {
    const auto* data = static_cast<const uint8_t*>(bytes);
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
        }
    }
    return ~crc;
}

inline bool hasSramVectors(const uint8_t* image, uint32_t size) {
    if (size < 8 || size > maxSize) {
        return false;
    }
    const uint32_t stack = readLittleEndian(image);
    const uint32_t entry = readLittleEndian(image + 4);
    return stack == 0x20020000 && (entry & 1)
        && entry >= appBase + 8 && entry < appBase + size;
}

inline Manifest readManifest(daisy::QSPIHandle& flash, unsigned slot) {
    Manifest result;
    std::memcpy(&result, flash.GetData(slotOffsets[slot]), sizeof(result));
    return result;
}

inline bool validManifest(const Manifest& manifest) {
    return manifest.magic == manifestMagic && manifest.generation != 0
        && manifest.generation != erased && manifest.size >= 8 && manifest.size <= maxSize
        && manifest.manifestCrc == crc32(&manifest, offsetof(Manifest, manifestCrc));
}

inline bool markSlot(daisy::QSPIHandle& flash, unsigned slot, size_t field) {
    uint32_t marker = set;
    const uint32_t offset = slotOffsets[slot] + field;
    if (flash.WritePage(offset, sizeof(marker), reinterpret_cast<uint8_t*>(&marker))
        != daisy::QSPIHandle::OK) {
        return false;
    }
    auto* metadata = static_cast<uint8_t*>(flash.GetData(slotOffsets[slot]));
    if (SCB->CCR & SCB_CCR_DC_Msk) {
        SCB_InvalidateDCache_by_Addr(reinterpret_cast<uint32_t*>(metadata), sizeof(Manifest));
    }
    return readLittleEndian(metadata + field) == set;
}

inline bool confirmTrialBoot(daisy::QSPIHandle& flash) {
    const uint32_t slot = handoff().slot;
    if (slot >= 2) {
        return slot == erased;
    }
    const Manifest manifest = readManifest(flash, slot);
    return validManifest(manifest) && manifest.generation == handoff().generation
        && manifest.attempted == set && manifest.confirmed == erased
        && markSlot(flash, slot, offsetof(Manifest, confirmed));
}

} // namespace update
