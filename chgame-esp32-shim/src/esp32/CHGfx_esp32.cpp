/// @file CHGfx_esp32.cpp
/// @brief ESP32 backend for the CHGame port shim: ST7789 panel driver,
/// 4 bpp -> RGB565 flush, and the panel-level helpers the real CHGfx.h
/// declares. Compiled only for ESP32 (the host harness has its own
/// CHGfx_host.cpp).
///
/// The frame buffer is the real CHGfx one: 4 bpp, two pixels a byte, even
/// x in the low nibble. This file expands it to RGB565 through gfx_pal[16]
/// (fade applied) and pushes it to the panel over hardware SPI, windowed
/// to the GFX_W x GFX_H game area placed inside the physical panel.
#include <Arduino.h>
#include <SPI.h>
#include "../CHGfx.h"
#include "../CHGfx_internal.h"   // gfx__paletteTake() and the row helpers
#include "pins_esp32.h"

// ---------------------------------------------------------------------------
// Frame buffer + chunk scratch (the real CHGfx's definitions, here)
// ---------------------------------------------------------------------------
uint8_t gfx_fb[GFX_FB_BYTES] __attribute__((aligned(4)));

static uint8_t s_chunk[2][GFX_CHUNK_BYTES] __attribute__((aligned(4)));
static uint8_t s_chunkCur = 0;

uint8_t *gfx_chunkScratch(void)        { return &s_chunk[s_chunkCur][0]; }
uint8_t *gfx_chunkScratchAlt(void)     { return &s_chunk[s_chunkCur ^ 1][0]; }

uint32_t gfx_frameBytes(void)          { return (uint32_t)GFX_W * GFX_H; }

// ---------------------------------------------------------------------------
// Panel state
// ---------------------------------------------------------------------------
static SPIClass s_spi(VSPI);              // VSPI: SCLK 18, MOSI 19 on T-Display
                                          // (board-specific: SDI sits on GPIO19,
                                          // the generic VSPI MISO pin)
static uint8_t  s_spiDiv   = GFX_DIV2;
static uint8_t  s_colorMode = GFX_16BPP;

/// CHGAME_PANEL_ROTATION -> MADCTL byte (ST7789, 135x240 panel), taken
/// verbatim from LovyanGFX's Panel_LCD::getMadCtl() table (nestickle runs
/// this exact panel through it). The MV bit (0x20) transposes the
/// controller's scan, which is what a 90/270 degree rotation is; MX/MH/MY
/// mirror it. Colour order is RGB (the BGR bit stays clear) - the
/// T-Display's panel is wired RGB, confirmed by nestickle's rgb_order=true
/// (LovyanGFX's MAD_RGB = 0x00).
///
/// MH matters together with MX: LovyanGFX sends both at 90 degrees
/// (MV|MX|MH) and the panel renders correctly through it, so the shim
/// reproduces the byte verbatim rather than guessing which mirror bits the
/// controller needs. Window bounds stay plain low->high offsets (see
/// panelColStart()/panelRowStart() below); the controller does the
/// mirroring inside the window.
static uint8_t rotationMadctl(void) {
    switch (CHGAME_PANEL_ROTATION) {
        case 90:  return 0x64;   // MV | MX | MH   (LovyanGFX rotation 1)
        case 180: return 0xD4;   // MX | MH | MY | ML (LovyanGFX rotation 2)
        case 270: return 0xB4;   // MV | MY | ML      (LovyanGFX rotation 3)
        default:  return 0x00;   // portrait
    }
}

static uint8_t  s_madctl   = rotationMadctl();
static bool     s_inverted = true;      // ST7789 IPS panels need INVON
static int16_t  s_colStart = 0;         // gfx_setPanelOffsets() overrides
static int16_t  s_rowStart = 0;
static bool     s_lutWrite = false;     // gfx_setWriteColorLut() flag
static bool     s_began = false;

static uint32_t spiClockHz(void) {
    // GFX_DIVn -> CHGAME_SPI_HZ / n, clamped to what the ESP32 SPI allows.
    uint32_t hz = CHGAME_SPI_HZ / (s_spiDiv ? s_spiDiv : 2);
    if (hz > 40000000UL) hz = 40000000UL;   // reliable on most wiring
    if (hz < 1000000UL)  hz = 1000000UL;
    return hz;
}

// ---------------------------------------------------------------------------
// Raw panel access (command / data bytes)
// ---------------------------------------------------------------------------
static void panelCmd(uint8_t c) {
    digitalWrite(CHGAME_PIN_TFT_DC, LOW);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    s_spi.transfer(c);
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

static void panelData(uint8_t d) {
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    s_spi.transfer(d);
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

static void panelData(const uint8_t *buf, size_t n) {
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    s_spi.writeBytes(buf, (uint32_t)n);
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

/// CASET/RASET for one window in physical-panel coordinates, then RAMWR.
static void panelWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    uint8_t b[4];
    panelCmd(0x2A); // CASET
    b[0] = x0 >> 8; b[1] = x0 & 0xFF; b[2] = x1 >> 8; b[3] = x1 & 0xFF;
    panelData(b, 4);
    panelCmd(0x2B); // RASET
    b[0] = y0 >> 8; b[1] = y0 & 0xFF; b[2] = y1 >> 8; b[3] = y1 & 0xFF;
    panelData(b, 4);
    panelCmd(0x2C); // RAMWR
}

// ---------------------------------------------------------------------------
// Logical (rotated-frame) -> GRAM window mapping
//
// This mirrors LovyanGFX's Panel_LCD math exactly (verified against
// Panel_LCD.cpp setRotation()/set_window_16(), the reference that works on
// this panel via nestickle). With offset_rotation = 0 and the T-Display cfg
// (ox=52, oy=40, pw=135, ph=240, mw=240, mh=320):
//
//   rotation 0 (portrait):  colstart = ox = 52,  rowstart = oy = 40
//   rotation 1 (90 deg):    colstart = oy = 40,  rowstart = mh-(ph+oy) = 53
//   rotation 2 (180 deg):   colstart = mw-(pw+ox) = 53, rowstart = mh-(ph+oy) = 40
//   rotation 3 (270 deg):   colstart = oy = 40,  rowstart = oy = 52
//
// (an odd internal rotation swaps ox<->oy, pw<->ph and mw<->mh first; the
// rowstart formula's 0b10010110 mask selects the mirrored end for
// rotations 1, 2, 4 and 7 - LovyanGFX's own comment.)
//
// Two things this model gets right that ad-hoc math got wrong:
//  - The 135 px axis really starts at GRAM column 53 in the 90-degree
//    rotation, not 52: (240-135)/2 = 52.5, and LovyanGFX's mirror formula
//    lands on 53. Filling/clearing from 52 leaves a one-column seam.
//  - Mirroring is NOT applied to the coordinates. With MADCTL's MX/MY/MH
//    bits set, the controller mirrors the scan inside the window itself;
//    the window bounds are always the plain low->high sums above, and the
//    pixel stream stays row-major in logical coordinates.
// ---------------------------------------------------------------------------
static uint16_t panelColStart(void) {
    // LovyanGFX _colstart, derived per rotation (see table above).
    switch (CHGAME_PANEL_ROTATION) {
        case 90:  return ST7789_ROW_OFFSET;                      // 40
        case 180: return (uint16_t)(240 - (PANEL_W + ST7789_COL_OFFSET)); // 53
        case 270: return ST7789_ROW_OFFSET;                      // 40
        default:  return ST7789_COL_OFFSET;                      // 52
    }
}
static uint16_t panelRowStart(void) {
    // LovyanGFX _rowstart, derived per rotation (see table above).
    switch (CHGAME_PANEL_ROTATION) {
        case 90:  return (uint16_t)(240 - (PANEL_W + ST7789_COL_OFFSET)); // 53
        case 180: return ST7789_ROW_OFFSET;                      // 40
        case 270: return ST7789_COL_OFFSET;                      // 52
        default:  return ST7789_ROW_OFFSET;                      // 40
    }
}

// ---------------------------------------------------------------------------
// ST7789 initialisation (135x240 portrait; the sequence is the common one
// for ST7789V IPS panels - COLMOD 0x05 = 16 bpp, INVON, NORON, DISPON)
// ---------------------------------------------------------------------------
static void panelClear(uint16_t rgb565 = 0x0000);

static void panelInit() {
    // Display power rail first (GPIO14 on the TTGO T-Display - "mandatory",
    // same as nestickle's display init). 50 ms before anything else.
    if (CHGAME_PIN_TFT_PWR >= 0) {
        pinMode(CHGAME_PIN_TFT_PWR, OUTPUT);
        digitalWrite(CHGAME_PIN_TFT_PWR, HIGH);
        delay(50);
    }

    // Hardware reset
    if (CHGAME_PIN_TFT_RST >= 0) {
        pinMode(CHGAME_PIN_TFT_RST, OUTPUT);
        digitalWrite(CHGAME_PIN_TFT_RST, HIGH);
        delay(50);
        digitalWrite(CHGAME_PIN_TFT_RST, LOW);
        delay(10);
        digitalWrite(CHGAME_PIN_TFT_RST, HIGH);
        delay(120);
    }

    panelCmd(0x01);  // SWRESET
    delay(150);
    panelCmd(0x11);  // SLPOUT
    delay(120);
    panelCmd(0x3A);  // COLMOD: 0x05 = 16 bits/px (RGB565)
    panelData(0x05);
    panelCmd(0x36);  // MADCTL: rotation + colour order (rotationMadctl())
    panelData(s_madctl);
    if (s_inverted) panelCmd(0x21);   // INVON (IPS panels)
    panelCmd(0x13);  // NORON
    delay(10);
    panelCmd(0x29);  // DISPON
    delay(10);

    // Clear the WHOLE panel before the backlight comes up: the game only
    // repaints its 128x128 window, so anything outside it (power-on GRAM
    // noise, the previous program's pixels) would otherwise stay garbage.
    // Black through the palette-independent path (raw RGB565 zeros).
    panelClear();

    // Backlight on (PWM-capable pin; plain on/off here)
    if (CHGAME_PIN_TFT_BL >= 0) {
        pinMode(CHGAME_PIN_TFT_BL, OUTPUT);
        digitalWrite(CHGAME_PIN_TFT_BL, CHGAME_TFT_BL_ON ? HIGH : LOW);
    }
}

/// Fill the panel's VISIBLE area with one RGB565 colour, ignoring the game
/// window placement. Used once at init so the strips around the game window
/// are black instead of power-on GRAM noise. The visible area is the whole
/// logical panel (panelColStart()/panelRowStart() + the rotated extents) -
/// filling the whole 240x320 GRAM instead would waste ~2/3 of the SPI time
/// on invisible pixels.
static void panelClear(uint16_t rgb565) {
    // Logical panel extents for the rotation (LovyanGFX _width/_height).
    uint16_t lw = (CHGAME_PANEL_ROTATION == 90 || CHGAME_PANEL_ROTATION == 270)
                ? PANEL_H : PANEL_W;
    uint16_t lh = (CHGAME_PANEL_ROTATION == 90 || CHGAME_PANEL_ROTATION == 270)
                ? PANEL_W : PANEL_H;

    // Window over the visible area, then stream flat colour pixels.
    panelWindow(panelColStart(), panelRowStart(),
                (uint16_t)(panelColStart() + lw - 1),
                (uint16_t)(panelRowStart() + lh - 1));

    uint8_t buf[256];
    for (int i = 0; i < 128; i++) {
        buf[2 * i] = rgb565 >> 8;
        buf[2 * i + 1] = rgb565 & 0xFF;
    }
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    for (uint32_t n = (uint32_t)lw * lh * 2u; n;) {
        uint32_t k = n < sizeof(buf) ? n : sizeof(buf);
        s_spi.writeBytes(buf, k);
        n -= k;
    }
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

// ---------------------------------------------------------------------------
// gfx__begin / gfx__begin12
// ---------------------------------------------------------------------------
void gfx__begin(uint8_t spiDiv, uint8_t colorMode) {
    s_spiDiv = spiDiv;
    s_colorMode = colorMode;

    pinMode(CHGAME_PIN_TFT_DC, OUTPUT);
    pinMode(CHGAME_PIN_TFT_CS, OUTPUT);
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
    s_spi.begin(CHGAME_PIN_TFT_SCLK, -1, CHGAME_PIN_TFT_MOSI, CHGAME_PIN_TFT_CS);
    s_spi.beginTransaction(SPISettings(spiClockHz(), SPI_MSBFIRST, SPI_MODE0));
    panelInit();
    s_began = true;
}

/// The game calls gfx_begin(GFX_DIV2, GFX_12BPP); on the real CHGfx that
/// picks a 12-bit wire format. Here the wire format is always RGB565 -
/// the palette LUT caps us at 16 colours either way - so this just starts
/// the panel with the 12-bit mode remembered.
void gfx__begin12(uint8_t spiDiv) {
    gfx__begin(spiDiv, GFX_12BPP);
}

// ---------------------------------------------------------------------------
// Panel knobs
// ---------------------------------------------------------------------------
void gfx_setSpiDiv(uint8_t div) {
    s_spiDiv = div;
    if (s_began) s_spi.beginTransaction(SPISettings(spiClockHz(), SPI_MSBFIRST, SPI_MODE0));
}

void gfx_setColorMode(uint8_t mode) { s_colorMode = mode; }
uint8_t  gfx_colorMode(void)       { return s_colorMode; }
uint8_t  gfx_spiDiv(void)          { return s_spiDiv; }
uint32_t gfx_spiHz(void)           { return spiClockHz(); }

void gfx_setPanelOffsets(uint8_t madctl, uint8_t colStart, uint8_t rowStart) {
    s_madctl = madctl;
    s_colStart = colStart;
    s_rowStart = rowStart;
    if (s_began) { panelCmd(0x36); panelData(s_madctl); }
}

void gfx_setInverted(bool on) {
    if (on == s_inverted) return;
    s_inverted = on;
    if (s_began) panelCmd(on ? 0x21 : 0x20);
}

/// ST7789 frame-rate registers (0xB1..0xB3). Accepted for API parity;
/// the panel's internal oscillator is fine for a game at 60 fps.
void gfx_setPanelFrameRate(uint8_t rtna, uint8_t fpa, uint8_t bpa) {
    (void)rtna; (void)fpa; (void)bpa;
}

// ---------------------------------------------------------------------------
// Flush: 4 bpp gfx_fb -> RGB565 through the palette -> SPI
// ---------------------------------------------------------------------------
/// Expand one framebuffer row (GFX_W/2 bytes, 2 px each) into big-endian
/// RGB565, using the palette as it should reach the panel (fade applied).
/// Even x (the low nibble) is the left pixel of the pair: it goes out first.
static void expandRow(const uint8_t *src, uint8_t *dst, const uint16_t *pal) {
    for (int i = 0; i < GFX_FB_STRIDE; i++) {
        uint8_t b = src[i];
        uint16_t lo = pal[b & 0x0F];   // even x
        uint16_t hi = pal[b >> 4];     // odd x
        dst[0] = lo >> 8; dst[1] = lo & 0xFF;
        dst[2] = hi >> 8; dst[3] = hi & 0xFF;
        dst += 4;
    }
}

void gfx__flushImpl(void) {
    if (!s_began) return;

    // Palette as it should reach the panel (applies the fade, reports
    // whether it changed - we resend it every flush anyway; 32 bytes).
    uint16_t pal[16];
    gfx__paletteTake(pal);

    // Game window placement inside the physical panel, LovyanGFX-style:
    // CASET = logical x + panelColStart(), RASET = logical y +
    // panelRowStart() (plus any gfx_setPanelOffsets() override). The
    // controller's MADCTL bits do the mirroring; the stream below stays
    // row-major in logical coordinates, exactly like LovyanGFX's.
    {
        uint16_t gx = (uint16_t)(GFX_PANEL_X + s_colStart) + panelColStart();
        uint16_t gy = (uint16_t)(GFX_PANEL_Y + s_rowStart) + panelRowStart();
        panelWindow(gx, gy,
                    (uint16_t)(gx + GFX_W - 1), (uint16_t)(gy + GFX_H - 1));
    }

    static uint8_t row[GFX_W * 2];
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    for (int y = 0; y < GFX_H; y++) {
        expandRow(gfx_fb + y * GFX_FB_STRIDE, row, pal);
        s_spi.writeBytes(row, sizeof(row));
    }
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

void gfx_flush(void)      { gfx__flushImpl(); }
void gfx_flushAsync(void) { gfx__flushImpl(); }   // nothing is ever in flight
bool gfx_busy(void)       { return false; }
void gfx_wait(void)       { }
int  gfx_flushRow(void)   { return 0; }
void gfx_waitRow(int)     { }

// ---------------------------------------------------------------------------
// Panel-level helpers (API parity; no direct-panel mode on the shim)
// ---------------------------------------------------------------------------
void gfx_select(void)   { digitalWrite(CHGAME_PIN_TFT_CS, LOW); }
void gfx_deselect(void) { digitalWrite(CHGAME_PIN_TFT_CS, HIGH); }

void gfx_setWindow(uint8_t x, uint8_t y, uint8_t w, uint8_t h) {
    panelWindow(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
}

void gfx_cmd(uint8_t c)    { panelCmd(c); }
void gfx_data8(uint8_t d)  { panelData(d); }

void gfx_writeColorLut(void)      { panelCmd(0x2D); }
void gfx_setWriteColorLut(bool on) { s_lutWrite = on; }

/// Fill a rectangle with one RGB565 colour, bypassing the palette.
void gfx_directFillRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565) {
    if (!s_began) return;
    uint16_t gx = (uint16_t)(GFX_PANEL_X + x) + panelColStart();
    uint16_t gy = (uint16_t)(GFX_PANEL_Y + y) + panelRowStart();
    panelWindow(gx, gy,
                (uint16_t)(gx + w - 1), (uint16_t)(gy + h - 1));
    uint8_t buf[128];
    for (int i = 0; i < 64; i++) { buf[2 * i] = rgb565 >> 8; buf[2 * i + 1] = rgb565 & 0xFF; }
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    for (uint32_t n = (uint32_t)w * h; n;) {
        uint32_t k = n < 64 ? n : 64;
        s_spi.writeBytes(buf, k * 2);
        n -= k;
    }
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

/// Push raw bytes to the panel (halfword = send as 16-bit big-endian).
void gfx_directBlit(const void *data, uint32_t bytes, bool halfword) {
    if (!s_began) return;
    (void)halfword;   // the shim always sends big-endian bytes as-is
    digitalWrite(CHGAME_PIN_TFT_DC, HIGH);
    digitalWrite(CHGAME_PIN_TFT_CS, LOW);
    s_spi.writeBytes((const uint8_t *)data, bytes);
    digitalWrite(CHGAME_PIN_TFT_CS, HIGH);
}

void gfx_blockingWrite(const uint8_t *data, uint32_t bytes) {
    gfx_directBlit(data, bytes, false);
}

// ---------------------------------------------------------------------------
// 4 bpp -> RGB565 converters (used by nothing in a plain game, but the
// real header declares them; kept so ports can reuse flash-resident art)
// ---------------------------------------------------------------------------
uint32_t gfx_convertRows_ram(uint8_t *dst, uint16_t row, uint16_t rows) {
    uint16_t pal[16];
    gfx__paletteTake(pal);
    uint32_t n = 0;
    for (uint16_t r = 0; r < rows; r++) {
        uint16_t y = row + r;
        if (y >= GFX_H) break;
        expandRow(gfx_fb + (uint32_t)y * GFX_FB_STRIDE, dst, pal);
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
// gfx_nearest() lives in the portable CHGfx_palette.cpp (shared by both
// backends) - not defined here.