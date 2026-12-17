// SEIRO FLAG -- matrix output: orientation mapping + dynamic current limiter.
// SPDX-License-Identifier: MIT
//
// Every frame that reaches the LEDs (SimHub data, intro animation, test patterns,
// fades) goes through displayShow(), so the current limit applies to all of them.
//
// Current model (whole device, 5 V):
//   I = I_static + sum over LEDs and channels of  (value / 255) * I_channel_full
// I_static and I_channel_full are per-unit calibration values (settings.h).
// If the estimate exceeds the budget, the whole frame is dimmed uniformly
// (colours and proportions are kept), never clipped per pixel.
#pragma once
#include <FastLED.h>
#include "config.h"
#include "settings.h"

static CRGB ledsPhys[MATRIX_LEDS];         // what FastLED sends, physical order
static CLEDController* ledController = nullptr;

struct PowerStats {
  uint16_t lastEstimateMa;   // after limiting
  uint16_t lastRequestMa;    // before limiting
  uint8_t  lastScale;        // brightness actually sent (0..255)
  uint32_t limitedFrames;    // how many frames had to be dimmed
  uint16_t peakRequestMa;
};
static PowerStats powerStats;

// Logical pixel index (row-major, 0 = top-left as drawn in SimHub) -> physical LED index.
static uint8_t mapPixel(uint8_t i) {
  uint8_t x = i % MATRIX_W;
  uint8_t y = i / MATRIX_W;
  // rotate clockwise by quarter turns
  for (uint8_t r = 0; r < settings.rotation; r++) {
    uint8_t nx = (MATRIX_H - 1) - y;
    y = x;
    x = nx;
  }
  if (settings.mirror) x = (MATRIX_W - 1) - x;
  if (settings.layout == LAYOUT_SERPENTINE && !(y & 1)) x = (MATRIX_W - 1) - x;
  if (settings.layout == LAYOUT_SERPENTINE_REVERSE && (y & 1)) x = (MATRIX_W - 1) - x;
  return y * MATRIX_W + x;
}

static void displayBegin() {
  ledController = &FastLED.addLeds<WS2812B, MATRIX_DATA_PIN, GRB>(ledsPhys, MATRIX_LEDS);
  ledController->setDither(DISABLE_DITHER);       // no temporal dithering flicker
  ledController->setCorrection(UncorrectedColor); // SimHub colours are sent as-is
  memset(ledsPhys, 0, sizeof(ledsPhys));
  ledController->showLeds(0);
}

// Dynamic current (above I_static) of a frame at full brightness, in 1/100 mA.
static uint32_t frameDynamicCma(const CRGB* src) {
  uint16_t sum[3] = {0, 0, 0};                     // <= 64 * 255 = 16320 each
  for (uint8_t i = 0; i < MATRIX_LEDS; i++) {
    sum[0] += src[i].r;
    sum[1] += src[i].g;
    sum[2] += src[i].b;
  }
  uint32_t cma = 0;
  for (uint8_t c = 0; c < 3; c++) cma += ((uint32_t)sum[c] * settings.chCma[c] + 254) / 255;
  return cma;
}

// Largest brightness (0..255) whose estimated current fits the budget.
// dynCma = dynamic current at brightness 255, budgetMa = whole-device budget.
static uint8_t limiterScale(uint32_t dynCma, uint16_t budgetMa, uint16_t staticMa) {
  if (budgetMa <= staticMa) return 0;
  uint32_t availCma = (uint32_t)(budgetMa - staticMa) * 100UL;
  if (dynCma <= availCma) return 255;
  // FastLED scales with (v * (scale + 1)) >> 8, so subtract one step of margin.
  uint32_t s = availCma * 255UL / dynCma;
  return s > 0 ? (uint8_t)(s - 1) : 0;
}

// Send a logical frame to the matrix.
//   level      -- fade / effect level 0..255 (multiplied with the brightness cap)
//   budgetMa   -- current budget to respect (normally settings.limitMa)
static void displayShowBudget(const CRGB* src, uint8_t level, uint16_t budgetMa) {
  for (uint8_t i = 0; i < MATRIX_LEDS; i++) ledsPhys[mapPixel(i)] = src[i];

  uint8_t want = scale8_video(settings.maxBrightness, level);
  if (level == 0 || settings.maxBrightness == 0) want = 0;

  uint32_t dynFull = frameDynamicCma(src);                    // at brightness 255
  uint32_t dynWant = dynFull * want / 255UL;
  uint8_t limit = limiterScale(dynFull, budgetMa, settings.staticMa);
  uint8_t out = want < limit ? want : limit;

  uint16_t reqMa = settings.staticMa + (uint16_t)((dynWant + 99) / 100);
  powerStats.lastRequestMa = reqMa;
  if (reqMa > powerStats.peakRequestMa) powerStats.peakRequestMa = reqMa;
  if (out < want) powerStats.limitedFrames++;
  powerStats.lastScale = out;
  powerStats.lastEstimateMa = settings.staticMa + (uint16_t)((dynFull * out / 255UL + 99) / 100);

  ledController->showLeds(out);
}

static inline void displayShow(const CRGB* src, uint8_t level) {
  displayShowBudget(src, level, settings.limitMa);
}

static void displayOff() {
  memset(ledsPhys, 0, sizeof(ledsPhys));
  ledController->showLeds(0);
  powerStats.lastScale = 0;
  powerStats.lastEstimateMa = settings.staticMa;
  powerStats.lastRequestMa = settings.staticMa;
}
