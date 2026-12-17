// SEIRO FLAG -- persistent per-unit settings stored in EEPROM.
// SPDX-License-Identifier: MIT
#pragma once
#include <Arduino.h>
#include <EEPROM.h>
#include "config.h"

struct Settings {
  uint8_t  layout;          // LAYOUT_*
  uint8_t  rotation;        // 0..3 quarter turns clockwise
  uint8_t  mirror;          // 0/1
  uint8_t  maxBrightness;   // 0..255
  uint8_t  introEnabled;    // 0/1
  uint8_t  reserved0;
  uint16_t limitMa;         // whole-device budget, mA
  uint16_t staticMa;        // all-black current, mA
  uint16_t chCma[3];        // R,G,B channel current at 255, 1/100 mA per LED
  uint16_t linkTimeoutMs;   // 0 = never switch off
};

static Settings settings;

static const int     SETTINGS_ADDR    = 0;
static const uint8_t SETTINGS_MAGIC0  = 'S';
static const uint8_t SETTINGS_MAGIC1  = 'F';
static const uint8_t SETTINGS_VERSION = 1;

// Absolute safety bounds, enforced whatever is written into EEPROM.
static const uint16_t LIMIT_MA_MIN = 100;
static const uint16_t LIMIT_MA_MAX = 2000;   // only for externally powered builds
static const uint16_t CH_CMA_MIN   = 300;    // 3 mA: below any real WS2812B
static const uint16_t CH_CMA_MAX   = 4000;   // 40 mA

static uint8_t crc8Update(uint8_t crc, uint8_t data) {
  // CRC-8/DVB-S2 (polynomial 0xD5), bitwise -- small and fast enough for 24 bytes.
  crc ^= data;
  for (uint8_t i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0xD5) : (uint8_t)(crc << 1);
  return crc;
}

static uint8_t settingsCrc(const Settings& s) {
  const uint8_t* p = (const uint8_t*)&s;
  uint8_t crc = 0;
  for (uint8_t i = 0; i < sizeof(Settings); i++) crc = crc8Update(crc, p[i]);
  return crc;
}

static void settingsDefaults(Settings& s) {
  s.layout        = DEFAULT_LAYOUT;
  s.rotation      = DEFAULT_ROTATION;
  s.mirror        = DEFAULT_MIRROR;
  s.maxBrightness = DEFAULT_MAX_BRIGHTNESS;
  s.introEnabled  = DEFAULT_INTRO_ENABLED;
  s.reserved0     = 0;
  s.limitMa       = DEFAULT_LIMIT_MA;
  s.staticMa      = DEFAULT_STATIC_MA;
  s.chCma[0]      = DEFAULT_CH_R_CMA;
  s.chCma[1]      = DEFAULT_CH_G_CMA;
  s.chCma[2]      = DEFAULT_CH_B_CMA;
  s.linkTimeoutMs = DEFAULT_LINK_TIMEOUT_MS;
}

// Clamp every field into a safe range. Returns true if something was changed.
static bool settingsSanitize(Settings& s) {
  Settings before = s;
  if (s.layout > LAYOUT_SERPENTINE_REVERSE) s.layout = DEFAULT_LAYOUT;
  s.rotation &= 3;
  s.mirror = s.mirror ? 1 : 0;
  s.introEnabled = s.introEnabled ? 1 : 0;
  s.limitMa  = constrain(s.limitMa, LIMIT_MA_MIN, LIMIT_MA_MAX);
  if (s.staticMa > s.limitMa - 50) s.staticMa = s.limitMa - 50;
  for (uint8_t c = 0; c < 3; c++) s.chCma[c] = constrain(s.chCma[c], CH_CMA_MIN, CH_CMA_MAX);
  if (s.linkTimeoutMs != 0 && s.linkTimeoutMs < 2000) s.linkTimeoutMs = 2000;
  return memcmp(&before, &s, sizeof(Settings)) != 0;
}

static void settingsSave() {
  settingsSanitize(settings);
  EEPROM.update(SETTINGS_ADDR + 0, SETTINGS_MAGIC0);
  EEPROM.update(SETTINGS_ADDR + 1, SETTINGS_MAGIC1);
  EEPROM.update(SETTINGS_ADDR + 2, SETTINGS_VERSION);
  const uint8_t* p = (const uint8_t*)&settings;
  for (uint8_t i = 0; i < sizeof(Settings); i++) EEPROM.update(SETTINGS_ADDR + 3 + i, p[i]);
  EEPROM.update(SETTINGS_ADDR + 3 + sizeof(Settings), settingsCrc(settings));
}

// Load settings; falls back to factory defaults if EEPROM is blank or corrupted.
static void settingsLoad() {
  bool ok = EEPROM.read(SETTINGS_ADDR + 0) == SETTINGS_MAGIC0 &&
            EEPROM.read(SETTINGS_ADDR + 1) == SETTINGS_MAGIC1 &&
            EEPROM.read(SETTINGS_ADDR + 2) == SETTINGS_VERSION;
  if (ok) {
    uint8_t* p = (uint8_t*)&settings;
    for (uint8_t i = 0; i < sizeof(Settings); i++) p[i] = EEPROM.read(SETTINGS_ADDR + 3 + i);
    ok = EEPROM.read(SETTINGS_ADDR + 3 + sizeof(Settings)) == settingsCrc(settings);
  }
  if (!ok) {
    settingsDefaults(settings);
    settingsSave();
  } else if (settingsSanitize(settings)) {
    settingsSave();
  }
}
