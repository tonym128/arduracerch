/// @file Save.cpp
/// @brief CHGame shim: the save record logic, ported from the CHGame
/// framework's Save.cpp with the page backend swapped.
///
/// The record is   u32 magic; u8 version, flag; u16 seq; data; (pad to 4)
/// u32 crc   with the CRC-32 (reflected) over everything before it, and the
/// two pages take turns (seq parity picks the page), so a power cut in the
/// middle of a save loses only that save. read() remembers the newest
/// record's seq and the next save follows it.
///
/// Backend:
///   - ESP32: the two pages live in NVS (namespace "chgame", keys "pageA"
///     "pageB"), mirrored in RAM; every write persists its page.
///   - host harness (define CHGAME_HOST): in RAM only, like the framework's
///     CHSIM build, so save/continue flows can be scripted.
#include <Arduino.h>
#include <string.h>
#include <CHGfx.h>
#ifndef CHGAME_HOST
#include <Preferences.h>   // ESP32 NVS pages (outside the namespace on purpose)
#endif
#include "Save.h"

namespace save {

static const uint32_t PAGE = 256;
static const uint32_t PAGE_A = 0xF500, PAGE_B = 0xF600;   // kept for parity with the board

struct Header { uint32_t magic; uint8_t version, flag; uint16_t seq; };

static uint16_t lastSeq = 0;
static bool broken = false;

static uint32_t crc32(const uint8_t *p, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

static uint32_t crcAt(uint16_t size) { return (uint32_t)(sizeof(Header) + size + 3) & ~3u; }

#ifdef CHGAME_HOST
// The host harness: in-memory pages, so save/continue flows can be scripted.
static uint8_t simFlash[2][PAGE];
static bool twoPages() { return true; }
static uint8_t *page(uint32_t a) { return simFlash[a == PAGE_B]; }
static bool pageWrite(uint32_t a, const uint8_t *buf) {
    memcpy(simFlash[a == PAGE_B], buf, PAGE);
    return true;
}
#else
// The ESP32 port: the pages live in NVS and are mirrored in RAM.
// (Preferences.h is included above, before the namespace opens.)
static uint8_t simFlash[2][PAGE];
static bool nvsReady = false;

static void nvsInit() {
    if (nvsReady) return;
    nvsReady = true;
    Preferences p;
    if (!p.begin("chgame", false)) return;      // read-only or missing: run from RAM
    uint8_t a[PAGE], b[PAGE];
    size_t n = p.getBytes("pageA", a, PAGE);
    if (n == PAGE) memcpy(simFlash[0], a, PAGE);
    n = p.getBytes("pageB", b, PAGE);
    if (n == PAGE) memcpy(simFlash[1], b, PAGE);
    p.end();
}

static bool twoPages() { return true; }
static uint8_t *page(uint32_t a) { nvsInit(); return simFlash[a == PAGE_B]; }

static bool pageWrite(uint32_t a, const uint8_t *buf) {
    nvsInit();
    memcpy(simFlash[a == PAGE_B], buf, PAGE);
    Preferences p;
    if (!p.begin("chgame", false)) return false;
    bool ok = p.putBytes(a == PAGE_B ? "pageB" : "pageA", buf, PAGE) == (size_t)PAGE;
    p.end();
    return ok;
}
#endif

static bool valid(const uint8_t *p, uint32_t magic, uint8_t version, uint16_t size) {
    const Header *h = (const Header *)p;
    uint32_t at = crcAt(size);                  // (word-aligned: pages are)
    return h->magic == magic && h->version == version && *(const uint32_t *)(p + at) == crc32(p, at);
}

bool available() { return !broken; }

const void *read(uint32_t magic, uint8_t version, uint16_t size, uint8_t *flag) {
    if (!available() || size > MAX_DATA) return nullptr;
    const uint8_t *a = page(PAGE_A), *b = page(PAGE_B);
    bool va = twoPages() && valid(a, magic, version, size), vb = valid(b, magic, version, size);
    const uint8_t *r = nullptr;
    if (va && vb) r = (int16_t)(((const Header *)a)->seq - ((const Header *)b)->seq) > 0 ? a : b;
    else r = va ? a : (vb ? b : nullptr);
    if (!r) return nullptr;
    const Header *h = (const Header *)r;
    lastSeq = h->seq;
    if (flag) *flag = h->flag;
    return r + sizeof(Header);
}

void *buffer() {
    uint8_t *buf = gfx_chunkScratch();          // idle between gfx_wait() and the next flush
    memset(buf, 0, PAGE);
    return buf + sizeof(Header);
}

bool write(uint32_t magic, uint8_t version, uint16_t size, uint8_t flag) {
    if (!available() || size > MAX_DATA) return false;
    uint8_t *buf = gfx_chunkScratch();
    Header *h = (Header *)buf;
    h->magic = magic;
    h->version = version;
    h->flag = flag;
    h->seq = (uint16_t)(lastSeq + 1);
    uint32_t at = crcAt(size);
    *(uint32_t *)(buf + at) = crc32(buf, at);
    uint32_t addr = ((h->seq & 1) || !twoPages()) ? PAGE_B : PAGE_A;   // take turns
    if (!pageWrite(addr, buf)) { broken = true; return false; }
    lastSeq = h->seq;
    return true;
}

}  // namespace save