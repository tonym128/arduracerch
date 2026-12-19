/*
 * CHGfx_internal.h - shim copy for the ESP32 / host port.
 *
 * Identical to the CHGame package's CHGfx_internal.h except for the
 * GFX_RAMFUNC gate: the real one only empties the macro under CHSIM and
 * otherwise puts the function in a CH32X035 SRAM section. This shim only
 * ever builds for ESP32 (xtensa/RISC-V) and the host, where a custom
 * ".gnu.linkonce.r.*" section means nothing, so the macro is empty
 * unless the CH32X035 is actually the target.
 *
 * Not part of the public API; include CHGfx.h only.
 */
#pragma once
#include "CHGfx.h"

#if defined(CH32X035) && !defined(CHSIM)
#define GFX_RAMFUNC(name) __attribute__((section(".gnu.linkonce.r.chgfx." #name), noinline))
#else
#define GFX_RAMFUNC(name)
#endif

#define GFX_INLINE inline __attribute__((always_inline))

/* Clip rectangle, half-open: [x0, x1) x [y0, y1), always inside the
 * screen. */
struct GfxClip { int16_t x0, y0, x1, y1; };
extern GfxClip gfx__clip;

static GFX_INLINE uint8_t *gfx__row(int y) { return gfx_fb + y * GFX_FB_STRIDE; }

/* One pixel into a row, no clipping. */
static GFX_INLINE void gfx__plot(uint8_t *row, int x, uint8_t c) {
    uint8_t *p = row + (x >> 1);
    if (x & 1) *p = (uint8_t)((*p & 0x0F) | (c << 4));
    else       *p = (uint8_t)((*p & 0xF0) | c);
}

/* Pixels [x0, x1) of one row in colour c, no clipping: ragged nibble
 * ends, word stores in the middle. c must already be 0..15. */
void gfx__span(uint8_t *row, int x0, int x1, uint8_t c);

/* The same for a short run (a sprite's, at most 16 px): no word path,
 * small enough to inline into a hot loop. */
static GFX_INLINE void gfx__run(uint8_t *row, int x0, int x1, uint8_t c) {
    int w = x1 - x0;
    if (w <= 0) return;
    uint8_t *p = row + (x0 >> 1);
    if (x0 & 1) { *p = (uint8_t)((*p & 0x0F) | (c << 4)); p++; w--; }
    uint8_t pair = (uint8_t)(c | (c << 4));
    while (w >= 2) { *p++ = pair; w -= 2; }
    if (w) *p = (uint8_t)((*p & 0xF0) | c);
}

/* Palette handoff between CHGfx_palette.cpp (portable) and whatever
 * presents frames (the ESP32 backend, the host harness). Writes the 16
 * colours as they should reach the panel - fade applied - and returns
 * whether anything changed since the last call. */
bool gfx__paletteTake(uint16_t out[16]);
void gfx__paletteTouch(void);          /* force the next take to report a change */

/* Quarter-wave sine table lookup, angle in 1/256 turn, Q14 result. */
int gfx__sin14(uint8_t angle);

/* The built-in 5x7 font's five column bytes for ch ('?' if outside
 * 32..126). One copy of the table, in CHGfx_draw.cpp. */
const uint8_t *gfx__builtinGlyph(char ch);