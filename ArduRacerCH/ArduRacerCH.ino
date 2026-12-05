// ARDURACER CH — Reimagined Top-Down Drift Time-Trial Racer for CHGame
// 50 circuits across 10 Scenic 16-Color Biomes (Earth Classics, Volcano, Coastal, Jungle, Cyber & Moon):
//   - SRAM-resident (RAMFUNC) 4-bit tile blitter with 2x race mode & continuous smooth zoom
//   - 32-angle sculpted F1/GT car sprite with dynamic shadow, brake lights & nitro flames
//   - True 2D arcade drift physics: slip angle, braking, power-drifting, Tier 1/2 Mini-Turbo boost
//   - Pixel-accurate 3-surface detection (Asphalt, Rumble Kerbs, Off-Road)
//   - Persistent world-space tire skid marks, smoke/spark/dirt particles, camera look-ahead
//   - Interpolated holographic Time-Trial Ghost Car & live checkpoint split deltas
//   - 4-stat Car Tuning Garage (Top Speed, Accel, Grip, Drift), Trophy Room & Flash Save
//
// Controls:
//   LEFT/RIGHT : Steer / Counter-steer    A      : Accelerate / Select
//   B          : Brake / Hold+Steer Drift SELECT : Toggle Minimap / Ghost
//   START      : Pause (hold 3s to return to CHGame menu)

#include <CHGame.h>
#include "TrackData.h"
#include "Assets.h"

// ------------------------------------------------------------------ palette & biomes
#define RGB(r, g, b) ((uint16_t)((((r) * 17 >> 3) << 11) | (((g) * 17 >> 2) << 5) | ((b) * 17 >> 3)))

enum : uint8_t {
  C_INK = 0, C_ROAD0, C_ROAD1, C_LINE, C_KERB_A, C_KERB_B,
  C_OFF0, C_OFF1, C_OFF2, C_PROP,
  C_CAR_A, C_CAR_B, C_CYAN, C_GREEN, C_SILVER, C_WHITE
};

static uint16_t palette[16] = {
  RGB(1, 1, 2),   // 0  INK
  RGB(4, 4, 5),   // 1  ROAD0
  RGB(6, 6, 7),   // 2  ROAD1
  RGB(13, 13, 10),// 3  LINE
  RGB(14, 2, 2),  // 4  KERB_A
  RGB(15, 15, 14),// 5  KERB_B
  RGB(3, 10, 3),  // 6  OFF0
  RGB(2, 7, 2),   // 7  OFF1
  RGB(6, 13, 4),  // 8  OFF2
  RGB(9, 6, 3),   // 9  PROP
  RGB(15, 2, 2),  // 10 CAR_A (Racing Red)
  RGB(15, 11, 2), // 11 CAR_B (Gold / Sparks T1)
  RGB(3, 13, 15), // 12 CYAN  (Turbo / Ghost / Sparks T2)
  RGB(3, 14, 4),  // 13 GREEN (Checkpoint / GO / Fast split)
  RGB(11, 12, 13),// 14 SILVER (Smoke / UI)
  RGB(15, 15, 15) // 15 WHITE
};

// Biome palettes override slots 1..9
static constexpr uint8_t NUM_BIOMES = 10;
static const uint16_t BIOMES[NUM_BIOMES][9] = {
  // 0: EMERALD CIRCUIT (Stages 1-5)
  { RGB(4,4,5), RGB(6,6,7), RGB(13,13,10), RGB(14,2,2), RGB(15,15,14),
    RGB(3,10,3), RGB(2,7,2), RGB(6,13,4), RGB(9,6,3) },
  // 1: SUNSET CANYON (Stages 6-10)
  { RGB(5,4,4), RGB(7,6,5), RGB(15,12,7), RGB(14,6,1), RGB(15,14,12),
    RGB(12,7,3), RGB(9,5,2), RGB(14,10,5), RGB(7,3,2) },
  // 2: MIDNIGHT NEON (Stages 11-15)
  { RGB(2,3,5), RGB(3,5,7), RGB(6,13,15), RGB(13,2,11), RGB(4,14,15),
    RGB(1,2,5), RGB(1,1,3), RGB(4,5,10), RGB(6,3,8) },
  // 3: ALPINE FROST (Stages 16-20)
  { RGB(4,5,6), RGB(6,7,8), RGB(14,15,15), RGB(2,7,14), RGB(15,15,15),
    RGB(11,13,14), RGB(8,10,12), RGB(14,15,15), RGB(3,7,5) },
  // 4: VOLCANO CALDERA (Stages 21-25) — Charred basalt, lava kerbs, molten cracks
  { RGB(3,2,2), RGB(5,3,3), RGB(15,10,3), RGB(15,3,1), RGB(15,11,2),
    RGB(4,2,2), RGB(2,1,1), RGB(14,4,1), RGB(7,3,2) },
  // 5: COASTAL RIVIERA (Stages 26-30) — Sun-bleached tarmac, coral/teal kerbs, beach sand
  { RGB(5,6,7), RGB(7,8,9), RGB(15,15,14), RGB(15,4,3), RGB(3,13,14),
    RGB(14,12,7), RGB(2,9,12), RGB(15,15,13), RGB(3,11,5) },
  // 6: JUNGLE RUINS (Stages 31-35) — Mossy stone road, Aztec gold/crimson kerbs, dense canopy
  { RGB(4,5,4), RGB(6,7,5), RGB(14,12,6), RGB(14,10,2), RGB(12,2,2),
    RGB(1,7,2), RGB(1,4,1), RGB(5,11,3), RGB(8,7,5) },
  // 7: CYBER HYPERGRID (Stages 36-40) — Synthwave violet tarmac, neon-pink/cyan kerbs
  { RGB(2,1,4), RGB(4,2,7), RGB(4,15,8), RGB(15,2,10), RGB(3,14,15),
    RGB(3,1,6), RGB(1,0,3), RGB(8,2,13), RGB(3,11,14) },
  // 8: LUNAR SEA (Stages 41-45) — Sunlit Moon regolith & NASA gold kerbs
  { RGB(3,3,4), RGB(5,5,6), RGB(14,15,15), RGB(15,11,2), RGB(14,14,15),
    RGB(8,8,9), RGB(5,5,6), RGB(12,12,13), RGB(4,9,13) },
  // 9: DARKSIDE MOON (Stages 46-50) — Obsidian lunar craters & beacon kerbs
  { RGB(2,2,4), RGB(4,4,7), RGB(5,15,14), RGB(14,3,13), RGB(15,13,4),
    RGB(3,3,5), RGB(1,1,3), RGB(6,7,10), RGB(3,12,13) },
};

static const char * const BIOME_NAMES[NUM_BIOMES] = {
  "EMERALD", "CANYON", "MIDNIGHT", "ALPINE",
  "VOLCANO", "COASTAL", "JUNGLE", "CYBER",
  "LUNAR", "DARKSIDE"
};

static const char * const OFFROAD_LABELS[NUM_BIOMES] = {
  "GRASS", "SAND", "OFFRD", "SNOW",
  "ASH", "SAND", "MUD", "GRID",
  "DUST", "DUST"
};

static inline uint8_t biomeForStage(uint8_t stageIdx) {
  uint8_t b = stageIdx / 5;
  return b < NUM_BIOMES ? b : (NUM_BIOMES - 1);
}

static void setBiome(uint8_t stageIdx) {
  uint8_t b = biomeForStage(stageIdx);
  for (uint8_t i = 0; i < 9; i++) palette[1 + i] = BIOMES[b][i];
  gfx_setPalette(palette, 16);
}

// ------------------------------------------------------------------ trig LUT (Q8)
// 64-entry quarter-wave sine (0..90 deg), values 0..256
static const uint16_t QSIN[65] = {
    0,  6, 13, 19, 25, 31, 38, 44, 50, 56, 62, 68, 74, 80, 86, 92,
   98,104,109,115,121,126,132,137,142,147,152,157,162,167,172,177,
  181,185,190,194,198,202,206,209,213,216,220,223,226,229,231,234,
  237,239,241,243,245,247,248,250,251,252,253,254,255,255,256,256,256
};

static int16_t sin256(uint8_t a) {
  uint8_t q = a >> 6;
  uint8_t idx = a & 63;
  if (q == 0) return (int16_t)QSIN[idx];
  if (q == 1) return (int16_t)QSIN[64 - idx];
  if (q == 2) return -(int16_t)QSIN[idx];
  return -(int16_t)QSIN[64 - idx];
}
static int16_t cos256(uint8_t a) { return sin256((uint8_t)(a + 64)); }

// ------------------------------------------------------------------ audio
AUDIO_STEPS(S_CLICK)   = { AUDIO_STEP(1800, 0, 12) };
AUDIO_STEPS(S_SEL)     = { AUDIO_STEP(1400, 2100, 28) };
AUDIO_STEPS(S_COUNT)   = { AUDIO_STEP(880, 0, 120) };
AUDIO_STEPS(S_GO)      = { AUDIO_STEP(1320, 1760, 220) };
AUDIO_STEPS(S_CP)      = { AUDIO_STEP(1200, 1800, 40), AUDIO_STEP(2000, 0, 50) };
AUDIO_STEPS(S_BOOST1)  = { AUDIO_STEP(600, 1600, 90), AUDIO_STEP(1600, 2200, 60) };
AUDIO_STEPS(S_BOOST2)  = { AUDIO_STEP(700, 2000, 90), AUDIO_STEP(2000, 2900, 110) };
AUDIO_STEPS(S_LAP)     = { AUDIO_STEP(1046, 0, 60), AUDIO_STEP(1318, 0, 60), AUDIO_STEP(1568, 0, 110) };
AUDIO_STEPS(S_BEST)    = { AUDIO_STEP(1046, 0, 50), AUDIO_STEP(1318, 0, 50), AUDIO_STEP(1568, 0, 50), AUDIO_STEP(2093, 0, 160) };
AUDIO_STEPS(S_BACK)    = { AUDIO_STEP(900, 600, 35) };

enum : uint8_t {
  SFX_CLICK, SFX_SEL, SFX_COUNT, SFX_GO, SFX_CP,
  SFX_BOOST1, SFX_BOOST2, SFX_LAP, SFX_BEST, SFX_BACK, SFX_COUNT_N
};

const audio::Effect SOUNDS[SFX_COUNT_N] = {
  AUDIO_EFFECT(S_CLICK, 0),
  AUDIO_EFFECT(S_SEL, 1),
  AUDIO_EFFECT(S_COUNT, 3),
  AUDIO_EFFECT(S_GO, 4),
  AUDIO_EFFECT(S_CP, 2),
  AUDIO_EFFECT(S_BOOST1, 3 | audio::GLIDE),
  AUDIO_EFFECT(S_BOOST2, 4 | audio::GLIDE),
  AUDIO_EFFECT(S_LAP, 4),
  AUDIO_EFFECT(S_BEST, 5),
  AUDIO_EFFECT(S_BACK, 1),
};

// Lightweight melody player for ArduRacerFx chiptunes (runs in audio tick)
static const uint8_t *melPtr = nullptr;
static uint16_t melIdx = 0;
static uint8_t melTicks = 0;
static bool melLoop = false;

static void playMelody(const uint8_t *m, bool loop = true) {
  if (melPtr == m) return;
  melPtr = m; melIdx = 0; melTicks = 0; melLoop = loop;
}
static void stopMelody() { melPtr = nullptr; melTicks = 0; }

// ------------------------------------------------------------------ save data
struct SaveData {
  uint16_t bestTimes[NUM_STAGES]; // centiseconds (0 = none)
  uint8_t maxStage;               // 1..20
  uint8_t musicOn;
  uint8_t sfxOn;
  uint8_t mapOn;
  uint8_t ghostOn;
  uint8_t tuneSpeed;              // 0..7 (default 4)
  uint8_t tuneAccel;              // 0..7 (default 4)
  uint8_t tuneGrip;               // 0..7 (default 4)
  uint8_t tuneDrift;              // 0..7 (default 4)
};

static const uint32_t SAVE_MAGIC = save::magic("ARDR");
static SaveData sd;
static bool saveDue = false;

static void initDefaultSave() {
  for (uint8_t i = 0; i < NUM_STAGES; i++) sd.bestTimes[i] = 0;
  sd.maxStage = 1;
  sd.musicOn = 1;
  sd.sfxOn = 1;
  sd.mapOn = 1;
  sd.ghostOn = 1;
  sd.tuneSpeed = 4;
  sd.tuneAccel = 4;
  sd.tuneGrip = 4;
  sd.tuneDrift = 4;
}

static void playSfx(uint8_t id, uint8_t semi = 0) {
  if (!sd.sfxOn) return;
  if (semi) audio::sfx(id, semi);
  else audio::sfx(id);
}

// ------------------------------------------------------------------ game state
enum : uint8_t {
  ST_TITLE, ST_STAGE_SEL, ST_TUNE, ST_ZOOM, ST_COUNTDOWN,
  ST_RACE, ST_PAUSE, ST_RESULTS, ST_TROPHIES, ST_OPTIONS
};

static uint8_t state = ST_TITLE;
static uint8_t cursor = 0;
static uint8_t bp, jp, prevB;
#define BP(b) (bp & (b))
#define JP(b) (jp & (b))
static uint16_t frame = 0;
static uint16_t rng = 0xBEEF;
static uint16_t rnd(uint16_t n) {
  rng ^= rng << 7; rng ^= rng >> 9; rng ^= rng << 8;
  return n ? (rng % n) : 0;
}

// Current stage info
static uint8_t curStage = 0; // 0..NUM_STAGES-1
static inline uint8_t curBiome() { return biomeForStage(curStage); }
static inline bool isMoonStage() { return curStage >= 40; }
static uint8_t mapSize = 10;
static const uint8_t *mapPtr = STAGE_DATA;

static inline uint8_t getTile(int16_t tx, int16_t ty) {
  if (tx < 0 || ty < 0 || tx >= mapSize || ty >= mapSize) return 22;
  return mapPtr[tx + ty * mapSize];
}

// Checkpoints
struct CP { uint8_t x, y, passed; };
static CP cps[MAX_CHECKPOINTS];
static uint8_t cpCount = 0;
static uint8_t cpPassed = 0;
static uint16_t bestSplits[MAX_CHECKPOINTS]; // centiseconds
static uint16_t curSplits[MAX_CHECKPOINTS];
static int16_t splitDelta = 0;
static uint8_t splitTimer = 0;

// Race car physics (Q24.8 pos, Q8.8 vel)
static constexpr uint8_t TIMED_LAPS = 5;
static int32_t carX, carY;
static int16_t carVx, carVy;
static uint16_t carAng;       // 0..65535 (0=North, 16384=East, 32768=South, 49152=West)
static int16_t driftSlip;     // visual drift yaw offset (-8192..+8192)
static uint8_t drifting;      // 0=none, 1=left, 2=right
static uint8_t driftCharge;   // 0..90
static uint8_t boostTimer;    // >0 while mini-turbo active
static uint8_t boostTier;     // 1 or 2
static uint8_t surface;       // 0=asphalt, 1=kerb, 2=offroad
static uint8_t braking;       // 1 if B held
static uint8_t shakeT;        // screen shake frames
static int16_t camX, camY;    // smoothed camera world pixel top-left
static int16_t leadX, leadY;  // velocity look-ahead Q8

// Tuned stats
static int16_t stMaxSpeed;    // Q8.8 px/frame
static int16_t stAccel;       // Q8.8 px/frame^2
static int16_t stTurn;        // angle units/frame
static uint8_t stDriftRate;   // drift charge rate

// Lap timing (milliseconds)
static uint32_t lapMs[TIMED_LAPS];
static uint8_t curLap = 0;
static bool lapActive = false;
static bool newBestLap = false;
static uint8_t lastTileX = 255, lastTileY = 255, lastTileId = 22;
static uint16_t zoomTick = 0;
static uint16_t countTick = 0;
static uint8_t resultsTab = 0;
static uint8_t trophyPage = 0;

// World-space tire skid marks (ring buffer)
static constexpr uint8_t MAX_SKIDS = 96;
struct Skid { int16_t x, y; uint8_t col; };
static Skid skids[MAX_SKIDS];
static uint8_t skidHead = 0, skidCount = 0;

// Particles (smoke, drift sparks, offroad dirt, boost flames)
static constexpr uint8_t MAX_PARTS = 28;
struct Part { int16_t x, y; int8_t vx, vy; uint8_t life, col; };
static Part parts[MAX_PARTS];

// Time-Trial Ghost Car (in-session best lap)
static constexpr uint16_t GHOST_MAX = 240;
struct GhostPt { uint16_t x, y; uint8_t ang5; }; // 5 bytes? Pack into 4 bytes!
// Packed 4 bytes: x (11 bits: 0..2047), y (11 bits: 0..2047), ang5 (5 bits: 0..31), boost (1 bit) = 28 bits -> uint32_t!
static uint32_t ghostRec[GHOST_MAX];
static uint32_t ghostBest[GHOST_MAX];
static uint16_t ghostRecN = 0, ghostBestN = 0;
static uint8_t ghostStep = 10; // frames per sample (10 for 10x10/16x16, 20 for 30x30)
static uint16_t ghostTick = 0;
static uint8_t ghostStage = 255;

static inline uint32_t packGhost(int16_t x, int16_t y, uint8_t ang5, uint8_t bst) {
  uint32_t ux = (uint32_t)(x < 0 ? 0 : (x > 2047 ? 2047 : x));
  uint32_t uy = (uint32_t)(y < 0 ? 0 : (y > 2047 ? 2047 : y));
  return ux | (uy << 11) | ((uint32_t)(ang5 & 31) << 22) | ((uint32_t)(bst ? 1 : 0) << 27);
}
static inline int16_t ghostX(uint32_t g) { return (int16_t)(g & 2047); }
static inline int16_t ghostY(uint32_t g) { return (int16_t)((g >> 11) & 2047); }
static inline uint8_t ghostA(uint32_t g) { return (uint8_t)((g >> 22) & 31); }

// ------------------------------------------------------------------ SRAM-resident tile & surface engine
static inline uint8_t baseTileId(uint8_t t) {
  if (t == 24 || t == 26) return 0;
  if (t == 25 || t == 27) return 1;
  return t < 24 ? t : 22;
}

// Sample exact 4-bit color index of a world pixel (wx, wy) directly from BASE_TILES
static uint8_t sampleWorldColor(int16_t wx, int16_t wy) {
  if (wx < 0 || wy < 0) return C_OFF0;
  int16_t tx = wx >> 6;
  int16_t ty = wy >> 6;
  if (tx >= mapSize || ty >= mapSize) return C_OFF0;
  uint8_t t = baseTileId(mapPtr[tx + ty * mapSize]);
  uint8_t bi = TILE_BASE[t];
  uint8_t xf = TILE_XFORM[t];
  uint8_t lx = (uint8_t)((wx & 63) >> 1); // 0..31
  uint8_t ly = (uint8_t)((wy & 63) >> 1); // 0..31
  if (xf & 1) lx = 31 - lx;
  if (xf & 2) ly = 31 - ly;
  if (xf & 4) { uint8_t tmp = lx; lx = ly; ly = tmp; }
  uint8_t b = BASE_TILES[bi][(ly << 4) + (lx >> 1)];
  return (lx & 1) ? (b & 0x0F) : (b >> 4);
}

static uint8_t sampleSurface(int16_t wx, int16_t wy) {
  uint8_t c = sampleWorldColor(wx, wy);
  if (c == C_KERB_A || c == C_KERB_B) return 1; // kerb
  if (c >= C_OFF0) return 2;                    // off-road
  return 0;                                     // asphalt
}

// Fast SRAM-resident 2x tile blitter (32x32 -> 64x64 directly into gfx_fb!)
RAMFUNC(blitTile64) static void blitTile64(int16_t dx, int16_t dy, uint8_t tileId) {
  uint8_t t = baseTileId(tileId);
  uint8_t bi = TILE_BASE[t];
  uint8_t xf = TILE_XFORM[t];
  const uint8_t *src = BASE_TILES[bi];

  int16_t x0 = dx < 0 ? 0 : dx;
  int16_t x1 = dx + 64 > 128 ? 128 : dx + 64;
  int16_t y0 = dy < 0 ? 0 : dy;
  int16_t y1 = dy + 64 > 128 ? 128 : dy + 64;
  if (x0 >= x1 || y0 >= y1) return;

  bool fx = (xf & 1) != 0;
  bool fy = (xf & 2) != 0;
  bool tr = (xf & 4) != 0;

  // Fast path: non-transposed & even dx -> write whole bytes (2 pixels at a time)!
  for (int16_t py = y0; py < y1; py++) {
    uint8_t ly = (uint8_t)((py - dy) >> 1);
    if (fy) ly = 31 - ly;
    uint8_t *row = gfx_fb + (py << 6); // 64 bytes/row

    if (!tr && ((dx & 1) == 0) && ((x0 & 1) == 0) && ((x1 & 1) == 0)) {
      const uint8_t *srow = src + (ly << 4);
      int16_t px = x0;
      uint8_t lx = (uint8_t)((px - dx) >> 1);
      if (!fx) {
        for (; px < x1; px += 2, lx++) {
          uint8_t b = srow[lx >> 1];
          uint8_t c = (lx & 1) ? (b & 0x0F) : (b >> 4);
          row[px >> 1] = (uint8_t)(c | (c << 4));
        }
      } else {
        lx = 31 - lx;
        for (; px < x1; px += 2, lx--) {
          uint8_t b = srow[lx >> 1];
          uint8_t c = (lx & 1) ? (b & 0x0F) : (b >> 4);
          row[px >> 1] = (uint8_t)(c | (c << 4));
        }
      }
    } else {
      for (int16_t px = x0; px < x1; px++) {
        uint8_t lx = (uint8_t)((px - dx) >> 1);
        if (fx) lx = 31 - lx;
        uint8_t sx = tr ? ly : lx;
        uint8_t sy = tr ? lx : ly;
        uint8_t b = src[(sy << 4) + (sx >> 1)];
        uint8_t c = (sx & 1) ? (b & 0x0F) : (b >> 4);
        uint8_t &dst = row[px >> 1];
        if (px & 1) dst = (uint8_t)((dst & 0x0F) | (c << 4));
        else        dst = (uint8_t)((dst & 0xF0) | c);
      }
    }
  }
}

// Fast SRAM-resident arbitrary-scale tile blitter (for smooth continuous zoom & minimaps!)
RAMFUNC(blitTileScaled) static void blitTileScaled(int16_t dx, int16_t dy, uint8_t sz, uint8_t tileId, int16_t maxX = 128) {
  if (sz == 0) return;
  uint8_t t = baseTileId(tileId);
  const uint8_t *src = BASE_TILES[TILE_BASE[t]];
  uint8_t xf = TILE_XFORM[t];
  bool fx = (xf & 1) != 0;
  bool fy = (xf & 2) != 0;
  bool tr = (xf & 4) != 0;

  int16_t x0 = dx < 0 ? 0 : dx;
  int16_t x1 = dx + sz > maxX ? maxX : dx + sz;
  int16_t y0 = dy < 0 ? 0 : dy;
  int16_t y1 = dy + sz > 128 ? 128 : dy + sz;
  if (x0 >= x1 || y0 >= y1) return;

  uint16_t step = (uint16_t)((32u << 8) / sz);
  uint16_t syAcc = (uint16_t)((y0 - dy) * step);
  for (int16_t py = y0; py < y1; py++, syAcc += step) {
    uint8_t ly = (uint8_t)(syAcc >> 8);
    if (ly > 31) ly = 31;
    if (fy) ly = 31 - ly;
    uint8_t *row = gfx_fb + (py << 6);
    uint16_t sxAcc = (uint16_t)((x0 - dx) * step);
    for (int16_t px = x0; px < x1; px++, sxAcc += step) {
      uint8_t lx = (uint8_t)(sxAcc >> 8);
      if (lx > 31) lx = 31;
      if (fx) lx = 31 - lx;
      uint8_t sx = tr ? ly : lx;
      uint8_t sy = tr ? lx : ly;
      uint8_t b = src[(sy << 4) + (sx >> 1)];
      uint8_t c = (sx & 1) ? (b & 0x0F) : (b >> 4);
      uint8_t &dst = row[px >> 1];
      if (px & 1) dst = (uint8_t)((dst & 0x0F) | (c << 4));
      else        dst = (uint8_t)((dst & 0xF0) | c);
    }
  }
}

// Draw 32-angle car sprite (16x16) with optional drop shadow, ghost dither, or brake glow
static void drawCarSprite(int16_t cx, int16_t cy, uint8_t ang32, bool ghost, bool brakeGlow) {
  ang32 &= 31;
  uint8_t spIdx;
  bool fx = false, fy = false;
  if (ang32 <= 8)       { spIdx = ang32; }
  else if (ang32 <= 16) { spIdx = 16 - ang32; fy = true; }
  else if (ang32 <= 24) { spIdx = ang32 - 16; fx = true; fy = true; }
  else                  { spIdx = 32 - ang32; fx = true; }

  const uint8_t *src = CAR_SPRITES[spIdx];
  int16_t ox = cx - 8;
  int16_t oy = cy - 8;

  // 1) Drop shadow (+2, +2) for real car
  if (!ghost) {
    for (uint8_t y = 0; y < 16; y++) {
      int16_t py = oy + y + 2;
      if ((uint16_t)py >= 128) continue;
      uint8_t sy = fy ? (15 - y) : y;
      const uint8_t *srow = src + (sy << 3);
      for (uint8_t x = 0; x < 16; x++) {
        int16_t px = ox + x + 2;
        if ((uint16_t)px >= 128) continue;
        uint8_t sx = fx ? (15 - x) : x;
        uint8_t b = srow[sx >> 1];
        uint8_t c = (sx & 1) ? (b & 0x0F) : (b >> 4);
        if (c != CAR_TRANSP) gfx_pixel(px, py, C_INK);
      }
    }
  }

  // 2) Main car sprite
  for (uint8_t y = 0; y < 16; y++) {
    int16_t py = oy + y;
    if ((uint16_t)py >= 128) continue;
    uint8_t sy = fy ? (15 - y) : y;
    const uint8_t *srow = src + (sy << 3);
    for (uint8_t x = 0; x < 16; x++) {
      int16_t px = ox + x;
      if ((uint16_t)px >= 128) continue;
      if (ghost && (((px + py + (frame >> 1)) & 1) == 0)) continue;
      uint8_t sx = fx ? (15 - x) : x;
      uint8_t b = srow[sx >> 1];
      uint8_t c = (sx & 1) ? (b & 0x0F) : (b >> 4);
      if (c == CAR_TRANSP) continue;
      if (ghost) {
        c = (c == C_WHITE || c == C_CYAN) ? C_WHITE : C_CYAN;
      } else if (brakeGlow && c == C_CAR_B) {
        c = C_WHITE;
      }
      gfx_pixel(px, py, c);
    }
  }
}

// ------------------------------------------------------------------ text helpers
static void fmtLapTime(char *out, uint16_t cs) {
  if (cs == 0) {
    out[0] = '-'; out[1] = '-'; out[2] = '.'; out[3] = '-'; out[4] = '-'; out[5] = 0;
    return;
  }
  if (cs > 9999) cs = 9999;
  uint8_t sec = (uint8_t)(cs / 100);
  uint8_t hun = (uint8_t)(cs % 100);
  out[0] = sec >= 10 ? ('0' + sec / 10) : ' ';
  out[1] = '0' + (sec % 10);
  out[2] = '.';
  out[3] = '0' + (hun / 10);
  out[4] = '0' + (hun % 10);
  out[5] = 0;
}

static void fmtSignedDelta(char *out, int16_t dcs) {
  uint8_t pos = 0;
  if (dcs < 0) { out[pos++] = '-'; dcs = -dcs; }
  else         { out[pos++] = '+'; }
  if (dcs > 999) dcs = 999;
  out[pos++] = '0' + (dcs / 100);
  out[pos++] = '.';
  out[pos++] = '0' + ((dcs / 10) % 10);
  out[pos++] = '0' + (dcs % 10);
  out[pos] = 0;
}

static void fmtNum(char *out, uint16_t v) {
  char tmp[6]; uint8_t n = 0;
  if (!v) tmp[n++] = '0';
  while (v) { tmp[n++] = '0' + (v % 10); v /= 10; }
  for (uint8_t i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
  out[n] = 0;
}

static int16_t strW(const char *s) { int16_t n = 0; while (*s++) n++; return n * 6; }
static void txShadow(int16_t x, int16_t y, const char *s, uint8_t c) {
  gfx_text(x + 1, y + 1, s, C_INK);
  gfx_text(x, y, s, c);
}
static void txcShadow(int16_t y, const char *s, uint8_t c) {
  txShadow(64 - strW(s) / 2, y, s, c);
}

static void drawLogo(int16_t x, int16_t y) {
  for (uint8_t r = 0; r < LOGO_H; r++) {
    uint8_t c = (r < 5) ? C_WHITE : ((r < 11) ? C_CAR_B : C_CAR_A);
    for (uint8_t col = 0; col < LOGO_W; col++) {
      uint8_t byte = LOGO_BITS[r * 14 + (col >> 3)];
      if (byte & (0x80 >> (col & 7))) {
        gfx_pixel(x + col + 2, y + r + 2, C_INK);
        gfx_pixel(x + col + 1, y + r + 1, C_INK);
        gfx_pixel(x + col, y + r, c);
      }
    }
  }
}

// ------------------------------------------------------------------ particles & skids
static void addSkid(int16_t wx, int16_t wy, uint8_t col) {
  skids[skidHead].x = wx;
  skids[skidHead].y = wy;
  skids[skidHead].col = col;
  skidHead = (skidHead + 1) % MAX_SKIDS;
  if (skidCount < MAX_SKIDS) skidCount++;
}

static void spawnPart(int16_t wx, int16_t wy, int8_t vx, int8_t vy, uint8_t life, uint8_t col) {
  for (uint8_t i = 0; i < MAX_PARTS; i++) {
    if (parts[i].life == 0) {
      parts[i].x = wx; parts[i].y = wy;
      parts[i].vx = vx; parts[i].vy = vy;
      parts[i].life = life; parts[i].col = col;
      return;
    }
  }
}

// ------------------------------------------------------------------ stage loader
static void applyTuning() {
  // Base values matched to ArduRacerFx feel at 60 Hz, enhanced with Drift stat + Biome twists
  uint8_t b = curBiome();
  stMaxSpeed  = 660 + (int16_t)(sd.tuneSpeed - 4) * 56;    // ~2.58 px/frame default
  stAccel     = 19  + (int16_t)(sd.tuneAccel - 4) * 2;     // punchy arcade launch
  stTurn      = 640 + (int16_t)(sd.tuneGrip  - 4) * 54;    // responsive steering
  stDriftRate = (uint8_t)(2 + (sd.tuneDrift >> 1));        // 2..5 charge speed

  // Biome-specific racing twists:
  if (b == 4) { stDriftRate++; }                           // VOLCANO: superheated tires charge drift faster
  else if (b == 5) { stMaxSpeed += 32; }                   // COASTAL: high-speed Riviera slipstream (+5%)
  else if (b == 7) { stMaxSpeed += 64; stAccel += 2; }     // CYBER: overclocked hyper-speed (+10%)
}

static void loadStage(uint8_t idx) {
  if (idx >= NUM_STAGES) idx = 0;
  curStage = idx;
  mapSize = STAGE_SIZES[curStage];
  mapPtr  = STAGE_DATA + STAGE_OFFSETS[curStage];
  setBiome(curStage);
  applyTuning();

  cpCount = 0;
  cpPassed = 0;
  carX = 128 << 8; carY = 128 << 8; carAng = 16384;

  for (uint8_t y = 0; y < mapSize; y++) {
    for (uint8_t x = 0; x < mapSize; x++) {
      uint8_t t = mapPtr[x + y * mapSize];
      if (t == 24) {
        carX = (int32_t)(x * 64 + 12) << 8;
        carY = (int32_t)(y * 64 + 32) << 8;
        carAng = 16384; // East (+X)
      } else if (t == 25) {
        carX = (int32_t)(x * 64 + 32) << 8;
        carY = (int32_t)(y * 64 + 12) << 8;
        carAng = 32768; // South (+Y)
      } else if ((t == 26 || t == 27) && cpCount < MAX_CHECKPOINTS) {
        cps[cpCount].x = x;
        cps[cpCount].y = y;
        cps[cpCount].passed = 0;
        cpCount++;
      }
    }
  }

  carVx = 0; carVy = 0;
  driftSlip = 0; drifting = 0; driftCharge = 0;
  boostTimer = 0; boostTier = 0; surface = 0; braking = 0; shakeT = 0;
  leadX = 0; leadY = 0;

  curLap = 0; lapActive = false; newBestLap = false;
  for (uint8_t i = 0; i < TIMED_LAPS; i++) lapMs[i] = 0;
  lastTileX = (uint8_t)((carX >> 8) >> 6);
  lastTileY = (uint8_t)((carY >> 8) >> 6);
  lastTileId = getTile(lastTileX, lastTileY);

  skidHead = 0; skidCount = 0;
  for (uint8_t i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
  splitTimer = 0;

  // Reset ghost only when switching stages
  ghostStep = (mapSize >= 30) ? 20 : 10;
  ghostRecN = 0;
  ghostTick = 0;
  if (ghostStage != curStage) {
    ghostBestN = 0;
    ghostStage = curStage;
    for (uint8_t i = 0; i < MAX_CHECKPOINTS; i++) bestSplits[i] = 0;
  }

  // Snap camera immediately to car
  int16_t xyMax = mapSize * 64;
  camX = (int16_t)(carX >> 8) - 64;
  camY = (int16_t)(carY >> 8) - 64;
  if (camX < 0) camX = 0;
  if (camY < 0) camY = 0;
  if (camX > xyMax - 128) camX = xyMax - 128;
  if (camY > xyMax - 128) camY = xyMax - 128;
}

// ------------------------------------------------------------------ medal helper
static uint8_t getMedal(uint8_t stageIdx, uint16_t cs) {
  if (cs == 0) return 0;
  if (cs < STAGE_TIMES[stageIdx][0]) return 3; // Gold
  if (cs < STAGE_TIMES[stageIdx][1]) return 2; // Silver
  if (cs < STAGE_TIMES[stageIdx][2]) return 1; // Bronze
  return 0;
}

// ------------------------------------------------------------------ race physics update (60 Hz)
static void updateRace() {
  uint8_t ang8 = (uint8_t)(carAng >> 8);
  int16_t fx = sin256(ang8);
  int16_t fy = -cos256(ang8);
  int16_t rx = cos256(ang8);
  int16_t ry = sin256(ang8);

  // Decompose velocity into forward & lateral components (Q8.8)
  int16_t vFwd = (int16_t)(((int32_t)carVx * fx + (int32_t)carVy * fy) >> 8);
  int16_t vLat = (int16_t)(((int32_t)carVx * rx + (int32_t)carVy * ry) >> 8);

  bool steerL = BP(LEFT_BUTTON) != 0;
  bool steerR = BP(RIGHT_BUTTON) != 0;
  bool gas    = BP(A_BUTTON) != 0;
  braking     = BP(B_BUTTON) != 0;

  // Drift initiation & sustain
  if (braking && (steerL || steerR) && vFwd > 260 && surface != 2) {
    if (!drifting) {
      drifting = steerL ? 1 : 2;
      driftCharge = 0;
    }
  } else if (drifting) {
    // Keep drifting as long as B is held and speed is decent, OR release to fire mini-turbo!
    if (!braking || vFwd < 180 || surface == 2) {
      // Release drift -> check Mini-Turbo!
      if (surface != 2 && driftCharge >= 28) {
        uint8_t bonus = (curBiome() == 7) ? 6 : 0; // CYBER: extended hyper-boost
        if (driftCharge >= 62) {
          boostTier = 2;
          boostTimer = (uint8_t)(46 + sd.tuneDrift * 4 + bonus);
          shakeT = 8;
          playSfx(SFX_BOOST2);
        } else {
          boostTier = 1;
          boostTimer = (uint8_t)(26 + sd.tuneDrift * 3 + bonus);
          shakeT = 5;
          playSfx(SFX_BOOST1);
        }
      }
      drifting = 0;
      driftCharge = 0;
    }
  }

  // Steering
  int16_t turnRate = stTurn;
  if (drifting) {
    // Tighter turn into drift direction, wide counter-steer allowed!
    turnRate = (int16_t)((turnRate * 5) >> 2); // +25%
    int16_t targetSlip = (drifting == 1) ? -5200 : 5200;
    driftSlip += (targetSlip - driftSlip) >> 3;
    // Charge mini-turbo while carving!
    bool carving = (drifting == 1 && steerL) || (drifting == 2 && steerR);
    uint8_t inc = carving ? stDriftRate : 1;
    if (driftCharge < 90) {
      uint16_t nc = driftCharge + inc;
      driftCharge = nc > 90 ? 90 : (uint8_t)nc;
    }
  } else {
    driftSlip -= driftSlip >> 2;
    if (driftSlip > -64 && driftSlip < 64) driftSlip = 0;
  }

  // Speed-sensitive steering (still agile at low speed, crisp at high speed)
  if (vFwd > 30 || vFwd < -30) {
    int16_t dir = (vFwd >= 0) ? 1 : -1;
    if (steerL) carAng -= (uint16_t)(turnRate * dir);
    if (steerR) carAng += (uint16_t)(turnRate * dir);
  } else {
    // Allow slight pivot at standstill like original ArduRacerFx
    if (steerL) carAng -= (uint16_t)(turnRate >> 1);
    if (steerR) carAng += (uint16_t)(turnRate >> 1);
  }

  // Recompute basis after steering
  ang8 = (uint8_t)(carAng >> 8);
  fx = sin256(ang8); fy = -cos256(ang8);
  rx = cos256(ang8); ry = sin256(ang8);

  // Longitudinal acceleration / braking / boost
  int16_t curMax = stMaxSpeed;
  int16_t curAcc = stAccel;
  if (boostTimer > 0) {
    boostTimer--;
    curMax = (int16_t)(stMaxSpeed + (stMaxSpeed >> 2) + (boostTier == 2 ? 48 : 0));
    curAcc = (int16_t)(stAccel * 2 + 8);
    if (vFwd < curMax) vFwd += curAcc;
  } else if (gas) {
    vFwd += curAcc;
  }

  if (braking && !drifting) {
    if (vFwd > 0) {
      vFwd -= (int16_t)(stAccel * 2 + 6);
      if (vFwd < 0) vFwd = 0;
    } else if (!gas) {
      // Gentle reverse
      vFwd -= 6;
      if (vFwd < -180) vFwd = -180;
    }
  } else if (drifting) {
    // Slight drift scrub so player wants to chain boost out of corners
    if (vFwd > (int16_t)(stMaxSpeed * 7 >> 3)) vFwd -= 4;
  }

  // Natural aerodynamic drag
  if (vFwd > 0) {
    vFwd -= (vFwd >> 7) + 2;
    if (vFwd < 0) vFwd = 0;
  } else if (vFwd < 0) {
    vFwd += 3;
    if (vFwd > 0) vFwd = 0;
  }

  // Cap top speed
  if (vFwd > curMax) {
    vFwd -= (vFwd - curMax + 7) >> 3;
  }

  // Surface interaction (3-surface physics!)
  int16_t wx = (int16_t)(carX >> 8);
  int16_t wy = (int16_t)(carY >> 8);
  surface = sampleSurface(wx, wy);

  if (surface == 2) {
    // Off-road: heavy progressive drag (volcano ash is extra harsh; lunar regolith is floatier)
    uint8_t b = curBiome();
    int16_t offPct = isMoonStage() ? 38 : (b == 4 ? 30 : 35);
    int16_t offCap = (int16_t)((stMaxSpeed * offPct) / 100);
    if (vFwd > offCap) {
      vFwd -= isMoonStage() ? 16 : (b == 4 ? 24 : 20);
      if (vFwd < offCap) vFwd = offCap;
    }
    if ((frame & 3) == 0 && vFwd > 80) {
      uint8_t pcol = isMoonStage() ? C_OFF2 : (b == 4 ? ((frame & 4) ? C_CAR_A : C_CAR_B) : (b == 7 ? C_CYAN : C_OFF1));
      spawnPart(wx, wy, (int8_t)(rnd(5) - 2), (int8_t)(rnd(5) - 2), 14, pcol);
    }
  } else if (surface == 1 && vFwd > 250) {
    // Rumble kerb: subtle tactile vibration
    if ((frame & 3) == 0 && shakeT == 0) shakeT = 1;
  }

  // Lateral grip damping (drifting = low lateral grip, lunar = low-G floatier slide, jungle offroad = slick mud)
  if (drifting) {
    vLat -= isMoonStage() ? (vLat >> 4) : (vLat >> 3); // slides smoothly (extra floaty on Moon!)
    // Inject slight outward tail kick when carving
    int16_t kickMag = isMoonStage() ? 20 : 18;
    int16_t kick = (drifting == 1) ? kickMag : -kickMag;
    vLat += kick;
    if (vLat > 260) vLat = 260;
    if (vLat < -260) vLat = -260;
  } else if (surface == 2) {
    vLat -= (curBiome() == 6) ? (vLat >> 3) : (vLat >> 2); // extra-slick jungle mud!
  } else {
    // Snappy grip scaled by tuneGrip (subtly lighter in lunar gravity)
    uint8_t baseGrip = isMoonStage() ? 4 : 5;
    int16_t damp = (int16_t)((vLat * (baseGrip + (sd.tuneGrip >> 1))) >> 3);
    vLat -= damp;
    if (vLat > -10 && vLat < 10) vLat = 0;
  }

  // Recombine world velocity
  carVx = (int16_t)(((int32_t)vFwd * fx + (int32_t)vLat * rx) >> 8);
  carVy = (int16_t)(((int32_t)vFwd * fy + (int32_t)vLat * ry) >> 8);

  carX += carVx;
  carY += carVy;

  // World boundary wall bounce
  int32_t maxCoord = (int32_t)(mapSize * 64 - 6) << 8;
  int32_t minCoord = 6 << 8;
  bool hitWall = false;
  if (carX < minCoord) { carX = minCoord; carVx = -carVx >> 1; hitWall = true; }
  if (carX > maxCoord) { carX = maxCoord; carVx = -carVx >> 1; hitWall = true; }
  if (carY < minCoord) { carY = minCoord; carVy = -carVy >> 1; hitWall = true; }
  if (carY > maxCoord) { carY = maxCoord; carVy = -carVy >> 1; hitWall = true; }
  if (hitWall) {
    shakeT = 4;
    drifting = 0; driftCharge = 0;
  }

  wx = (int16_t)(carX >> 8);
  wy = (int16_t)(carY >> 8);

  // Rear wheel positions for skid marks & drift particles
  uint8_t visAng8 = (uint8_t)((carAng + driftSlip) >> 8);
  int16_t vfx = sin256(visAng8), vfy = -cos256(visAng8);
  int16_t vrx = cos256(visAng8), vry = sin256(visAng8);
  int16_t rw1x = wx - ((vfx * 5 + vrx * 3) >> 8);
  int16_t rw1y = wy - ((vfy * 5 + vry * 3) >> 8);
  int16_t rw2x = wx - ((vfx * 5 - vrx * 3) >> 8);
  int16_t rw2y = wy - ((vfy * 5 - vry * 3) >> 8);

  // Emit tire skid marks & smoke/sparks
  int16_t absLat = vLat < 0 ? -vLat : vLat;
  if (drifting || absLat > 110 || (braking && vFwd > 320)) {
    uint8_t sc = (surface == 2) ? C_OFF1 : C_INK;
    if ((frame & 1) == 0) {
      addSkid(rw1x, rw1y, sc);
      addSkid(rw2x, rw2y, sc);
    }
    if ((frame & 1) == 0) {
      uint8_t pcol = C_SILVER;
      if (drifting && driftCharge >= 62)      pcol = (frame & 2) ? C_CYAN : C_WHITE;
      else if (drifting && driftCharge >= 28) pcol = (frame & 2) ? C_CAR_B : C_WHITE;
      else if (surface == 2)                  pcol = C_OFF1;
      spawnPart(rw1x, rw1y, (int8_t)(rnd(3) - 1), (int8_t)(rnd(3) - 1), 10 + (uint8_t)rnd(6), pcol);
      if (drifting && driftCharge >= 28) {
        spawnPart(rw2x, rw2y, (int8_t)(rnd(5) - 2), (int8_t)(rnd(5) - 2), 8, pcol);
      }
    }
  }

  // Turbo exhaust flames
  if (boostTimer > 0) {
    int16_t ex = wx - ((vfx * 7) >> 8);
    int16_t ey = wy - ((vfy * 7) >> 8);
    uint8_t fcol = (boostTier == 2) ? ((frame & 1) ? C_CYAN : C_WHITE) : ((frame & 1) ? C_CAR_B : C_CAR_A);
    spawnPart(ex, ey, (int8_t)(-(vfx >> 6)), (int8_t)(-(vfy >> 6)), 7, fcol);
  }

  // Update particles
  for (uint8_t i = 0; i < MAX_PARTS; i++) {
    if (parts[i].life) {
      parts[i].x += parts[i].vx;
      parts[i].y += parts[i].vy;
      parts[i].life--;
    }
  }

  // Lap timer (16.667 ms per 60 Hz frame -> +17/+17/+16 exact 50ms per 3 frames!)
  if (lapActive) {
    uint8_t dt = ((frame % 3) == 0) ? 16 : 17;
    lapMs[curLap] += dt;
    if (lapMs[curLap] > 99990) lapMs[curLap] = 99990;

    // Record ghost sample
    if ((ghostTick % ghostStep) == 0 && ghostRecN < GHOST_MAX) {
      uint8_t a5 = (uint8_t)((uint16_t)(carAng + driftSlip + 1024) >> 11);
      ghostRec[ghostRecN++] = packGhost(wx, wy, a5, boostTimer > 0);
    }
    ghostTick++;
  }

  // Tile checkpoint & start/finish detection
  uint8_t tx = (uint8_t)(wx >> 6);
  uint8_t ty = (uint8_t)(wy >> 6);
  uint8_t tile = getTile(tx, ty);

  if (tx != lastTileX || ty != lastTileY) {
    // Passed a checkpoint tile?
    if (lastTileId == 26 || lastTileId == 27) {
      for (uint8_t i = 0; i < cpCount; i++) {
        if (cps[i].x == lastTileX && cps[i].y == lastTileY && !cps[i].passed) {
          cps[i].passed = 1;
          cpPassed++;
          uint16_t cs = (uint16_t)(lapMs[curLap] / 10);
          curSplits[i] = cs;
          if (bestSplits[i] > 0) {
            splitDelta = (int16_t)cs - (int16_t)bestSplits[i];
            splitTimer = 90;
          }
          playSfx(SFX_CP, cpPassed > 12 ? 12 : cpPassed);
          break;
        }
      }
    }

    // Crossed Start/Finish tile?
    if (lastTileId == 24 || lastTileId == 25) {
      if (lapActive && cpPassed == cpCount) {
        uint16_t lapCs = (uint16_t)(lapMs[curLap] / 10);
        bool beatSession = (ghostBestN == 0);
        if (sd.bestTimes[curStage] == 0 || lapCs < sd.bestTimes[curStage]) {
          sd.bestTimes[curStage] = lapCs;
          newBestLap = true;
          beatSession = true;
          // Unlock next stage if Bronze beaten!
          if (lapCs < STAGE_TIMES[curStage][2] && sd.maxStage < curStage + 2 && curStage + 1 < NUM_STAGES) {
            sd.maxStage = curStage + 2;
          }
          saveDue = true;
          playSfx(SFX_BEST);
        } else {
          // Also check if best of this session for ghost
          uint32_t minPrev = 999999;
          for (uint8_t l = 0; l < curLap; l++) if (lapMs[l] < minPrev) minPrev = lapMs[l];
          if (lapMs[curLap] < minPrev) beatSession = true;
          playSfx(SFX_LAP);
        }

        if (beatSession && ghostRecN > 4) {
          for (uint16_t k = 0; k < ghostRecN; k++) ghostBest[k] = ghostRec[k];
          ghostBestN = ghostRecN;
          for (uint8_t i = 0; i < cpCount; i++) bestSplits[i] = curSplits[i];
        }

        curLap++;
        cpPassed = 0;
        for (uint8_t i = 0; i < cpCount; i++) cps[i].passed = 0;
        ghostRecN = 0;
        ghostTick = 0;

        if (curLap >= TIMED_LAPS) {
          state = ST_RESULTS;
          resultsTab = 0;
          if (sd.musicOn) playMelody(MEL_TROPHY, true);
          return;
        }
      } else if (!lapActive) {
        lapActive = true;
      }
    }
    lastTileX = tx; lastTileY = ty; lastTileId = tile;
  }

  // Smooth camera with velocity look-ahead!
  int16_t tgtLeadX = (carVx >> 5);
  int16_t tgtLeadY = (carVy >> 5);
  if (tgtLeadX > 20) tgtLeadX = 20; if (tgtLeadX < -20) tgtLeadX = -20;
  if (tgtLeadY > 20) tgtLeadY = 20; if (tgtLeadY < -20) tgtLeadY = -20;
  leadX += (tgtLeadX - leadX) >> 3;
  leadY += (tgtLeadY - leadY) >> 3;

  int16_t xyMax = mapSize * 64;
  int16_t tCamX = wx - 64 + leadX;
  int16_t tCamY = wy - 64 + leadY;
  if (tCamX < 0) tCamX = 0;
  if (tCamY < 0) tCamY = 0;
  if (tCamX > xyMax - 128) tCamX = xyMax - 128;
  if (tCamY > xyMax - 128) tCamY = xyMax - 128;
  camX = tCamX;
  camY = tCamY;

  if (shakeT > 0) shakeT--;
  if (splitTimer > 0) splitTimer--;

  // Engine / tire screech / offroad audio synthesis via audio::blip
  if (sd.sfxOn && !audio::playing()) {
    int16_t spd = vFwd < 0 ? -vFwd : vFwd;
    if (drifting) {
      // High-pitched modulated tire screech
      uint16_t f = (uint16_t)(1650 + ((frame & 3) * 140) + (driftCharge * 6));
      audio::blip(f, 22, true);
    } else if (surface == 2 && spd > 60) {
      // Off-road gravel crunch
      if ((frame & 1) == 0) audio::blip(160 + rnd(80), 20, true);
    } else if (spd > 20) {
      // 4-gear simulated engine note!
      uint16_t norm = (uint16_t)((int32_t)spd * 100 / (stMaxSpeed > 0 ? stMaxSpeed : 640));
      uint16_t rpm = (norm % 28) * 18 + (norm * 4) + 180;
      if (boostTimer > 0) rpm += 240;
      if ((frame & 1) == 0) audio::blip(rpm, 24, true);
    }
  }
}

// ------------------------------------------------------------------ race renderer
static void drawWorld(bool showHud) {
  int16_t shx = 0, shy = 0;
  if (shakeT > 0) {
    shx = (int16_t)(rnd(3) - 1);
    shy = (int16_t)(rnd(3) - 1);
  }
  int16_t vx = camX + shx;
  int16_t vy = camY + shy;
  int16_t xyMax = mapSize * 64;
  if (vx < 0) vx = 0; if (vy < 0) vy = 0;
  if (vx > xyMax - 128) vx = xyMax - 128;
  if (vy > xyMax - 128) vy = xyMax - 128;

  // 1) Draw visible 64x64 road & scenery tiles using SRAM RAMFUNC blitter
  int16_t startTx = vx >> 6;
  int16_t startTy = vy >> 6;
  int16_t offX = -(vx & 63);
  int16_t offY = -(vy & 63);

  for (int16_t ty = startTy; ty <= startTy + 2 && ty < mapSize; ty++) {
    int16_t sy = offY + (ty - startTy) * 64;
    for (int16_t tx = startTx; tx <= startTx + 2 && tx < mapSize; tx++) {
      int16_t sx = offX + (tx - startTx) * 64;
      uint8_t t = mapPtr[tx + ty * mapSize];
      blitTile64(sx, sy, t);

      // Start/Finish checkered line (24 = horiz road -> vertical line; 25 = vert road -> horiz line)
      if (t == 24) {
        for (int16_t r = 10; r < 54; r += 4) {
          uint8_t c1 = ((r >> 2) & 1) ? C_WHITE : C_INK;
          uint8_t c2 = ((r >> 2) & 1) ? C_INK : C_WHITE;
          gfx_fillRect(sx + 50, sy + r, 4, 4, c1);
          gfx_fillRect(sx + 54, sy + r, 4, 4, c2);
        }
      } else if (t == 25) {
        for (int16_t c = 10; c < 54; c += 4) {
          uint8_t c1 = ((c >> 2) & 1) ? C_WHITE : C_INK;
          uint8_t c2 = ((c >> 2) & 1) ? C_INK : C_WHITE;
          gfx_fillRect(sx + c, sy + 50, 4, 4, c1);
          gfx_fillRect(sx + c, sy + 54, 4, 4, c2);
        }
      } else if (t == 26 || t == 27) {
        // Checkpoint glowing side markers (amber/cyan before pass, bright green after pass!)
        bool passed = false;
        for (uint8_t i = 0; i < cpCount; i++) {
          if (cps[i].x == tx && cps[i].y == ty) { passed = cps[i].passed != 0; break; }
        }
        uint8_t col = passed ? C_GREEN : ((frame & 8) ? C_CAR_B : C_WHITE);
        if (t == 26) {
          gfx_fillRect(sx + 28, sy + 8,  8, 4, col);
          gfx_fillRect(sx + 28, sy + 52, 8, 4, col);
          gfx_vline(sx + 32, sy + 12, 40, passed ? C_GREEN : C_LINE);
        } else {
          gfx_fillRect(sx + 8,  sy + 28, 4, 8, col);
          gfx_fillRect(sx + 52, sy + 28, 4, 8, col);
          gfx_hline(sx + 12, sy + 32, 40, passed ? C_GREEN : C_LINE);
        }
      }
    }
  }

  // 2) Draw persistent tire skid marks
  for (uint8_t i = 0; i < skidCount; i++) {
    int16_t sx = skids[i].x - vx;
    int16_t sy = skids[i].y - vy;
    if ((uint16_t)sx < 127 && (uint16_t)sy < 127) {
      gfx_pixel(sx, sy, skids[i].col);
      gfx_pixel(sx + 1, sy, skids[i].col);
    }
  }

  // 3) Draw particles (smoke, sparks, dirt, nitro flames)
  for (uint8_t i = 0; i < MAX_PARTS; i++) {
    if (!parts[i].life) continue;
    int16_t px = parts[i].x - vx;
    int16_t py = parts[i].y - vy;
    if ((uint16_t)px < 126 && (uint16_t)py < 126) {
      gfx_fillRect(px, py, parts[i].life > 8 ? 2 : 1, parts[i].life > 8 ? 2 : 1, parts[i].col);
    }
  }

  // 4) Draw Time-Trial Ghost Car (interpolated!)
  if (sd.ghostOn && ghostBestN >= 2 && lapActive) {
    uint16_t idx = ghostTick / ghostStep;
    if (idx + 1 < ghostBestN) {
      uint8_t frac = (uint8_t)(ghostTick % ghostStep);
      uint32_t g0 = ghostBest[idx];
      uint32_t g1 = ghostBest[idx + 1];
      int16_t gx = ghostX(g0) + (int16_t)(((int32_t)(ghostX(g1) - ghostX(g0)) * frac) / ghostStep);
      int16_t gy = ghostY(g0) + (int16_t)(((int32_t)(ghostY(g1) - ghostY(g0)) * frac) / ghostStep);
      drawCarSprite(gx - vx, gy - vy, ghostA(g0), true, false);
    }
  }

  // 5) Draw Player Car (32 angles!)
  uint8_t carAng32 = (uint8_t)((uint16_t)(carAng + driftSlip + 1024) >> 11);
  int16_t carSx = (int16_t)(carX >> 8) - vx;
  int16_t carSy = (int16_t)(carY >> 8) - vy;
  drawCarSprite(carSx, carSy, carAng32, false, braking && !drifting);

  if (!showHud) return;

  // 6) Crisp Translucent-feel Top HUD Bar
  gfx_fillRect(0, 0, 128, 17, C_INK);
  gfx_hline(0, 17, 128, C_SILVER);

  char buf[16];
  // Lap & live time
  buf[0] = 'L'; buf[1] = '1' + curLap; buf[2] = ' ';
  fmtLapTime(buf + 3, (uint16_t)(lapMs[curLap] / 10));
  gfx_text(2, 1, buf, C_WHITE);

  // Best time
  buf[0] = newBestLap ? '*' : 'B'; buf[1] = ' ';
  fmtLapTime(buf + 2, sd.bestTimes[curStage]);
  gfx_text(2, 9, buf, newBestLap ? C_CAR_B : C_SILVER);

  // Checkpoints counter (cleanly on row 2, zero overlap with speedometer!)
  buf[0] = 'C'; buf[1] = 'P';
  char n1[4], n2[4];
  fmtNum(n1, cpPassed); fmtNum(n2, cpCount);
  uint8_t p = 2;
  for (uint8_t i = 0; n1[i]; i++) buf[p++] = n1[i];
  buf[p++] = '/';
  for (uint8_t i = 0; n2[i]; i++) buf[p++] = n2[i];
  buf[p] = 0;
  gfx_text(48, 9, buf, (cpPassed == cpCount) ? C_GREEN : C_CYAN);

  // Surface / Drift status badge on row 1 middle
  if (boostTimer > 0) {
    gfx_text(52, 1, "TURBO", (boostTier == 2) ? C_CYAN : C_CAR_B);
  } else if (drifting) {
    gfx_text(52, 1, "DRIFT", (driftCharge >= 62) ? C_CYAN : ((driftCharge >= 28) ? C_CAR_B : C_WHITE));
  } else if (surface == 2) {
    gfx_text(52, 1, OFFROAD_LABELS[curBiome()], C_CAR_A);
  }

  // Speedometer + Drift Boost Charge Bar (top-right)
  int16_t spd = (int16_t)(((int32_t)carVx * carVx + (int32_t)carVy * carVy) >> 8);
  // Approximate speed bar width 0..38
  int16_t maxSq = (int16_t)(((int32_t)stMaxSpeed * stMaxSpeed) >> 8);
  int16_t spdW = maxSq > 0 ? (int16_t)((int32_t)spd * 34 / maxSq) : 0;
  if (spdW > 38) spdW = 38;
  gfx_rect(86, 2, 40, 6, C_SILVER);
  uint8_t sCol = (boostTimer > 0) ? C_CYAN : ((surface == 2) ? C_CAR_A : ((spdW > 28) ? C_CAR_B : C_GREEN));
  if (spdW > 0) gfx_fillRect(87, 3, spdW, 4, sCol);

  // Drift charge / Boost gauge below speedo
  gfx_rect(86, 10, 40, 5, C_ROAD1);
  if (boostTimer > 0) {
    uint8_t bw = boostTimer > 38 ? 38 : boostTimer;
    gfx_fillRect(87, 11, bw, 3, (boostTier == 2) ? C_CYAN : C_CAR_B);
  } else if (drifting && driftCharge > 0) {
    uint8_t dw = (uint8_t)((uint16_t)driftCharge * 38 / 90);
    uint8_t dc = (driftCharge >= 62) ? C_CYAN : ((driftCharge >= 28) ? C_CAR_B : C_SILVER);
    gfx_fillRect(87, 11, dw, 3, dc);
  }

  // Live Checkpoint Split Delta popup!
  if (splitTimer > 0) {
    fmtSignedDelta(buf, splitDelta);
    uint8_t dc = (splitDelta <= 0) ? C_GREEN : C_CAR_A;
    gfx_fillRect(46, 20, 36, 10, C_INK);
    gfx_rect(46, 20, 36, 10, dc);
    gfx_text(49, 21, buf, dc);
  }

  // 7) Live Color Minimap (bottom-right 22x22)
  if (sd.mapOn) {
    uint8_t view = mapSize > 10 ? 10 : mapSize;
    int16_t mx0 = ((int16_t)(carX >> 8) >> 6) - (view >> 1);
    int16_t my0 = ((int16_t)(carY >> 8) >> 6) - (view >> 1);
    if (mx0 < 0) mx0 = 0;
    if (my0 < 0) my0 = 0;
    if (mx0 > mapSize - view) mx0 = mapSize - view;
    if (my0 > mapSize - view) my0 = mapSize - view;

    int16_t ox = 126 - view * 2;
    int16_t oy = 126 - view * 2;
    gfx_fillRect(ox - 1, oy - 1, view * 2 + 2, view * 2 + 2, C_INK);

    for (uint8_t j = 0; j < view; j++) {
      for (uint8_t i = 0; i < view; i++) {
        uint8_t t = mapPtr[(mx0 + i) + (my0 + j) * mapSize];
        uint8_t c = C_OFF1;
        if (t == 24 || t == 25) c = C_WHITE;
        else if (t == 26 || t == 27) c = C_CAR_B;
        else if (t < 20) c = C_SILVER;
        gfx_fillRect(ox + i * 2, oy + j * 2, 2, 2, c);
      }
    }
    // Blinking player dot
    int16_t pmx = ox + (((int16_t)(carX >> 8) >> 6) - mx0) * 2;
    int16_t pmy = oy + (((int16_t)(carY >> 8) >> 6) - my0) * 2;
    gfx_fillRect(pmx, pmy, 2, 2, (frame & 8) ? C_CAR_A : C_WHITE);
  }
}

// ------------------------------------------------------------------ screens
static void doTitle() {
  if (sd.musicOn) playMelody(MEL_INTRO, true);

  if (JP(UP_BUTTON))   { cursor = (cursor + 3) & 3; playSfx(SFX_CLICK); }
  if (JP(DOWN_BUTTON)) { cursor = (cursor + 1) & 3; playSfx(SFX_CLICK); }
  if (JP(A_BUTTON) || JP(START_BUTTON)) {
    playSfx(SFX_SEL);
    if (cursor == 0) {
      loadStage(sd.maxStage - 1);
      state = ST_STAGE_SEL;
    } else if (cursor == 1) {
      loadStage(0);
      state = ST_STAGE_SEL;
    } else if (cursor == 2) {
      trophyPage = 0;
      state = ST_TROPHIES;
    } else {
      cursor = 0;
      state = ST_OPTIONS;
    }
    return;
  }

  // Animated scrolling race track backdrop!
  setBiome(((frame >> 8) % NUM_BIOMES) * 5);
  int16_t scroll = (int16_t)((frame * 2) & 63);
  for (int16_t y = -64; y < 128; y += 64) {
    blitTile64(0,  y + scroll, 23);
    blitTile64(64, y + scroll, 1);
  }
  // Demo car cruising on the right lane!
  int16_t demoY = 96 + (sin256((uint8_t)(frame * 2)) >> 5);
  drawCarSprite(96, demoY, 0, false, false);

  // Checkered racing top & bottom banners
  for (int16_t x = 0; x < 128; x += 8) {
    uint8_t c1 = ((x >> 3) & 1) ? C_WHITE : C_INK;
    uint8_t c2 = ((x >> 3) & 1) ? C_INK : C_WHITE;
    gfx_fillRect(x, 0, 8, 4, c1);
    gfx_fillRect(x, 4, 8, 4, c2);
    gfx_fillRect(x, 120, 8, 4, c2);
    gfx_fillRect(x, 124, 8, 4, c1);
  }

  // Bold Logo + CH Edition badge
  drawLogo(8, 14);
  gfx_fillRect(36, 33, 56, 11, C_INK);
  gfx_rect(36, 33, 56, 11, C_CYAN);
  gfx_text(40, 35, "CH DRIFT", C_CYAN);

  // Menu panel
  gfx_fillRect(10, 52, 74, 58, C_INK);
  gfx_rect(10, 52, 74, 58, C_SILVER);
  static const char * const ITEMS[4] = { "CONTINUE", "STAGE 1", "TROPHIES", "OPTIONS" };
  for (uint8_t i = 0; i < 4; i++) {
    int16_t y = 58 + i * 13;
    if (i == cursor) {
      gfx_fillRect(13, y - 1, 68, 10, C_CAR_A);
      gfx_text(16, y, ">", C_CAR_B);
      gfx_text(24, y, ITEMS[i], C_WHITE);
    } else {
      gfx_text(24, y, ITEMS[i], C_SILVER);
    }
  }
}

static void drawFullMinimap(int16_t ox, int16_t oy, uint8_t pxPerTile) {
  uint8_t sz = mapSize * pxPerTile;
  gfx_fillRect(ox - 2, oy - 2, sz + 4, sz + 4, C_INK);
  gfx_rect(ox - 2, oy - 2, sz + 4, sz + 4, C_SILVER);
  for (uint8_t y = 0; y < mapSize; y++) {
    for (uint8_t x = 0; x < mapSize; x++) {
      uint8_t t = mapPtr[x + y * mapSize];
      if (pxPerTile >= 4) {
        blitTileScaled(ox + x * pxPerTile, oy + y * pxPerTile, pxPerTile, t, ox + sz);
      } else {
        uint8_t c = (t == 24 || t == 25) ? C_WHITE :
                    ((t == 26 || t == 27) ? C_CAR_B :
                    ((t < 20) ? C_ROAD1 : C_OFF0));
        gfx_fillRect(ox + x * pxPerTile, oy + y * pxPerTile, pxPerTile, pxPerTile, c);
      }
      if (t == 24 || t == 25) {
        gfx_fillRect(ox + x * pxPerTile, oy + y * pxPerTile, pxPerTile, pxPerTile, (frame & 16) ? C_WHITE : C_CAR_A);
      }
    }
  }
}

static void doStageSelect() {
  if (sd.musicOn) playMelody(MEL_LEVEL_SELECT, true);

  if (JP(UP_BUTTON) || chgame.repeat(UP_BUTTON)) {
    if (curStage + 1 < sd.maxStage && curStage + 1 < NUM_STAGES) {
      loadStage(curStage + 1);
      playSfx(SFX_CLICK);
    }
  }
  if (JP(DOWN_BUTTON) || chgame.repeat(DOWN_BUTTON)) {
    if (curStage > 0) {
      loadStage(curStage - 1);
      playSfx(SFX_CLICK);
    }
  }
  if (JP(LEFT_BUTTON)) {
    cursor = 0;
    state = ST_TUNE;
    playSfx(SFX_SEL);
    return;
  }
  if (JP(B_BUTTON)) {
    state = ST_TITLE;
    cursor = 0;
    playSfx(SFX_BACK);
    return;
  }
  if (JP(A_BUTTON)) {
    loadStage(curStage);
    zoomTick = 0;
    stopMelody();
    playSfx(SFX_SEL);
    state = ST_ZOOM;
    return;
  }

  gfx_clear(C_INK);

  // Header bar
  gfx_fillRect(0, 0, 128, 19, C_ROAD0);
  gfx_hline(0, 19, 128, C_CAR_B);
  char buf[20];
  buf[0] = 'S'; buf[1] = 'T'; buf[2] = 'A'; buf[3] = 'G'; buf[4] = 'E'; buf[5] = ' ';
  fmtNum(buf + 6, curStage + 1);
  gfx_text(4, 2, buf, C_WHITE);
  gfx_text(74, 2, BIOME_NAMES[biomeForStage(curStage)], C_CYAN);
  gfx_text(4, 11, STAGE_NAMES[curStage], C_CAR_B);

  // Full color track preview (left)
  uint8_t pt = (mapSize == 10) ? 6 : ((mapSize == 16) ? 4 : 2);
  int16_t mapPx = mapSize * pt;
  drawFullMinimap(4 + (60 - mapPx) / 2, 24 + (60 - mapPx) / 2, pt);

  // Times panel (right)
  uint8_t medal = getMedal(curStage, sd.bestTimes[curStage]);
  gfx_text(70, 24, "BEST:", C_SILVER);
  fmtLapTime(buf, sd.bestTimes[curStage]);
  gfx_text(70, 33, buf, medal == 3 ? C_CAR_B : (medal == 2 ? C_WHITE : (medal == 1 ? C_PROP : C_SILVER)));

  gfx_hline(68, 44, 58, C_ROAD1);

  static const char MCHAR[3] = { 'G', 'S', 'B' };
  static const uint8_t MCOL[3] = { C_CAR_B, C_SILVER, C_PROP };
  for (uint8_t i = 0; i < 3; i++) {
    buf[0] = MCHAR[i]; buf[1] = ' ';
    fmtLapTime(buf + 2, STAGE_TIMES[curStage][i]);
    gfx_text(70, 48 + i * 11, buf, MCOL[i]);
  }

  // Footer controls
  gfx_fillRect(0, 96, 128, 32, C_ROAD0);
  gfx_hline(0, 96, 128, C_SILVER);
  gfx_text(4, 100, "UP/DN:STAGE  L:TUNE", C_WHITE);
  gfx_text(4, 111, "A:RACE   B:TITLE", C_CAR_B);
  // Stage progress bar (50 stages grouped in 10 biomes of 5: Earth=Green, New=Gold, Moon=Cyan)
  for (uint8_t i = 0; i < NUM_STAGES; i++) {
    uint8_t uc = (i >= 40) ? C_CYAN : ((i >= 20) ? C_CAR_B : C_GREEN);
    uint8_t c = (i == curStage) ? C_WHITE : ((i < sd.maxStage) ? uc : C_INK);
    gfx_fillRect(4 + i * 2 + (i / 5), 122, 2, 3, c);
  }
}

static void doTune() {
  uint8_t *stats[4] = { &sd.tuneSpeed, &sd.tuneAccel, &sd.tuneGrip, &sd.tuneDrift };
  int8_t freePts = (int8_t)(16 - (sd.tuneSpeed + sd.tuneAccel + sd.tuneGrip + sd.tuneDrift));

  if (JP(UP_BUTTON))   { cursor = (cursor + 3) & 3; playSfx(SFX_CLICK); }
  if (JP(DOWN_BUTTON)) { cursor = (cursor + 1) & 3; playSfx(SFX_CLICK); }
  if (JP(LEFT_BUTTON) && *stats[cursor] > 1) {
    (*stats[cursor])--;
    playSfx(SFX_CLICK);
  }
  if (JP(RIGHT_BUTTON) && *stats[cursor] < 7 && freePts > 0) {
    (*stats[cursor])++;
    playSfx(SFX_CLICK);
  }
  if (JP(B_BUTTON)) {
    sd.tuneSpeed = 4; sd.tuneAccel = 4; sd.tuneGrip = 4; sd.tuneDrift = 4;
    playSfx(SFX_BACK);
  }
  if (JP(A_BUTTON)) {
    applyTuning();
    saveDue = true;
    playSfx(SFX_SEL);
    state = ST_STAGE_SEL;
    return;
  }

  gfx_clear(C_INK);
  gfx_fillRect(0, 0, 128, 16, C_ROAD0);
  gfx_hline(0, 16, 128, C_CYAN);
  txcShadow(4, "GARAGE TUNING", C_CAR_B);

  // Spinning car preview!
  drawCarSprite(108, 30, (uint8_t)((frame >> 2) & 31), false, false);

  static const char * const NAMES[4] = { "SPEED", "ACCEL", "GRIP ", "DRIFT" };
  static const uint8_t COLS[4] = { C_CAR_A, C_CAR_B, C_GREEN, C_CYAN };
  for (uint8_t i = 0; i < 4; i++) {
    int16_t y = 46 + i * 14;
    if (i == cursor) gfx_fillRect(2, y - 2, 124, 12, C_ROAD0);
    gfx_text(6, y, NAMES[i], i == cursor ? C_WHITE : C_SILVER);
    for (uint8_t b = 0; b < 7; b++) {
      uint8_t filled = b < *stats[i];
      gfx_fillRect(46 + b * 11, y, 9, 8, filled ? COLS[i] : C_INK);
      gfx_rect(46 + b * 11, y, 9, 8, i == cursor ? C_WHITE : C_ROAD1);
    }
  }

  char buf[16];
  buf[0] = 'P'; buf[1] = 'T'; buf[2] = 'S'; buf[3] = ':'; buf[4] = ' ';
  fmtNum(buf + 5, (uint16_t)freePts);
  gfx_text(6, 26, buf, freePts > 0 ? C_CAR_B : C_SILVER);

  gfx_hline(0, 105, 128, C_SILVER);
  gfx_text(6, 109, "L/R:ADJ  B:RESET", C_SILVER);
  gfx_text(6, 118, "A:SAVE & BACK", C_GREEN);
}

static void doZoom() {
  // Smooth continuous 60 FPS hardware-style zoom from full track -> 64x64 grid!
  static constexpr uint16_t ZOOM_FRAMES = 75;
  zoomTick++;
  if (JP(A_BUTTON) || zoomTick >= ZOOM_FRAMES) {
    state = ST_COUNTDOWN;
    countTick = 0;
    return;
  }

  // Ease-in quadratic zoom
  uint32_t t = (uint32_t)zoomTick * 256 / ZOOM_FRAMES;
  uint32_t ease = (t * t) >> 8;
  uint8_t minSz = (uint8_t)(128 / mapSize);
  if (minSz < 4) minSz = 4;
  uint8_t tileSz = (uint8_t)(minSz + (((64 - minSz) * ease) >> 8));

  int32_t targetX = ((carX >> 8) * tileSz) / 64 - 64;
  int32_t targetY = ((carY >> 8) * tileSz) / 64 - 64;
  int32_t maxW = (int32_t)mapSize * tileSz;
  if (targetX < 0) targetX = 0;
  if (targetY < 0) targetY = 0;
  if (targetX > maxW - 128) targetX = maxW - 128;
  if (targetY > maxW - 128) targetY = maxW - 128;
  if (maxW < 128) { targetX = -(128 - maxW) / 2; targetY = -(128 - maxW) / 2; }

  gfx_clear(C_OFF0);
  for (uint8_t y = 0; y < mapSize; y++) {
    int16_t sy = (int16_t)(y * tileSz - targetY);
    if (sy + tileSz <= 0 || sy >= 128) continue;
    for (uint8_t x = 0; x < mapSize; x++) {
      int16_t sx = (int16_t)(x * tileSz - targetX);
      if (sx + tileSz <= 0 || sx >= 128) continue;
      blitTileScaled(sx, sy, tileSz, mapPtr[x + y * mapSize]);
    }
  }
  txcShadow(114, STAGE_NAMES[curStage], C_WHITE);
}

static void doCountdown() {
  drawWorld(true);
  if (countTick == 0 || countTick == 45 || countTick == 90) playSfx(SFX_COUNT);
  if (countTick == 135) {
    playSfx(SFX_GO);
    lapActive = true;
    state = ST_RACE;
    return;
  }

  // F1 Starting Gantry Lights!
  gfx_fillRect(34, 42, 60, 26, C_INK);
  gfx_rect(34, 42, 60, 26, C_SILVER);
  uint8_t lit = (uint8_t)(countTick / 45) + 1; // 1, 2, 3
  for (uint8_t i = 0; i < 3; i++) {
    uint8_t c = (i < lit) ? C_CAR_A : C_ROAD0;
    gfx_fillRect(42 + i * 18, 48, 10, 10, c);
    gfx_rect(42 + i * 18, 48, 10, 10, C_WHITE);
  }
  char num[2] = { (char)('3' - (lit - 1)), 0 };
  txcShadow(72, num, C_CAR_B);
  countTick++;
}

static void doPause() {
  drawWorld(true);
  gfx_fillRect(20, 36, 88, 56, C_INK);
  gfx_rect(20, 36, 88, 56, C_CAR_B);
  txcShadow(42, "PAUSED", C_CAR_B);
  txcShadow(56, "A/B: RESUME", C_WHITE);
  txcShadow(67, "UP: RESTART", C_CYAN);
  txcShadow(78, "DN: STAGES", C_SILVER);

  if (JP(A_BUTTON) || JP(B_BUTTON) || JP(START_BUTTON)) {
    state = ST_RACE;
    playSfx(SFX_SEL);
  } else if (JP(UP_BUTTON)) {
    loadStage(curStage);
    state = ST_COUNTDOWN;
    countTick = 0;
    playSfx(SFX_SEL);
  } else if (JP(DOWN_BUTTON)) {
    state = ST_STAGE_SEL;
    playSfx(SFX_BACK);
  }
}

static void doResults() {
  if (JP(LEFT_BUTTON) || JP(RIGHT_BUTTON)) {
    resultsTab ^= 1;
    playSfx(SFX_CLICK);
  }
  if (JP(A_BUTTON)) {
    playSfx(SFX_SEL);
    if (curStage + 1 < sd.maxStage && curStage + 1 < NUM_STAGES) {
      loadStage(curStage + 1);
    }
    state = ST_STAGE_SEL;
    return;
  }
  if (JP(B_BUTTON)) {
    playSfx(SFX_SEL);
    loadStage(curStage);
    countTick = 0;
    stopMelody();
    state = ST_COUNTDOWN;
    return;
  }

  gfx_clear(C_INK);
  gfx_fillRect(0, 0, 128, 18, C_ROAD0);
  gfx_hline(0, 18, 128, C_CAR_B);
  txcShadow(5, STAGE_NAMES[curStage], C_WHITE);

  uint16_t bestSession = 9999;
  for (uint8_t i = 0; i < TIMED_LAPS; i++) {
    uint16_t cs = (uint16_t)(lapMs[i] / 10);
    if (cs > 0 && cs < bestSession) bestSession = cs;
  }
  uint8_t medal = getMedal(curStage, sd.bestTimes[curStage]);

  // Left: Medal Trophy Badge
  gfx_fillRect(8, 24, 42, 54, C_ROAD0);
  gfx_rect(8, 24, 42, 54, medal == 3 ? C_CAR_B : (medal == 2 ? C_SILVER : (medal == 1 ? C_PROP : C_ROAD1)));
  uint8_t tcol = medal == 3 ? C_CAR_B : (medal == 2 ? C_WHITE : (medal == 1 ? C_PROP : C_ROAD1));
  // Pixel trophy cup
  gfx_fillRect(19, 32, 20, 16, tcol);
  gfx_fillRect(23, 48, 12, 6, tcol);
  gfx_fillRect(27, 54, 4, 8, tcol);
  gfx_fillRect(21, 62, 16, 4, tcol);
  static const char * const MNAMES[4] = { "NONE", "BRONZE", "SILVER", "GOLD!" };
  gfx_text(11, 69, MNAMES[medal], tcol);

  // Right: Goals or All 5 Laps
  char buf[16];
  if (resultsTab == 0) {
    gfx_text(58, 24, "BEST LAP", C_CYAN);
    fmtLapTime(buf, sd.bestTimes[curStage]);
    gfx_text(58, 34, buf, newBestLap ? C_CAR_B : C_WHITE);
    gfx_hline(56, 45, 68, C_ROAD1);
    static const char MC[3] = { 'G', 'S', 'B' };
    static const uint8_t MK[3] = { C_CAR_B, C_SILVER, C_PROP };
    for (uint8_t i = 0; i < 3; i++) {
      buf[0] = MC[i]; buf[1] = ' ';
      fmtLapTime(buf + 2, STAGE_TIMES[curStage][i]);
      gfx_text(58, 49 + i * 10, buf, MK[i]);
    }
  } else {
    gfx_text(58, 24, "5 LAPS", C_CYAN);
    for (uint8_t i = 0; i < TIMED_LAPS; i++) {
      buf[0] = '1' + i; buf[1] = ' ';
      fmtLapTime(buf + 2, (uint16_t)(lapMs[i] / 10));
      gfx_text(58, 34 + i * 9, buf, (lapMs[i] / 10 == bestSession) ? C_CAR_B : C_WHITE);
    }
  }

  gfx_hline(0, 86, 128, C_SILVER);
  gfx_text(6, 91, "L/R: LAPS / GOALS", C_CYAN);
  gfx_text(6, 103, "A: NEXT / STAGES", C_GREEN);
  gfx_text(6, 114, "B: RETRY STAGE", C_CAR_B);
}

static void doTrophies() {
  if (sd.musicOn) playMelody(MEL_WIN, true);
  if (JP(LEFT_BUTTON)) {
    trophyPage = (trophyPage + 4) % 5;
    playSfx(SFX_CLICK);
  }
  if (JP(RIGHT_BUTTON)) {
    trophyPage = (trophyPage + 1) % 5;
    playSfx(SFX_CLICK);
  }
  if (JP(A_BUTTON) || JP(B_BUTTON)) {
    state = ST_TITLE;
    playSfx(SFX_BACK);
    return;
  }

  gfx_clear(C_INK);
  gfx_fillRect(0, 0, 128, 16, C_ROAD0);
  gfx_hline(0, 16, 128, C_CAR_B);
  static const char * const TP_TITLES[5] = {
    "TROPHIES 1-10", "TROPHIES 11-20", "TROPHIES 21-30", "TROPHIES 31-40", "MOON 41-50"
  };
  txcShadow(4, TP_TITLES[trophyPage], trophyPage == 4 ? C_CYAN : C_CAR_B);

  uint16_t score = 0;
  for (uint8_t s = 0; s < NUM_STAGES; s++) {
    uint8_t m = getMedal(s, sd.bestTimes[s]);
    if (m == 3) score += 5;
    else if (m == 2) score += 3;
    else if (m == 1) score += 1;
  }

  // Table header
  gfx_text(4, 34, "G", C_CAR_B);
  gfx_text(4, 54, "S", C_SILVER);
  gfx_text(4, 74, "B", C_PROP);
  for (uint8_t r = 0; r < 4; r++) gfx_hline(0, 28 + r * 20, 128, C_ROAD1);

  for (uint8_t i = 0; i < 10; i++) {
    uint8_t s = i + trophyPage * 10;
    int16_t x = 16 + i * 11;
    gfx_vline(x - 2, 18, 70, C_ROAD1);
    char nb[4]; fmtNum(nb, s + 1);
    gfx_text(x + (s + 1 < 10 ? 2 : -1), 19, nb, C_WHITE);
    uint8_t m = getMedal(s, sd.bestTimes[s]);
    if (m > 0) {
      int16_t my = (m == 3) ? 33 : ((m == 2) ? 53 : 73);
      uint8_t mc = (m == 3) ? C_CAR_B : ((m == 2) ? C_WHITE : C_PROP);
      gfx_fillRect(x + 1, my, 6, 8, mc);
    }
  }

  char buf[22];
  buf[0] = 'S'; buf[1] = 'C'; buf[2] = 'O'; buf[3] = 'R'; buf[4] = 'E'; buf[5] = ':'; buf[6] = ' ';
  fmtNum(buf + 7, score);
  uint8_t p = 7; while (buf[p]) p++;
  buf[p++] = '/';
  fmtNum(buf + p, (uint16_t)NUM_STAGES * 5);
  txcShadow(96, buf, C_CYAN);
  txcShadow(112, "L/R:PAGE  B:BACK", C_SILVER);
}

static void doOptions() {
  if (JP(UP_BUTTON))   { cursor = (cursor + 4) % 5; playSfx(SFX_CLICK); }
  if (JP(DOWN_BUTTON)) { cursor = (cursor + 1) % 5; playSfx(SFX_CLICK); }
  if (JP(A_BUTTON) || JP(LEFT_BUTTON) || JP(RIGHT_BUTTON)) {
    if (cursor == 0) { sd.musicOn ^= 1; if (!sd.musicOn) stopMelody(); }
    else if (cursor == 1) { sd.sfxOn ^= 1; audio::setOn(sd.sfxOn || sd.musicOn); }
    else if (cursor == 2) { sd.mapOn ^= 1; }
    else if (cursor == 3) { sd.ghostOn ^= 1; }
    else if (cursor == 4) { sd.maxStage = NUM_STAGES; } // Unlock all 20 stages!
    saveDue = true;
    playSfx(SFX_SEL);
  }
  if (JP(B_BUTTON)) {
    state = ST_TITLE; cursor = 3;
    playSfx(SFX_BACK);
    return;
  }

  gfx_clear(C_INK);
  gfx_fillRect(0, 0, 128, 16, C_ROAD0);
  gfx_hline(0, 16, 128, C_CYAN);
  txcShadow(4, "OPTIONS", C_CYAN);

  static const char * const LABELS[5] = { "MUSIC", "SFX", "MINIMAP", "GHOST", "UNLOCK ALL" };
  uint8_t vals[5] = { sd.musicOn, sd.sfxOn, sd.mapOn, sd.ghostOn, (uint8_t)(sd.maxStage >= NUM_STAGES) };

  for (uint8_t i = 0; i < 5; i++) {
    int16_t y = 26 + i * 16;
    if (i == cursor) gfx_fillRect(4, y - 2, 120, 12, C_ROAD0);
    gfx_text(10, y, LABELS[i], i == cursor ? C_WHITE : C_SILVER);
    gfx_text(94, y, vals[i] ? "ON" : "OFF", vals[i] ? C_GREEN : C_CAR_A);
  }
  txcShadow(112, "A:TOGGLE  B:BACK", C_SILVER);
}

// ------------------------------------------------------------------ melody stepper
static void updateMelody() {
  if (!sd.musicOn || !melPtr) return;
  if (melTicks > 0) { melTicks--; return; }
  uint8_t hz20 = melPtr[melIdx];
  uint8_t ms10 = melPtr[melIdx + 1];
  if (hz20 == 255) {
    if (melLoop) { melIdx = 0; hz20 = melPtr[0]; ms10 = melPtr[1]; }
    else { melPtr = nullptr; return; }
  }
  if (hz20 > 0 && !audio::playing()) {
    audio::blip((uint16_t)hz20 * 20, (uint16_t)ms10 * 9, true);
  }
  melTicks = (uint8_t)((uint16_t)ms10 * 6 / 10); // 10ms -> 60Hz ticks
  if (melTicks == 0) melTicks = 1;
  melIdx += 2;
}

// ------------------------------------------------------------------ reel AI autopilot
#ifdef ARDURACER_REEL
static uint16_t reelFrame = 0;

static uint8_t rayClearance(int16_t wx, int16_t wy, uint8_t ang8) {
  int16_t dx = sin256(ang8);
  int16_t dy = -cos256(ang8);
  uint8_t dist = 0;
  for (uint8_t step = 8; step <= 88; step += 8) {
    int16_t px = wx + (int16_t)((dx * (int16_t)step) >> 8);
    int16_t py = wy + (int16_t)((dy * (int16_t)step) >> 8);
    uint8_t s = sampleSurface(px, py);
    if (s == 2) break; // off-road
    dist = step;
  }
  return dist;
}

static uint8_t aiDriveButtons() {
  uint8_t out = A_BUTTON; // always on gas
  int16_t wx = (int16_t)(carX >> 8);
  int16_t wy = (int16_t)(carY >> 8);
  uint8_t a0 = (uint8_t)(carAng >> 8);

  // 7 feeler rays: -48, -28, -14, 0, +14, +28, +48 (in 256-circle units: 1 unit = 1.4 deg)
  static const int8_t OFF[7] = { -42, -24, -12, 0, 12, 24, 42 };
  uint8_t clr[7];
  for (uint8_t i = 0; i < 7; i++) {
    clr[i] = rayClearance(wx, wy, (uint8_t)(a0 + OFF[i]));
  }

  int16_t leftScore  = (int16_t)clr[0] + (int16_t)clr[1] * 2 + (int16_t)clr[2] * 2;
  int16_t rightScore = (int16_t)clr[6] + (int16_t)clr[5] * 2 + (int16_t)clr[4] * 2;
  uint8_t fwd = clr[3];

  int16_t diff = rightScore - leftScore;
  if (diff < -24)      out |= LEFT_BUTTON;
  else if (diff > 24)  out |= RIGHT_BUTTON;
  else if (fwd < 40) {
    // Tight corner ahead: commit to whichever side is more open
    out |= (rightScore >= leftScore) ? RIGHT_BUTTON : LEFT_BUTTON;
  }

  // Trigger real Power Drift on tight corners at speed, release to fire Mini-Turbo!
  int16_t spdSq = (int16_t)(((int32_t)carVx * carVx + (int32_t)carVy * carVy) >> 8);
  if (drifting) {
    // Hold drift until charged or straight opens up
    if (driftCharge < 64 && fwd < 64 && surface != 2) {
      out |= B_BUTTON;
    }
  } else if (fwd < 44 && spdSq > 360 && (out & (LEFT_BUTTON | RIGHT_BUTTON)) && surface != 2) {
    out |= B_BUTTON;
  }

  return out;
}

static uint8_t reelDirector() {
  reelFrame++;
  // 0..90: Title screen
  if (reelFrame == 90) { loadStage(0); state = ST_STAGE_SEL; return 0; }
  // 90..180: Stage Select (Emerald Oval)
  if (reelFrame == 180) { loadStage(0); zoomTick = 0; stopMelody(); state = ST_ZOOM; return 0; }
  // Skip countdown quickly into Stage 1 race
  if (state == ST_COUNTDOWN && countTick > 40) { lapActive = true; state = ST_RACE; }
  // Cut to Stage 6 (Sunset Canyon) at frame 620
  if (reelFrame == 620) { loadStage(5); lapActive = true; state = ST_RACE; return 0; }
  // Cut to Stage 11 (Midnight Neon) at frame 940
  if (reelFrame == 940) { loadStage(10); lapActive = true; state = ST_RACE; return 0; }
  // Cut to Stage 16 (Alpine Frost) at frame 1260
  if (reelFrame == 1260) { loadStage(15); lapActive = true; state = ST_RACE; return 0; }

  if (state == ST_RACE) return aiDriveButtons();
  return 0;
}
#endif

// ------------------------------------------------------------------ main
static uint32_t nextT = 0;

void setup() {
  chgame.boot();
  gfx_begin(GFX_DIV2, GFX_12BPP);
  audio::begin(SOUNDS, SFX_COUNT_N);
  initDefaultSave();
  SaveData tmp;
  if (save::load(SAVE_MAGIC, 3, tmp)) {
    sd = tmp;
    if (sd.maxStage < 1 || sd.maxStage > NUM_STAGES) sd.maxStage = 1;
  }
  audio::setOn(sd.sfxOn || sd.musicOn);
  setBiome(0);
  rng ^= (uint16_t)micros();
  state = ST_TITLE;
}

void loop() {
  uint32_t now = micros();
  int32_t late = (int32_t)(now - nextT);
  if (late < 0) return;
  nextT += 16667;
  if (late > 100000) nextT = now + 16667;
  bool draw = late < 16667;

  chgame.pollButtons();
  bp = chgame.buttons();
#ifdef ARDURACER_REEL
  bp = reelDirector();
#endif
  jp = bp & ~prevB;
  prevB = bp;
  rng ^= bp;
  frame++;
  audio::update();
  updateMelody();

  if (state == ST_RACE) {
    if (JP(START_BUTTON)) { state = ST_PAUSE; playSfx(SFX_CLICK); return; }
    if (JP(SELECT_BUTTON)) { sd.mapOn ^= 1; playSfx(SFX_CLICK); }
    updateRace();
    if (state != ST_RACE) return;
    if (!draw) return;
  }

  gfx_wait();
  if (saveDue) {
    save::store(SAVE_MAGIC, 3, sd);
    saveDue = false;
  }

  switch (state) {
    case ST_TITLE:     doTitle(); break;
    case ST_STAGE_SEL: doStageSelect(); break;
    case ST_TUNE:      doTune(); break;
    case ST_ZOOM:      doZoom(); break;
    case ST_COUNTDOWN: doCountdown(); break;
    case ST_RACE:      drawWorld(true); break;
    case ST_PAUSE:     doPause(); break;
    case ST_RESULTS:   doResults(); break;
    case ST_TROPHIES:  doTrophies(); break;
    case ST_OPTIONS:   doOptions(); break;
  }
  gfx_flushAsync();
}
