// SEIRO FLAG -- unit serial number.
// SPDX-License-Identifier: MIT
//
// The serial number is derived from the factory unique ID burnt into the
// ATmega32U4 signature row, so every unit gets its own number without any
// per-unit programming step. It is used twice:
//   * USB iSerialNumber -> Windows keeps the same COM port / device instance
//     whichever USB socket the device is plugged into;
//   * SimHub "snumb"    -> SimHub tells several identical devices apart.
// SimHub may ask the device to regenerate its number ("rnumb"); the new value
// is stored in EEPROM and only used for SimHub (USB number never changes).
#pragma once
#include <Arduino.h>
#include <EEPROM.h>
#include <avr/boot.h>
#include <PluggableUSB.h>

static const int     SN_OVERRIDE_ADDR = 64;   // 2 magic + 18 chars
static const uint8_t SN_LEN           = 18;   // "FL" + 16 hex digits

static void snFromHash(char* out, uint64_t h) {
  static const char hex[] = "0123456789ABCDEF";
  out[0] = 'F';
  out[1] = 'L';
  for (uint8_t i = 0; i < 16; i++) out[2 + i] = hex[(uint8_t)(h >> (60 - 4 * i)) & 0xF];
  out[SN_LEN] = 0;
}

// Factory serial: 64-bit FNV-1a hash of signature-row bytes 0x0E..0x17.
static void snChip(char* out) {
  uint64_t h = 0xcbf29ce484222325ULL;
  for (uint8_t a = 0x0E; a <= 0x17; a++) {
    h ^= boot_signature_byte_get(a);
    h *= 0x100000001B3ULL;
  }
  snFromHash(out, h);
}

// SimHub serial (may be overridden by "rnumb").
static void snSimHub(char* out) {
  if (EEPROM.read(SN_OVERRIDE_ADDR) == 'S' && EEPROM.read(SN_OVERRIDE_ADDR + 1) == 'N') {
    for (uint8_t i = 0; i < SN_LEN; i++) out[i] = (char)EEPROM.read(SN_OVERRIDE_ADDR + 2 + i);
    out[SN_LEN] = 0;
    return;
  }
  snChip(out);
}

static void snRegenerate() {
  randomSeed((uint32_t)analogRead(A0) * 31UL + micros());
  char buf[SN_LEN + 1];
  uint64_t h = ((uint64_t)(random(0x7FFFFFFFL) ^ micros()) << 32) | (uint32_t)random(0x7FFFFFFFL);
  snFromHash(buf, h);
  EEPROM.update(SN_OVERRIDE_ADDR, 'S');
  EEPROM.update(SN_OVERRIDE_ADDR + 1, 'N');
  for (uint8_t i = 0; i < SN_LEN; i++) EEPROM.update(SN_OVERRIDE_ADDR + 2 + i, buf[i]);
}

// Zero-interface PluggableUSB module whose only job is to provide iSerialNumber.
class SerialNumberModule : public PluggableUSBModule {
 public:
  SerialNumberModule() : PluggableUSBModule(0, 0, nullptr) { PluggableUSB().plug(this); }
 protected:
  bool setup(USBSetup&) override { return false; }
  int getInterface(uint8_t*) override { return 0; }
  int getDescriptor(USBSetup&) override { return 0; }
  uint8_t getShortName(char* name) override {
    snChip(name);          // ISERIAL_MAX_LEN is 20 including the terminator
    return SN_LEN;
  }
};
