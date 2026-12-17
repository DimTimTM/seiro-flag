// SEIRO FLAG firmware -- product configuration.
// SPDX-License-Identifier: MIT
//
// Everything a production build may need to change lives in this file
// (plus the USB VID/PID/name in build_env/.../boards.txt).
#pragma once

// ---------------------------------------------------------------- identity
#define FW_PRODUCT       "SEIRO FLAG"
#define FW_VERSION       "1.0.0"
#define FW_VERSION_CODE  0x010000UL          // major<<16 | minor<<8 | patch

// Reported to SimHub (Devices > Add device). Compiled in, cannot change later.
#define DEVICE_NAME          "FLAG"        // SimHub shows "<brand> <name>" -> "SEIRO FLAG"
#define DEVICE_BRAND         "SEIRO"
// 512 px PNG with transparent background. MUST stay online for the life of the device.
// Replace with your own permanent URL (e.g. raw.githubusercontent.com/...) before serial production.
#define DEVICE_PICTURE_URL   "https://raw.githubusercontent.com/DimTimTM/seiro-flag/main/media/seiro-flag.png"

// SimHub Standard Serial protocol values.
#define SH_PROTOCOL_VERSION  "SIMHUB_1.4"
#define SH_DEVICE_TYPE       11   // DEVICETYPE_MATRIX: one 8x8 RGB matrix
#define SH_AUTODETECT        1    // allow SimHub automatic detection
#define SH_SCREEN_RELATION   0
// SimHub sends the 64 matrix pixels starting from the bottom-right corner (relative to the
// orientation SimHub shows in its editor); 1 = reverse them into our top-left-first order.
#define SIMHUB_FRAME_REVERSED 1

// ---------------------------------------------------------------- hardware
#define MATRIX_DATA_PIN      6
#define MATRIX_W             8
#define MATRIX_H             8
#define MATRIX_LEDS          (MATRIX_W * MATRIX_H)

// Physical wiring of the 64 LEDs (see display.h).
#define LAYOUT_PROGRESSIVE         0   // every row left -> right
#define LAYOUT_SERPENTINE          1   // even rows right -> left (SimHub "serpentine")
#define LAYOUT_SERPENTINE_REVERSE  2   // odd rows right -> left

// ---------------------------------------------------------------- factory defaults
// These are used on first boot and after "factory reset". The flashing tool can
// store per-unit values in EEPROM (rotation, calibration) without recompiling.
// SEIRO FLAG assembly (verified on the first unit, 2026-12-17): the matrix is chained in vertical
// serpentine -- column 0 top->bottom, column 1 bottom->top, ... seen from the front glass.
// rotation 90 + mirror = transpose (rows <-> columns), then "reverse serpentine" flips every odd column.
#define DEFAULT_LAYOUT          LAYOUT_SERPENTINE_REVERSE
#define DEFAULT_ROTATION        1      // quarter turns clockwise: 0..3 (0/90/180/270 deg)
#define DEFAULT_MIRROR          1      // 1 = left/right mirror after rotation
#define DEFAULT_MAX_BRIGHTNESS  255    // hard cap applied to every frame (0..255)
#define DEFAULT_INTRO_ENABLED   1

// ---- current limiter (see power.h). All currents are for the whole device at 5 V.
// USB 2.0 port guarantees 500 mA. Keep a margin for the cable and the host.
#define DEFAULT_LIMIT_MA        450    // total device budget
// Current with every LED black: MCU + power LED + 64 x WS2812B quiescent current.
#define DEFAULT_STATIC_MA       80
// Extra current of ONE LED channel at full PWM (255), in 1/100 mA.
// Conservative datasheet-level values; replace with measured ones (tools/seiro_tool.py calibrate).
#define DEFAULT_CH_R_CMA        1600
#define DEFAULT_CH_G_CMA        1600
#define DEFAULT_CH_B_CMA        1600

// ---- link supervision (see SEIRO_FLAG.ino)
#define DEFAULT_LINK_TIMEOUT_MS 8000   // no command from SimHub for this long -> matrix off
#define FADE_OUT_MS             450    // smooth fade when the link is lost
#define FADE_IN_MS              180    // smooth fade when the link comes back

// ---- upload protection (SimHub Standard Serial behaviour)
// After UPLOAD_WINDOW_MS from power-up, a 1200-baud "touch" no longer resets the board
// into the bootloader, so stray software cannot wipe the firmware by accident.
// It is unlocked again by re-plugging the device or by the "unloc" command
// (tools/flash_seiro_flag.ps1 does this automatically).
#define UPLOAD_PROTECTION       1
#define UPLOAD_WINDOW_MS        15000UL

// ---- intro animation "S-Trace" (timeline in intro.h, preview: design/intro_model.py) ~3.45 s;
//      it always plays to the end; SimHub frames received meanwhile are shown right after it.
