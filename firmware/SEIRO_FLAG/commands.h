// SEIRO FLAG -- service commands carried by the SimHub "vendo" message.
// SPDX-License-Identifier: MIT
//
// Used by tools/seiro_tool.py (production test, orientation, current calibration).
// Every reply ends with a line "OK" or "ERR <reason>".
//
//   ping                      -> PONG <product> <version>
//   info                      -> identity, settings, statistics
//   get                       -> key=value for every setting
//   set <key> <value>         -> change a setting in RAM (use "save" to keep it)
//        keys: rot mirror layout maxbr intro limit static chr chg chb timeout
//   save | load | defaults
//   stats | stats reset
//   test arrow                -> orientation pattern (arrow up, green dot top-left, red dot top-right)
//   test fill R G B N         -> first N LEDs in a colour, through the current limiter
//   test raw R G B N          -> same, exact PWM values, no limiter (calibration);
//                                refused if the worst-case estimate exceeds 500 mA
//   test intro                -> replay the welcome animation
//   test end                  -> back to normal operation
#pragma once
#include <Arduino.h>
#include "config.h"
#include "settings.h"
#include "display.h"
#include "serialnumber.h"
#include "protocol.h"

// Shared with the main sketch.
extern CRGB testFrame[MATRIX_LEDS];
extern bool testRaw;
void enterTestMode();
void exitTestMode();
void replayIntro();
void testFrameChanged();
void statsReset();
extern uint16_t maxHostGapMs;
extern uint8_t  lineStateNow;
extern uint16_t lineStateChanges;
extern uint16_t hostLostEvents;
const __FlashStringHelper* stateName();

static const uint16_t RAW_SAFETY_MA = 500;

static void replyOk() { Serial.println(F("OK")); }
static void replyErr(const __FlashStringHelper* why) { Serial.print(F("ERR ")); Serial.println(why); }

static void kv(const __FlashStringHelper* k, long v) { Serial.print(k); Serial.print('='); Serial.println(v); }

static void printSettings() {
  kv(F("rot"), settings.rotation);
  kv(F("mirror"), settings.mirror);
  kv(F("layout"), settings.layout);
  kv(F("maxbr"), settings.maxBrightness);
  kv(F("intro"), settings.introEnabled);
  kv(F("limit"), settings.limitMa);
  kv(F("static"), settings.staticMa);
  kv(F("chr"), settings.chCma[0]);
  kv(F("chg"), settings.chCma[1]);
  kv(F("chb"), settings.chCma[2]);
  kv(F("timeout"), settings.linkTimeoutMs);
}

static void printStats() {
  kv(F("frames"), protoStats.frames);
  kv(F("bad_frames"), protoStats.badFrames);
  kv(F("aborted"), protoStats.aborted);
  kv(F("commands"), protoStats.commands);
  kv(F("max_host_gap_ms"), maxHostGapMs);
  kv(F("est_ma"), powerStats.lastEstimateMa);
  kv(F("req_ma"), powerStats.lastRequestMa);
  kv(F("peak_req_ma"), powerStats.peakRequestMa);
  kv(F("scale"), powerStats.lastScale);
  kv(F("limited_frames"), powerStats.limitedFrames);
  kv(F("line_state"), lineStateNow);
  kv(F("line_changes"), lineStateChanges);
  kv(F("host_lost"), hostLostEvents);
  kv(F("uptime_s"), millis() / 1000);
}

// Tokenizer over the (NUL-terminated, writable) vendor message.
static char* tokNext(char*& p) {
  while (*p == ' ') p++;
  if (!*p) return nullptr;
  char* start = p;
  while (*p && *p != ' ') p++;
  if (*p) *p++ = 0;
  return start;
}

static bool tokInt(char*& p, long& out) {
  char* t = tokNext(p);
  if (!t) return false;
  char* end;
  out = strtol(t, &end, 10);
  return *end == 0;
}

static bool setKey(const char* k, long v) {
  if (v < 0 || v > 65535) return false;
  if      (!strcmp_P(k, PSTR("rot")))     settings.rotation = (uint8_t)(v & 3);
  else if (!strcmp_P(k, PSTR("mirror")))  settings.mirror = v ? 1 : 0;
  else if (!strcmp_P(k, PSTR("layout")))  { if (v > 2) return false; settings.layout = v; }
  else if (!strcmp_P(k, PSTR("maxbr")))   { if (v > 255) return false; settings.maxBrightness = v; }
  else if (!strcmp_P(k, PSTR("intro")))   settings.introEnabled = v ? 1 : 0;
  else if (!strcmp_P(k, PSTR("limit")))   settings.limitMa = v;
  else if (!strcmp_P(k, PSTR("static")))  settings.staticMa = v;
  else if (!strcmp_P(k, PSTR("chr")))     settings.chCma[0] = v;
  else if (!strcmp_P(k, PSTR("chg")))     settings.chCma[1] = v;
  else if (!strcmp_P(k, PSTR("chb")))     settings.chCma[2] = v;
  else if (!strcmp_P(k, PSTR("timeout"))) settings.linkTimeoutMs = v;
  else return false;
  settingsSanitize(settings);
  return true;
}

static void drawArrow(CRGB* f) {
  // Arrow pointing to the logical TOP of the image + two corner markers.
  static const uint8_t arrow[8] PROGMEM = {
    0b00011000,
    0b00111100,
    0b01111110,
    0b11011011,
    0b00011000,
    0b00011000,
    0b00011000,
    0b00011000,
  };
  for (uint8_t y = 0; y < 8; y++) {
    uint8_t row = pgm_read_byte(&arrow[y]);
    for (uint8_t x = 0; x < 8; x++) f[y * 8 + x] = (row & (0x80 >> x)) ? CRGB(60, 60, 60) : CRGB::Black;
  }
  f[0] = CRGB(0, 120, 0);      // top-left: green
  f[7] = CRGB(120, 0, 0);      // top-right: red
}

void onVendorMessage(const char* msg, uint16_t len) {
  char buf[VENDOR_MAX + 1];
  memcpy(buf, msg, len);
  buf[len] = 0;
  char* p = buf;
  char* cmd = tokNext(p);
  if (!cmd) { replyErr(F("empty")); return; }

  if (!strcmp_P(cmd, PSTR("ping"))) {
    Serial.print(F("PONG " FW_PRODUCT " " FW_VERSION "\r\n"));
    replyOk();
  }
  else if (!strcmp_P(cmd, PSTR("info"))) {
    char sn[SN_LEN + 1];
    Serial.println(F("product=" FW_PRODUCT));
    Serial.println(F("fw=" FW_VERSION));
    snChip(sn);   Serial.print(F("usb_serial=")); Serial.println(sn);
    snSimHub(sn); Serial.print(F("simhub_serial=")); Serial.println(sn);
    Serial.print(F("state=")); Serial.println(stateName());
    printSettings();
    printStats();
    replyOk();
  }
  else if (!strcmp_P(cmd, PSTR("get"))) { printSettings(); replyOk(); }
  else if (!strcmp_P(cmd, PSTR("set"))) {
    char* key = tokNext(p);
    long v;
    if (!key || !tokInt(p, v) || !setKey(key, v)) { replyErr(F("bad key/value")); return; }
    testFrameChanged();     // re-render with the new orientation / limits
    printSettings();
    replyOk();
  }
  else if (!strcmp_P(cmd, PSTR("save")))     { settingsSave(); replyOk(); }
  else if (!strcmp_P(cmd, PSTR("load")))     { settingsLoad(); testFrameChanged(); replyOk(); }
  else if (!strcmp_P(cmd, PSTR("defaults"))) { settingsDefaults(settings); testFrameChanged(); printSettings(); replyOk(); }
  else if (!strcmp_P(cmd, PSTR("stats"))) {
    char* sub = tokNext(p);
    if (sub && !strcmp_P(sub, PSTR("reset"))) statsReset();
    printStats();
    replyOk();
  }
  else if (!strcmp_P(cmd, PSTR("test"))) {
    char* what = tokNext(p);
    if (!what) { replyErr(F("test what?")); return; }
    if (!strcmp_P(what, PSTR("end"))) { exitTestMode(); replyOk(); return; }
    if (!strcmp_P(what, PSTR("intro"))) { replayIntro(); replyOk(); return; }
    if (!strcmp_P(what, PSTR("arrow"))) {
      enterTestMode();
      testRaw = false;
      drawArrow(testFrame);
      testFrameChanged();
      replyOk();
      return;
    }
    bool raw = !strcmp_P(what, PSTR("raw"));
    if (raw || !strcmp_P(what, PSTR("fill"))) {
      long r, g, b, n;
      if (!tokInt(p, r) || !tokInt(p, g) || !tokInt(p, b) || !tokInt(p, n) ||
          r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 || n < 0 || n > MATRIX_LEDS) {
        replyErr(F("usage: test fill|raw R G B N"));
        return;
      }
      if (raw) {
        // Worst-case estimate with conservative channel currents (>= 16 mA each).
        uint32_t cma = 0;
        long v[3] = {r, g, b};
        for (uint8_t c = 0; c < 3; c++) {
          uint16_t ch = settings.chCma[c] > 1600 ? settings.chCma[c] : 1600;
          cma += (uint32_t)v[c] * ch / 255 * n;
        }
        if (settings.staticMa + cma / 100 > RAW_SAFETY_MA) { replyErr(F("raw pattern above 500 mA safety limit")); return; }
      }
      enterTestMode();
      testRaw = raw;
      for (uint8_t i = 0; i < MATRIX_LEDS; i++) testFrame[i] = (i < n) ? CRGB(r, g, b) : CRGB::Black;
      testFrameChanged();
      Serial.print(F("est_ma=")); Serial.println(powerStats.lastEstimateMa);
      Serial.print(F("scale=")); Serial.println(powerStats.lastScale);
      replyOk();
      return;
    }
    replyErr(F("unknown test"));
  }
  else replyErr(F("unknown command"));
}
