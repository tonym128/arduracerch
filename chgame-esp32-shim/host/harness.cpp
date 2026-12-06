/// @file harness.cpp
/// @brief Host test harness for CHGame ports: runs the game off-target
/// (no hardware), drives its frame clock from a virtual one, and dumps the
/// framebuffer to PNG / text so a port can be checked without a board.
///
/// Build with the shim's host backend (see build_host.sh):
///   g++ -DCHGAME_HOST -DARDURACER_REEL ... harness.cpp CHGfx_host.cpp
///       CHGfx_draw.cpp CHGfx_extras.cpp CHGfx_palette.cpp CHGfx_textfx.cpp
///       shim/Input.cpp shim/Audio.cpp shim/Save.cpp
///
/// The game is included as text, unchanged: its #include <CHGame.h>
/// resolves to the shim umbrella, and ARDURACER_REEL turns on the game's
/// built-in autopilot (reelDirector()), so a run needs no button scripts.
/// Input can still be scripted through chgame.injected (ORed into the
/// physical buttons by pollButtons()).
#include <Arduino.h>      // the host stub (host/Arduino.h)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHGAME_HOST 1
#include <CHGame.h>       // the shim umbrella

// ---------------------------------------------------------------------------
// Virtual clock (Arduino.h declares these; the harness owns them)
// ---------------------------------------------------------------------------
static uint32_t g_virtUs = 0;
uint32_t micros()                         { return g_virtUs; }
uint32_t millis()                         { return g_virtUs / 1000; }
void host_clock_advance_us(uint32_t us)   { g_virtUs += us; }
void delay(uint32_t ms)                   { g_virtUs += ms * 1000u; }
void delayMicroseconds(uint32_t us)       { g_virtUs += us; }
long map(long x, long a, long b, long c, long d) {
    return (b == a) ? c : c + (x - a) * (d - c) / (b - a);
}
void tone(uint8_t, uint16_t, uint32_t) {}
void noTone(uint8_t) {}
uint16_t touchRead(uint8_t)           { return 4095; }   // never touched
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}

// ---------------------------------------------------------------------------
// The game, unchanged (its setup()/loop() come from here). CHGAME_GAME_H is
// the game's .ino path relative to this directory (build_host.sh passes it),
// so one harness serves every port. Its #include <CHGame.h> resolves to the
// shim umbrella, and ARDURACER_REEL turns on the game's built-in autopilot
// (reelDirector()), so a run needs no button scripts.
// Input can still be scripted through chgame.injected (ORed into the
// physical buttons by pollButtons()).
// ---------------------------------------------------------------------------
#include CHGAME_GAME_H

// ---------------------------------------------------------------------------
// Framebuffer image (filled by host/CHGfx_host.cpp on every flush)
// ---------------------------------------------------------------------------
extern uint16_t host_fb565[GFX_W * GFX_H];   // native-endian RGB565
extern uint32_t host_flushCount;

// ---------------------------------------------------------------------------
// PNG dump: a stored (uncompressed) PNG, no dependencies
// ---------------------------------------------------------------------------
static uint32_t crc32(const uint8_t *p, uint32_t n) {
    static uint32_t table[256];
    static bool built = false;
    if (!built) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        built = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static uint32_t adler32(const uint8_t *p, uint32_t n) {
    uint32_t a = 1, b = 0;
    while (n--) { a = (a + *p++) % 65521; b = (b + a) % 65521; }
    return (b << 16) | a;
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}

static void pngChunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
    uint8_t h[8];
    put32(h, len);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (len) fwrite(data, 1, len, f);
    // The CRC covers type + data; build that contiguous buffer (h holds
    // only the type - reading past it would be stack garbage).
    uint32_t clen = len + 4;
    uint8_t *cbuf = (uint8_t *)malloc(clen);
    if (!cbuf) return;
    memcpy(cbuf, h + 4, 4);
    if (len) memcpy(cbuf + 4, data, len);
    put32(h, crc32(cbuf, clen));
    free(cbuf);
    fwrite(h, 1, 4, f);
}

static void writePng(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", path); return; }

    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    fwrite(sig, 1, 8, f);

    uint8_t ihdr[13];
    put32(ihdr, GFX_W); put32(ihdr + 4, GFX_H);
    ihdr[8] = 8; ihdr[9] = 2;          // 8-bit RGB
    ihdr[10] = ihdr[11] = ihdr[12] = 0;
    pngChunk(f, "IHDR", ihdr, 13);

    // Raw scanlines: filter byte 0 + RGB888 per pixel.
    uint32_t rowBytes = 1 + GFX_W * 3;
    uint32_t total = rowBytes * (uint32_t)GFX_H;
    uint8_t *raw = (uint8_t *)malloc(total);
    if (!raw) { fclose(f); return; }
    uint8_t *o = raw;
    for (uint32_t y = 0; y < GFX_H; y++) {
        *o++ = 0;
        for (uint32_t x = 0; x < GFX_W; x++) {
            uint16_t c = host_fb565[y * GFX_W + x];
            *o++ = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
            *o++ = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
            *o++ = (uint8_t)((c & 0x1F) * 255 / 31);
        }
    }

    // The zlib stream (header + stored deflate blocks + Adler-32), wrapped
    // in an IDAT chunk. Stored blocks: 65535 raw bytes max each.
    uint32_t nBlocks = (total + 65534) / 65535;
    uint32_t zlen = 2 + 5 * nBlocks + total + 4;
    uint8_t *z = (uint8_t *)malloc(zlen);
    if (!z) { free(raw); fclose(f); return; }
    uint8_t *zo = z;
    *zo++ = 0x78; *zo++ = 0x01;               // zlib: deflate, 32K window
    uint32_t off = 0;
    do {
        uint32_t n = total - off;
        if (n > 65535) n = 65535;
        *zo++ = (off + n >= total) ? 1 : 0;    // BFINAL on the last block, BTYPE=00
        *zo++ = (uint8_t)(n & 0xFF);          // LEN
        *zo++ = (uint8_t)(n >> 8);
        *zo++ = (uint8_t)(~n & 0xFF);         // NLEN
        *zo++ = (uint8_t)((~n) >> 8);
        memcpy(zo, raw + off, n);
        zo += n;
        off += n;
    } while (off < total);
    uint32_t ad = adler32(raw, total);        // big-endian, as zlib wants
    *zo++ = (uint8_t)(ad >> 24); *zo++ = (uint8_t)(ad >> 16);
    *zo++ = (uint8_t)(ad >> 8);  *zo++ = (uint8_t)ad;
    pngChunk(f, "IDAT", z, zlen);
    free(z);
    free(raw);
    pngChunk(f, "IEND", 0, 0);
    fclose(f);
}

/// 4 bpp framebuffer -> readable text (one char per palette index, in
/// pixel order: even x is the low nibble and comes first).
static void writeTxt(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "harness: cannot write %s\n", path); return; }
    for (int y = 0; y < GFX_H; y++) {
        const uint8_t *row = gfx_fb + y * GFX_FB_STRIDE;
        for (int i = 0; i < GFX_FB_STRIDE; i++) {
            fputc("0123456789ABCDEF"[row[i] & 0x0F], f);   // even x
            fputc("0123456789ABCDEF"[row[i] >> 4], f);     // odd x
        }
        fputc('\n', f);
    }
    fclose(f);
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char **argv) {
    uint32_t frames = 1500;        // logic frames to run (60 Hz)
    uint32_t dumpEvery = 30;       // dump every N flushes (0 = every flush)
    const char *out = "build/host";
    bool txt = false;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc)   frames = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-every") && i + 1 < argc) dumpEvery = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--txt"))                 txt = true;
        else { fprintf(stderr, "usage: %s [--frames N] [--dump-every N] [--out DIR] [--txt]\n", argv[0]); return 2; }
    }

    setup();

    uint32_t lastFlush = 0, dumped = 0;
    for (uint32_t f = 0; f < frames; f++) {
        host_clock_advance_us(1000);      // the game's loop paces itself off this
        loop();
        if (host_flushCount != lastFlush) {
            lastFlush = host_flushCount;
            if (dumpEvery == 0 || (lastFlush % dumpEvery) == 1) {
                char path[512];
                snprintf(path, sizeof(path), "%s/frame_%05u.%s", out, lastFlush, txt ? "txt" : "png");
                if (txt) writeTxt(path); else writePng(path);
                dumped++;
            }
        }
    }

    fprintf(stderr, "harness: %u frames, %u flushes, %u dumped to %s/\n",
            frames, lastFlush, dumped, out);
    return 0;
}