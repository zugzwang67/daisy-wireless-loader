#pragma once

#include "update_slots.h"

namespace presets {

constexpr uint32_t maxSize = 128 * 1024;
constexpr uint32_t minSize = 64 + 4 * 64;
constexpr size_t chunkSize = 128;
constexpr uint8_t request = 'N';
constexpr uint8_t ready = 'P';
constexpr uint8_t accepted = 'A';
constexpr uint8_t installed = 'I';
constexpr uint8_t invalid = 'V';
constexpr uint8_t flashError = 'Q';

constexpr uint32_t slotSize = update::sectorSize + maxSize;
constexpr uint32_t slots[] = {update::reservation - 2 * slotSize,
                              update::reservation - slotSize};
constexpr uint32_t magic = 0x31504D4E; // NMP1
static_assert(slots[0] >= 0x700000 && slots[1] + slotSize == update::reservation);

struct Record {
    uint32_t generation;
    uint32_t size;
    uint32_t crc;
    uint32_t recordCrc;
    uint32_t marker;
};

inline const uint8_t* contents(daisy::QSPIHandle& flash, unsigned slot) {
    return static_cast<const uint8_t*>(flash.GetData(slots[slot] + update::sectorSize));
}

inline Record readRecord(daisy::QSPIHandle& flash, unsigned slot) {
    Record record;
    std::memcpy(&record, flash.GetData(slots[slot]), sizeof(record));
    return record;
}

inline bool validRecord(const Record& record) {
    return record.marker == magic && record.generation != 0
           && record.size >= minSize && record.size <= maxSize
           && record.recordCrc == update::crc32(&record, offsetof(Record, recordCrc));
}

inline void invalidateMapping(void* data, uint32_t size) {
    if (SCB->CCR & SCB_CCR_DC_Msk) {
        SCB_InvalidateDCache_by_Addr(static_cast<uint32_t*>(data), size);
    }
}

inline bool save(daisy::QSPIHandle& flash, unsigned slot, uint32_t generation,
                 uint8_t* bytes, uint32_t size, uint32_t crc) {
    using QSPI = daisy::QSPIHandle;
    if (slot >= 2 || generation == 0 || size < minSize || size > maxSize) {
        return false;
    }
    const uint32_t metadata = slots[slot];
    const uint32_t data = metadata + update::sectorSize;
    if (flash.Erase(metadata, data + size) != QSPI::OK
        || flash.Write(data, size, bytes) != QSPI::OK) {
        return false;
    }
    invalidateMapping(flash.GetData(data), size);
    if (std::memcmp(flash.GetData(data), bytes, size) != 0) {
        return false;
    }
    Record record{generation, size, crc, 0, magic};
    record.recordCrc = update::crc32(&record, offsetof(Record, recordCrc));
    constexpr size_t prefixSize = offsetof(Record, marker);
    if (flash.WritePage(metadata, prefixSize, reinterpret_cast<uint8_t*>(&record)) != QSPI::OK
        || flash.WritePage(metadata + prefixSize, sizeof(record.marker),
                           reinterpret_cast<uint8_t*>(&record.marker)) != QSPI::OK) {
        return false;
    }
    invalidateMapping(flash.GetData(metadata), sizeof(record));
    const Record readback = readRecord(flash, slot);
    return validRecord(readback) && std::memcmp(&readback, &record, sizeof(record)) == 0;
}

} // namespace presets
