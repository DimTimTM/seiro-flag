// SEIRO FLAG -- sim-racing flag display firmware V1.0.0
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 SEIRO
//
// Hardware : ATmega32U4 16 MHz 5 V (Pro Micro), WS2812B 8x8 matrix on D6, USB-powered.
// Host     : SimHub (Devices > Add device), "Standard Serial" protocol SIMHUB_1.4.
//
// States
//   INTRO   brand animation after power-up (~3.4 s, always completes; SimHub frames are queued)
//   IDLE    matrix dark, waiting for SimHub
//   LIVE    showing SimHub frames (smooth fade-in on (re)connection)
//   FADEOUT link lost (timeout, port closed by the PC, USB suspend) -> smooth fade to dark
//   TEST    service patterns from tools/seiro_tool.py
//
// Every frame is passed through the current limiter in display.h.

#include <avr/wdt.h>
#include <FastLED.h>
#include "config.h"
#include "settings.h"
#include "serialnumber.h"
#include "display.h"
#include "intro.h"
#include "protocol.h"
#include "commands.h"

SerialNumberModule usbSerialNumber;      // provides USB iSerialNumber (must exist before USB attach)

enum AppState : uint8_t { ST_INTRO, ST_IDLE, ST_LIVE, ST_FADEOUT, ST_TEST };

static AppState state = ST_INTRO;
static uint32_t stateSinceMs = 0;
static uint32_t lastHostMs = 0;          // last complete command from the host
static uint32_t lastRenderMs = 0;
static bool     frameDirty = false;
static bool     hostSeen = false;
static bool     liveFramePending = false; // SimHub frame received while the intro was playing
static CRGB     liveFrame[MATRIX_LEDS];
static uint8_t  fadeFrom = 0;            // level at the start of a fade
static uint8_t  level = 0;               // current output level 0..255
static bool     uploadUnlocked = false;
static uint32_t lastTestCmdMs = 0;

CRGB     testFrame[MATRIX_LEDS];
bool     testRaw = false;
uint16_t maxHostGapMs = 0;
uint8_t  lineStateNow = 0;               // diagnostics: bit0 DTR, bit1 RTS
uint16_t lineStateChanges = 0;
uint16_t hostLostEvents = 0;
static bool dtrDropped = false;          // set on a 1->0 DTR edge, consumed by hostLost()

static const uint16_t RENDER_PERIOD_MS  = 15;    // animation / fade frame period
static const uint16_t REFRESH_PERIOD_MS = 500;   // re-send the image even if unchanged (glitch immunity)
static const uint32_t TEST_TIMEOUT_MS   = 120000UL;

const __FlashStringHelper* stateName() {
  switch (state) {
    case ST_INTRO:   return F("intro");
    case ST_IDLE:    return F("idle");
    case ST_LIVE:    return F("live");
    case ST_FADEOUT: return F("fadeout");
    default:         return F("test");
  }
}

static void setState(AppState s) {
  state = s;
  stateSinceMs = millis();
}

// ---------------------------------------------------------------- protocol callbacks
void onHostActivity() {
  uint32_t now = millis();
  if (hostSeen && state == ST_LIVE) {
    uint32_t gap = now - lastHostMs;
    if (gap > maxHostGapMs) maxHostGapMs = gap > 65535UL ? 65535U : (uint16_t)gap;
  }
  hostSeen = true;
  lastHostMs = now;
}

void onMatrixFrame(const CRGB* frame) {
  memcpy(liveFrame, frame, sizeof(liveFrame));
  frameDirty = true;
  if (state != ST_LIVE) dtrDropped = false;   // a DTR edge from before (re)connection is stale
  switch (state) {
    case ST_INTRO:
      liveFramePending = true;   // let the brand animation finish, then fade into SimHub's content
      break;
    case ST_IDLE:
      fadeFrom = 0;
      setState(ST_LIVE);
      break;
    case ST_FADEOUT:
      fadeFrom = level;          // resume from where the fade-out was
      setState(ST_LIVE);
      break;
    default:
      break;                     // LIVE: just draw; TEST: keep the frame for later
  }
}

void onUploadUnlock() { uploadUnlocked = true; }

// ---------------------------------------------------------------- service hooks (commands.h)
void enterTestMode() {
  lastTestCmdMs = millis();
  if (state != ST_TEST) setState(ST_TEST);
}

void exitTestMode() {
  if (state != ST_TEST) return;
  displayOff();
  level = 0;
  if (hostSeen && (millis() - lastHostMs) < 1000) { fadeFrom = 0; setState(ST_LIVE); frameDirty = true; }
  else setState(ST_IDLE);
}

void replayIntro() {
  setState(ST_INTRO);
}

static void showRaw(const CRGB* src) {
  for (uint8_t i = 0; i < MATRIX_LEDS; i++) ledsPhys[mapPixel(i)] = src[i];
  uint32_t dyn = frameDynamicCma(src);
  powerStats.lastScale = 255;
  powerStats.lastEstimateMa = settings.staticMa + (uint16_t)((dyn + 99) / 100);
  powerStats.lastRequestMa = powerStats.lastEstimateMa;
  ledController->showLeds(255);
}

static void renderTest() {
  if (testRaw) showRaw(testFrame);
  else         displayShow(testFrame, 255);
}

void testFrameChanged() {
  lastTestCmdMs = millis();
  frameDirty = true;
  if (state == ST_TEST) {      // draw now so the reply carries the fresh current estimate
    renderTest();
    frameDirty = false;
    lastRenderMs = millis();
  }
}

void statsReset() {
  memset(&protoStats, 0, sizeof(protoStats));
  memset(&powerStats, 0, sizeof(powerStats));
  maxHostGapMs = 0;
}

// ---------------------------------------------------------------- link supervision
static bool hostLost(uint32_t now) {
  if (settings.linkTimeoutMs && (now - lastHostMs) > settings.linkTimeoutMs) return true;
  if (dtrDropped) { dtrDropped = false; return true; }   // the PC closed the COM port
  if (USBDevice.isSuspended()) return true;               // PC asleep / USB suspended
  return false;
}

// ---------------------------------------------------------------- upload protection
// A 1200-baud open/close makes the Arduino core arm the watchdog to jump into the
// bootloader. Outside the upload window (and unless unlocked) we cancel that reset
// and restore the RAM word the core overwrote with the boot key.
static void uploadGuard() {
#if UPLOAD_PROTECTION
  if (uploadUnlocked || millis() < UPLOAD_WINDOW_MS) return;
  if (!(WDTCSR & (1 << WDE))) return;                      // nothing armed (watchdog unused otherwise)
  cli();
  wdt_reset();
  MCUSR &= ~(1 << WDRF);
  WDTCSR |= (1 << WDCE) | (1 << WDE);
  WDTCSR = 0;
  const bool lufa = pgm_read_word(FLASHEND - 1) == 0xDCFB;
  volatile uint16_t* key = lufa ? (volatile uint16_t*)(RAMEND - 1) : (volatile uint16_t*)0x0800;
  if (*key == 0x7777) {
    if (!lufa) *key = *(volatile uint16_t*)(RAMEND - 1);    // the core saved the original word there
    else       *key = 0;
  }
  sei();
#endif
}

// ---------------------------------------------------------------- rendering
static uint8_t easeInOut(uint8_t p) {        // smoothstep on 0..255
  uint16_t x = p;
  return (uint8_t)((x * x * (765 - 2 * x)) / 65025UL);
}

void setup() {
  // The 5 V USB rail feeds the matrix directly: start with every LED off.
  displayBegin();
  settingsLoad();
  displayOff();
  Serial.begin(115200);                      // USB CDC: the baud rate value is ignored
  setState(settings.introEnabled ? ST_INTRO : ST_IDLE);
}

void loop() {
  uploadGuard();
  protoPoll();

  uint32_t now = millis();
  bool tick = (now - lastRenderMs) >= RENDER_PERIOD_MS;

  // Windows usbser.sys forwards DTR changes reliably (RTS is not always forwarded),
  // so a falling DTR edge means "the PC closed the COM port".
  uint8_t ls = (Serial.dtr() ? 1 : 0) | (Serial.rts() ? 2 : 0);
  if (ls != lineStateNow) {
    if ((lineStateNow & 1) && !(ls & 1)) dtrDropped = true;
    lineStateNow = ls;
    lineStateChanges++;
  }

  switch (state) {
    case ST_INTRO:
      if (tick) {
        lastRenderMs = now;
        if (!introRender((uint16_t)min(now - stateSinceMs, 60000UL))) {
          displayOff();
          level = 0;
          if (liveFramePending) {        // SimHub connected during the intro
            liveFramePending = false;
            fadeFrom = 0;
            frameDirty = true;
            setState(ST_LIVE);           // hostLost() still applies if the link is already gone
          } else {
            setState(ST_IDLE);
          }
        }
      }
      break;

    case ST_IDLE:
      if (now - lastRenderMs >= REFRESH_PERIOD_MS * 2) { lastRenderMs = now; displayOff(); }
      break;

    case ST_LIVE: {
      if (hostLost(now)) { hostLostEvents++; fadeFrom = level; setState(ST_FADEOUT); break; }
      uint32_t t = now - stateSinceMs;
      bool fading = t < FADE_IN_MS;
      uint8_t target = fading ? fadeFrom + (uint8_t)((uint32_t)(255 - fadeFrom) * easeInOut(t * 255UL / FADE_IN_MS) / 255) : 255;
      if (frameDirty || (fading && tick) || (now - lastRenderMs) >= REFRESH_PERIOD_MS) {
        level = target;
        lastRenderMs = now;
        frameDirty = false;
        displayShow(liveFrame, level);
      }
      break;
    }

    case ST_FADEOUT: {
      uint32_t t = now - stateSinceMs;
      if (t >= FADE_OUT_MS) {
        level = 0;
        displayOff();
        lastRenderMs = now;
        setState(ST_IDLE);
      } else if (tick) {
        level = (uint8_t)((uint32_t)fadeFrom * (255 - easeInOut(t * 255UL / FADE_OUT_MS)) / 255);
        lastRenderMs = now;
        displayShow(liveFrame, level);
      }
      break;
    }

    case ST_TEST:
      if (now - lastTestCmdMs > TEST_TIMEOUT_MS) { exitTestMode(); break; }
      if (frameDirty || (now - lastRenderMs) >= REFRESH_PERIOD_MS) {
        frameDirty = false;
        lastRenderMs = now;
        renderTest();
      }
      break;
  }
}
