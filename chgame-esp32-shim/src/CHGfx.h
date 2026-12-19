/// @file CHGfx.h
/// @brief CHGfx-compatible display header for the ESP32 / host port shim.
///
/// Mirrors the public surface of
/// ~/.arduino15/packages/CHGame/hardware/ch32v/0.4.1/libraries/CHGfx/src/CHGfx.h
/// that games and the CHGame library are written against, on top of a
/// framebuffer that is byte-for-byte the real one:
///
///   - gfx_fb is a true 4 bpp nibble-packed frame buffer, exactly like the
///     CH32X035's: row y at gfx_fb + y * GFX_FB_STRIDE (GFX_W/2 bytes),
///     even x in the LOW nibble, odd x in the HIGH nibble. The game's
///     direct gfx_fb writers (blitTile64, blitTileScaled) and the reused
///     CHGfx_draw.cpp / CHGfx_extras.cpp primitives work unmodified.
///   - gfx_pal[16] is the same 16-entry RGB565 palette; the 4 bpp -> panel
///     expansion happens at flush time through it, so the panel never sees
///     more than 16 colours (which is all a game can address anyway).
///   - Flush is synchronous: gfx_busy() is always false, gfx_wait() returns
///     at once, gfx_flushAsync() == gfx_flush(). Games that pace themselves
///     with gfx_wait() before drawing keep working; they simply never block.
///
/// Panel geometry: the game panel is 128x128 (GFX_W/GFX_H), the way the
/// CHGame games are written. The physical panel is whatever the backend
/// driver says (the ESP32 backend drives a 135x240 ST7789 and centres the
/// 128x128 game window in it via CASET/RASET offsets); see GFX_PANEL_* below
/// and PORTING.md.
///
/// Differences from the real header (all intentional, see PORTING.md):
///   - No CH32 registers, no DMA, no gfx_direct()/gfx_stream() panel mode.
///     gfx_chunkScratch() is kept so chunked callers (Mask.h, save::write)
///     behave the same.
///   - Color modes GFX_12BPP/GFX_18BPP are accepted and remembered but the
///     wire format is always RGB565: the palette LUT expands 4 bpp to 16
///     colours either way, and ST7789 panels take 16 bpp.
///   - gfx_spiDiv()/gfx_spiHz() map onto the backend's SPI clock.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "CHGfx_gfxfont.h"

// ---------------------------------------------------------------------------
// Geometry: the game panel. Defaults to the CHGame panel, 128x128.
// Override with -D build flags if a port needs a different game surface.
// W must be even and a multiple of 8 (the row primitives work in 32-bit
// words); W*H/2 is the framebuffer size in bytes.
// ---------------------------------------------------------------------------
#ifndef GFX_W
#define GFX_W 128
#endif
#ifndef GFX_H
#define GFX_H 128
#endif

/// Bytes per framebuffer row: two 4-bit pixels a byte, 64 at 128 wide.
#define GFX_FB_STRIDE (GFX_W / 2)
/// Size of gfx_fb in bytes: 8192 at 128x128.
#define GFX_FB_BYTES  (GFX_FB_STRIDE * GFX_H)

/// Rows converted per flush chunk (the real CHGfx uses 2 for its DMA).
/// On the shim this only sizes gfx_chunkScratch()'s two buffers.
#ifndef GFX_CHUNK_ROWS
#define GFX_CHUNK_ROWS 2
#endif
/// One chunk buffer, worst case 16 bpp: the two together are the 1 KB
/// gfx_chunkScratch() area (GFX_W * GFX_CHUNK_ROWS * 2 = 512 B each).
#define GFX_CHUNK_BYTES (GFX_W * GFX_CHUNK_ROWS * 2)

// ---------------------------------------------------------------------------
// Physical panel placement (ESP32 backend: ST7789 135x240).
// The game draws into a GFX_W x GFX_H window which the driver places
// inside the physical panel. Defaults centre 128x128 in 135x240, rotated
// 90 degrees (landscape: the 240 px axis is horizontal).
// Override with -D build flags for another panel or layout.
// ---------------------------------------------------------------------------
#ifndef PANEL_W
#define PANEL_W 135
#endif
#ifndef PANEL_H
#define PANEL_H 240
#endif

/// Panel rotation in degrees clockwise: 0, 90, 180 or 270. At 90/270 the
/// driver sets MADCTL's MV bit, which transposes the controller's scan:
/// CASET then addresses the panel's long axis and RASET the short one, and
/// the panel placement below is interpreted in the ROTATED orientation
/// (i.e. at 90 degrees GFX_PANEL_X counts along the panel's 240 px axis).
/// The driver clears the whole panel at init, so the area around the game
/// window is black, not power-on GRAM noise.
#ifndef CHGAME_PANEL_ROTATION
#define CHGAME_PANEL_ROTATION 90
#endif

/// X offset of the game window's left edge on the (rotated) physical panel.
#ifndef GFX_PANEL_X
#if CHGAME_PANEL_ROTATION == 90 || CHGAME_PANEL_ROTATION == 270
#define GFX_PANEL_X ((PANEL_H - GFX_W) / 2)   // 56 at the defaults
#else
#define GFX_PANEL_X ((PANEL_W - GFX_W) / 2)
#endif
#endif
/// Y offset of the game window's top edge on the (rotated) physical panel.
#ifndef GFX_PANEL_Y
#if CHGAME_PANEL_ROTATION == 90 || CHGAME_PANEL_ROTATION == 270
#define GFX_PANEL_Y ((PANEL_W - GFX_H) / 2)   // 3 at the defaults
#else
#define GFX_PANEL_Y ((PANEL_H - GFX_H) / 2)
#endif
#endif

/// ST7789 135x240 panels start their active area at column 52 / row 40
/// of the controller's 240x320 GRAM (portrait, MADCTL 0x00); add these
/// to the window offsets so the panel's own origin lines up. Other ST7789
/// geometries: 240x240 -> 0/80 (round tab) or 0/0; 170x320 -> 0/0.
/// At 90/270 rotation the driver swaps them (CASET takes the row offset).
#ifndef ST7789_COL_OFFSET
#define ST7789_COL_OFFSET 52
#endif
#ifndef ST7789_ROW_OFFSET
#define ST7789_ROW_OFFSET 40
#endif

// ---------------------------------------------------------------------------
// Constants from the real CHGfx.h
// ---------------------------------------------------------------------------
enum : uint8_t {
    GFX_16BPP = 0,   ///< RGB565, 2 bytes/px (the shim's only wire format)
    GFX_12BPP = 1,   ///< RGB444 - accepted, sent as RGB565
    GFX_18BPP = 2,   ///< RGB666 - accepted, sent as RGB565
};
enum : uint8_t { GFX_DIV2 = 2, GFX_DIV4 = 4, GFX_DIV8 = 8, GFX_DIV16 = 16 };

#define COLOUR_BLACK 0x0000
#define COLOUR_WHITE 0xFFFF

// ---------------------------------------------------------------------------
// Frame buffer and palette (same externs as the real CHGfx.h)
// ---------------------------------------------------------------------------
#ifdef __cplusplus
extern "C" {
#endif

/// The frame buffer: GFX_FB_BYTES of 4 bpp pixels, two per byte.
/// Row y starts at gfx_fb + y * GFX_FB_STRIDE. Even x is in the LOW
/// nibble, odd x in the HIGH nibble; each nibble is a palette index.
extern uint8_t gfx_fb[GFX_FB_BYTES];

/// The 16 palette colours as set, in RGB565. Change with gfx_setPalette()
/// / gfx_setPaletteEntry(), which stage the change for the next flush.
extern uint16_t gfx_pal[16];

#ifdef __cplusplus
}
#endif

// ---------------------------------------------------------------------------
// Lifecycle / flush (synchronous on the shim)
// ---------------------------------------------------------------------------
void gfx__begin(uint8_t spiDiv, uint8_t colorMode);
void gfx__begin12(uint8_t spiDiv);

/// Starts the panel and takes the first frame. Call once in setup().
static inline void gfx_begin(uint8_t spiDiv = GFX_DIV2, uint8_t colorMode = GFX_16BPP) {
    if (colorMode == GFX_12BPP) gfx__begin12(spiDiv);
    else gfx__begin(spiDiv, colorMode);
}

void gfx_setSpiDiv(uint8_t div);
void gfx_setColorMode(uint8_t mode);
uint8_t gfx_colorMode(void);
uint8_t gfx_spiDiv(void);
uint32_t gfx_spiHz(void);

/// Panel origin quirks (madctl mirror/scan, CASET/RASET start): kept for
/// API parity; the backend applies its own placement on top.
void gfx_setPanelOffsets(uint8_t madctl, uint8_t colStart, uint8_t rowStart);
void gfx_setInverted(bool on);
void gfx_setPanelFrameRate(uint8_t rtna, uint8_t fpa, uint8_t bpa);

/// Convert + send the whole frame. Synchronous: returns when the panel
/// has the pixels.
void gfx_flush(void);
/// Same as gfx_flush() on the shim (nothing is ever in flight).
void gfx_flushAsync(void);
/// Always false on the shim.
bool gfx_busy(void);
/// Returns at once on the shim (flush is synchronous).
void gfx_wait(void);
/// No-op on the shim; gfx_flush() covers everything.
int  gfx_flushRow(void);
void gfx_waitRow(int y);

/// The two chunk buffers, same role as the real CHGfx's: idle scratch for
/// chunked callers (Mask.h, save::write) between gfx_wait() and the flush.
uint8_t *gfx_chunkScratch(void);
/// The alternate buffer (never handed out by gfx_chunkScratch() here).
uint8_t *gfx_chunkScratchAlt(void);

/// Total pixels a flush sends: GFX_W * GFX_H.
uint32_t gfx_frameBytes(void);

// ---------------------------------------------------------------------------
// Palette / fade (same semantics as the real CHGfx.h)
// ---------------------------------------------------------------------------
void gfx_setPalette(const uint16_t *rgb565, uint8_t count);
void gfx_setPaletteEntry(uint8_t index, uint16_t rgb565);
void gfx_setFade(uint8_t amount, uint16_t rgb565 = 0x0000);
uint8_t gfx_fade(void);
uint16_t gfx_paletteOut(uint8_t index);

static inline uint16_t gfx_rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((uint16_t)r & 0xF8) << 8) |
           (((uint16_t)g & 0xFC) << 3) |
           ((uint16_t)b >> 3);
}

// ---------------------------------------------------------------------------
// Primitives (implemented by the reused CHGfx_draw.cpp / CHGfx_extras.cpp)
// ---------------------------------------------------------------------------
void gfx_setClip(int x, int y, int w, int h);
void gfx_resetClip(void);
void gfx_getClip(int *x, int *y, int *w, int *h);

void gfx_clear(uint8_t c);
void gfx_pixel(int x, int y, uint8_t c);
uint8_t gfx_getPixel(int x, int y);
void gfx_hline(int x, int y, int w, uint8_t c);
void gfx_vline(int x, int y, int h, uint8_t c);
void gfx_fillRect(int x, int y, int w, int h, uint8_t c);
void gfx_rect(int x, int y, int w, int h, uint8_t c);
void gfx_line(int x0, int y0, int x1, int y1, uint8_t c);
void gfx_circle(int cx, int cy, int r, uint8_t c);
void gfx_fillCircle(int cx, int cy, int r, uint8_t c);
void gfx_blit(const uint8_t *spr, int x, int y, int w, int h, int transparent);
void gfx_roundRect(int x, int y, int w, int h, int r, uint8_t c);
void gfx_fillRoundRect(int x, int y, int w, int h, int r, uint8_t c);
void gfx_ellipse(int cx, int cy, int rx, int ry, uint8_t c);
void gfx_fillEllipse(int cx, int cy, int rx, int ry, uint8_t c);
void gfx_dither(int x, int y, int w, int h, uint8_t c, uint8_t phase);
void gfx_remapRect(int x, int y, int w, int h, const uint8_t *remap);
void gfx_sprite4(const uint8_t *spr, int x, int y, const uint8_t *remap);
static inline int gfx_sprite4W(const uint8_t *spr) { return spr[0]; }
static inline int gfx_sprite4H(const uint8_t *spr) { return spr[1]; }
void gfx_sprite4Rot(const uint8_t *spr, int ax, int ay, int px, int py,
                    int rot, const uint8_t *remap);
void gfx_scroll(int y, int h, int dx, int dy, int fill = -1);
void gfx_copyRow(int y, const uint8_t *src, int x0, int x1);

// ---------------------------------------------------------------------------
// Text (implemented by the reused CHGfx_draw.cpp / CHGfx_textfx.cpp)
// ---------------------------------------------------------------------------
void gfx_setFont(const GFXfont *f);
const GFXfont *gfx_font(void);
int gfx_fontLineHeight(void);
int gfx_fontBaseline(void);
void gfx_char(int x, int y, char ch, uint8_t c);
void gfx_charScaled(int x, int y, char ch, uint8_t c, uint8_t scale);
void gfx_text(int x, int y, const char *s, uint8_t c);
void gfx_textScaled(int x, int y, const char *s, uint8_t c, uint8_t scale);
int gfx_textWidth(const char *s);
int gfx_textWidthScaled(const char *s, uint8_t scale);
void gfx_textBounds(const char *s, int x, int y, uint8_t scale,
                    int *bx, int *by, int *bw, int *bh);
bool gfx_textFx(int x, int y, const char *s, uint8_t scale, uint8_t fill,
                uint8_t outline, uint8_t shadow);

// ---------------------------------------------------------------------------
// Panel-level helpers the real header has; the shim keeps the ones with a
// sensible synchronous meaning and no-ops the rest (PORTING.md lists them).
// ---------------------------------------------------------------------------
void gfx_select(void);
void gfx_deselect(void);
void gfx_setWindow(uint8_t x, uint8_t y, uint8_t w, uint8_t h);
void gfx_cmd(uint8_t c);
void gfx_data8(uint8_t d);
void gfx_writeColorLut(void);
void gfx_setWriteColorLut(bool on);
void gfx_directFillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565);
void gfx_directBlit(const void *data, uint32_t bytes, bool halfword);
void gfx_blockingWrite(const uint8_t *data, uint32_t bytes);
uint32_t gfx_convertRows_ram(uint8_t *dst, uint16_t row, uint16_t rows);
uint32_t gfx_convertRows_flash(uint8_t *dst, uint16_t row, uint16_t rows);
uint32_t gfx_convertSpan_ram(uint8_t *dst, const uint8_t *src, uint32_t srcBytes);
uint8_t gfx_nearest(uint16_t rgb565);

/// The shim's flush hook: the backend implements the 4 bpp -> panel
/// expansion and sends it. Defined by esp32/CHGfx_esp32.cpp or
/// host/CHGfx_host.cpp; games never call it.
void gfx__flushImpl(void);
