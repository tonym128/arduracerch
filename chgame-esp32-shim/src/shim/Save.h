/// @file Save.h
/// @brief CHGame shim: saving, the same interface as the CHGame framework's
/// chgame/Save.h.
///
/// The record format is the framework's: a header (magic, version, flag,
/// sequence number), the game's data, and a CRC-32, kept in two 256-byte
/// pages that take turns, so a power cut in the middle of one loses only
/// that save. Games tell their records apart by a magic number of their own.
///
/// The backend differs: the board writes the last two flash pages of the
/// application region; the ESP32 port keeps the two pages in NVS (namespace
/// "chgame", keys "pageA"/"pageB") and the host harness in RAM. The page is
/// built in CHGfx's chunk scratch, so store() must run between gfx_wait()
/// and the next flush.
#pragma once
#include <stdint.h>

/// @brief Saved records: load, store, and the raw read/write underneath.
namespace save {

/// @brief The most data a record holds: a 256-byte page less the header and CRC.
static const uint16_t MAX_DATA = 256 - 12;     // a page less the header and CRC

/// @brief Four characters as a magic number ("CHCR" -> 0x52434843).
/// @param s Exactly four characters, e.g. `save::magic("CHXX")`. Each game
///          needs its own: the pages are shared by everything ever saved.
/// @return The magic number (computed at compile time).
constexpr uint32_t magic(const char (&s)[5]) {
    return (uint32_t)(uint8_t)s[0] | (uint32_t)(uint8_t)s[1] << 8 |
           (uint32_t)(uint8_t)s[2] << 16 | (uint32_t)(uint8_t)s[3] << 24;
}

/// @brief Whether saving works in this image.
/// @return false only if a write failed (the ESP32 port's NVS always fits).
bool available();

/// @brief Find the newest valid record.
/// @param magic   The game's magic number.
/// @param version The record's version: records of another version are ignored.
/// @param size    The data's size in bytes: records of another size are ignored.
/// @param flag    Optional: gets the header's flag byte.
/// @return A pointer to its data, or nullptr if there is no record with this
///         magic, version and size.
const void *read(uint32_t magic, uint8_t version, uint16_t size, uint8_t *flag = nullptr);
/// @brief The page buffer to fill before write(): writing in place.
/// @return MAX_DATA bytes, zeroed, in the chunk scratch (so only between
///         gfx_wait() and the next flush).
void *buffer();
/// @brief Write what is in buffer() as a new record, to the older page.
/// @param magic   The game's magic number.
/// @param version The record's version.
/// @param size    How many bytes of buffer() to keep (at most MAX_DATA).
/// @param flag    A byte for the header (read back by read()'s flag).
/// @return true if the page was written; false if saving is not available.
bool write(uint32_t magic, uint8_t version, uint16_t size, uint8_t flag = 0);

/// @brief Load a struct from the newest valid record.
/// @param magic   The game's magic number.
/// @param version The record's version.
/// @param data    Gets a copy of the record; left as it was if there is none.
/// @param flag    Optional: gets the header's flag byte.
/// @return true if a record was found.
template <class T> bool load(uint32_t magic, uint8_t version, T &data, uint8_t *flag = nullptr) {
    static_assert(sizeof(T) <= MAX_DATA, "save data must fit one flash page");
    const T *p = (const T *)read(magic, version, sizeof(T), flag);
    if (!p) return false;
    data = *p;
    return true;
}
/// @brief Save a struct as a new record. Call between gfx_wait() and the next flush.
/// @param magic   The game's magic number.
/// @param version The record's version.
/// @param data    What to save (at most MAX_DATA bytes; checked at compile time).
/// @param flag    A byte for the header.
/// @return true if it was written.
template <class T> bool store(uint32_t magic, uint8_t version, const T &data, uint8_t flag = 0) {
    static_assert(sizeof(T) <= MAX_DATA, "save data must fit one flash page");
    if (!available()) return false;
    *(T *)buffer() = data;
    return write(magic, version, sizeof(T), flag);
}

}  // namespace save