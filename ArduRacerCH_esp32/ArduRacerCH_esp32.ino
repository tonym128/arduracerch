// ARDURACER CH — ESP32 port (LilyGO TTGO T-Display, ST7789 135x240).
//
// The game itself (../ArduRacerCH/ArduRacerCH.ino, TrackData.h, Assets.h) is
// pulled in as text below, unchanged; everything hardware-side comes from the
// chgame-esp32-shim (see PORTING.md):
//
//   <CHGame.h>   the shim umbrella: CHGfx.h (128x128 4-bpp framebuffer),
//                chgame (touch-button input), audio:: (passive buzzer via
//                LEDC), save:: (NVS-backed two-page records)
//
// Build (arduino-cli, from the repo root):
//   ./build_esp32.sh          (see that script for the exact flags)
//
// The 128x128 game window is centred in the 135x240 panel by the shim's
// defaults (GFX_PANEL_X/Y, ST7789_COL_OFFSET/ROW_OFFSET in CHGfx.h); the
// touch-button pin table is in chgame-esp32-shim/src/esp32/pins_esp32.h.

#include <CHGame.h>            // the shim umbrella (chgame-esp32-shim/src/CHGame.h)
#include "../ArduRacerCH/ArduRacerCH.ino"   // the game, unchanged