/// @file CHGfx_host.cpp
/// @brief Host backend for the CHGame port shim: the same 4 bpp framebuffer
/// and palette as the real CHGfx, but a flush expands the frame into an
/// RGB565 image the harness can dump (PNG / text) instead of pushing it to
/// a panel. Compiled only by the host test harness.
///
/// The frame buffer is byte-for-byte the real one (4 bpp, even x in the
/// low nibble), so the game's direct gfx_fb writers and the reused
/// CHGfx_draw.cpp primitives behave exactly as on the board; only the
/// destination of the expansion differs.
#include <Arduino.h>
#include <string.h>
#include "../src/CHGfx.h"
#include "../src/CHGfx_internal.h"   // gfx__paletteTake() and the row helpers

// ---------------------------------------------------------------------------
// Frame buffer + chunk scratch (the real CHGfx's definitions, here)
// ---------------------------------------------------------------------------
uint8_t gfx_fb[GFX_FB_BYTES] __attribute__((aligned(4)));

static uint8_t s_chunk[2][GFX_CHUNK_BYTES] __attribute__((aligned(4)));
static uint8_t s_chunkCur = 0;

uint8_t *gfx_chunkScratch(void)    { return &s_chunk[s_chunkCur][0]; }
uint8_t *gfx_chunkScratchAlt(void) { return &s_chunk[s_chunkCur ^ 1][0]; }

uint32_t gfx_frameBytes(void)      { return (uint32_t)GFX_W * GFX_H; }

// ---------------------------------------------------------------------------
// The harness's image: RGB565, big-endian, GFX_W x GFX_H, filled by each
// flush. The harness reads it after gfx_flushAsync() returns.
// ---------------------------------------------------------------------------
uint16_t host_fb565[GFX_W * GFX_H];   // (harness reads this; BE order)
uint32_t host_flushCount = 0;         // incremented by every flush

/// Expand one framebuffer row into big-endian RGB565 (even x first).
static void expandRow(const uint8_t *src, uint16_t *dst, const uint16_t *pal) {
    for (int i = 0; i < GFX_FB_STRIDE; i++) {
        uint8_t b = src[i];
        dst[0] = pal[b & 0x0F];   // even x
        dst[1] = pal[b >> 4];     // odd x
        dst += 2;
    }
}

void gfx__flushImpl(void) {
    uint16_t pal[16];
    gfx__paletteTake(pal);
    for (int y = 0; y < GFX_H; y++)
        expandRow(gfx_fb + y * GFX_FB_STRIDE, host_fb565 + y * GFX_W, pal);
    host_flushCount++;
}

// ---------------------------------------------------------------------------
// Lifecycle / flush (synchronous)
// ---------------------------------------------------------------------------
static bool s_began = false;

void gfx__begin(uint8_t, uint8_t)  { s_began = true; }
void gfx__begin12(uint8_t)         { s_began = true; }

void gfx_flush(void)      { gfx__flushImpl(); }
void gfx_flushAsync(void) { gfx__flushImpl(); }
bool gfx_busy(void)       { return false; }
void gfx_wait(void)       { }
int  gfx_flushRow(void)   { return 0; }
void gfx_waitRow(int)     { }

// ---------------------------------------------------------------------------
// Panel knobs and direct-panel helpers (no panel on the host: no-ops that
// keep the API whole; the game never calls them)
// ---------------------------------------------------------------------------
static uint8_t s_spiDiv = GFX_DIV2, s_colorMode = GFX_16BPP;

void gfx_setSpiDiv(uint8_t div)        { s_spiDiv = div; }
void gfx_setColorMode(uint8_t mode)    { s_colorMode = mode; }
uint8_t gfx_colorMode(void)            { return s_colorMode; }
uint8_t gfx_spiDiv(void)               { return s_spiDiv; }
uint32_t gfx_spiHz(void)               { return 24000000UL / (s_spiDiv ? s_spiDiv : 2); }
void gfx_setPanelOffsets(uint8_t, uint8_t, uint8_t) { }
void gfx_setInverted(bool)             { }
void gfx_setPanelFrameRate(uint8_t, uint8_t, uint8_t) { }

void gfx_select(void)   { }
void gfx_deselect(void) { }
void gfx_setWindow(uint8_t, uint8_t, uint8_t, uint8_t) { }
void gfx_cmd(uint8_t)   { }
void gfx_data8(uint8_t) { }
void gfx_writeColorLut(void)       { }
void gfx_setWriteColorLut(bool)    { }

/// Fill a rectangle with one RGB565 colour, bypassing the palette (the
/// host image is RGB565, so this writes it directly).
void gfx_directFillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            int px = x + i, py = y + j;
            if (px < 0 || py < 0 || px >= GFX_W || py >= GFX_H) continue;
            host_fb565[py * GFX_W + px] = rgb565;
        }
}

/// Push raw bytes into the host image (big-endian RGB565 pixels).
void gfx_directBlit(const void *data, uint32_t bytes, bool) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t n = bytes & ~1u;
    for (uint32_t i = 0; i < n; i += 2) {
        uint16_t v = (uint16_t)((p[i] << 8) | p[i + 1]);
        uint32_t px = (uint32_t)(i / 2);
        if (px < GFX_W * GFX_H) host_fb565[px] = v;
    }
}

void gfx_blockingWrite(const uint8_t *data, uint32_t bytes) {
    gfx_directBlit(data, bytes, false);
}

// ---------------------------------------------------------------------------
// 4 bpp -> RGB565 converters
// ---------------------------------------------------------------------------
/// Expand one row into big-endian bytes (the converters' contract).
static void expandRowBe(const uint8_t *src, uint8_t *dst, const uint16_t *pal) {
    for (int i = 0; i < GFX_FB_STRIDE; i++) {
        uint8_t b = src[i];
        uint16_t lo = pal[b & 0x0F], hi = pal[b >> 4];   // even x first
        *dst++ = lo >> 8; *dst++ = lo & 0xFF;
        *dst++ = hi >> 8; *dst++ = hi & 0xFF;
    }
}

uint32_t gfx_convertRows_ram(uint8_t *dst, uint16_t row, uint16_t rows) {
    uint16_t pal[16];
    gfx__paletteTake(pal);
    uint32_t n = 0;
    for (uint16_t r = 0; r < rows; r++) {
        uint16_t y = row + r;
        if (y >= GFX_H) break;
        expandRowBe(gfx_fb + (uint32_t)y * GFX_FB_STRIDE, dst, pal);
        dst += GFX_W * 2;
        n += GFX_W * 2;
    }
    return n;
}

uint32_t gfx_convertRows_flash(uint8_t *dst, uint16_t row, uint16_t rows) {
    return gfx_convertRows_ram(dst, row, rows);   // no flash art on the shim
}

uint32_t gfx_convertSpan_ram(uint8_t *dst, const uint8_t *src, uint32_t srcBytes) {
    uint16_t pal[16];
    gfx__paletteTake(pal);
    uint8_t *o = dst;
    for (uint32_t i = 0; i < srcBytes; i++) {
        uint8_t b = src[i];
        uint16_t lo = pal[b & 0x0F], hi = pal[b >> 4];   // even x first
        *o++ = lo >> 8; *o++ = lo & 0xFF;
        *o++ = hi >> 8; *o++ = hi & 0xFF;
    }
    return srcBytes * 2;
}

/// Closest palette index to an RGB565 colour: gfx_nearest() lives in the
/// portable CHGfx_palette.cpp (same as the real CHGfx), so the host uses it.