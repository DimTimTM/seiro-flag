// SEIRO FLAG -- SimHub "Standard Serial" device protocol (SIMHUB_1.4),
// independent non-blocking implementation.
// SPDX-License-Identifier: MIT
//
// Wire format (host -> device):
//   0xFF x6 (or more), then a 5-character ASCII command, then an optional payload.
//   Payload commands end with the 3-byte trailer 0xFF 0xFE 0xFD.
// Replies are text lines terminated with "\r\n".
//
//   proto dname bname dpict ddete sdete dtype ulock snumb rnumb
//   ledsc ledsl butdc sleds      (this device has no LED strip: 0 LEDs)
//   matxc smatx                  (one 8x8 matrix, 64 x RGB)
//   fansc sfans motoc smoto      (none on this device)
//   vendo <len16 BE> <payload>   (SEIRO service commands, see commands.h)
//   unloc                        (allow firmware upload)
#pragma once
#include <Arduino.h>
#include <FastLED.h>
#include "config.h"
#include "serialnumber.h"

// Implemented in the main sketch / commands.h
void onHostActivity();
void onMatrixFrame(const CRGB* frame);
void onVendorMessage(const char* msg, uint16_t len);
void onUploadUnlock();

static const uint16_t PAYLOAD_BYTE_TIMEOUT_MS = 250;   // abandon a half-received message
static const uint8_t  VENDOR_MAX = 64;

enum ProtoState : uint8_t { PS_SYNC, PS_CMD, PS_MATRIX, PS_TRAILER_ONLY, PS_VENDOR_LEN, PS_VENDOR_DATA };

struct ProtoStats {
  uint32_t frames;          // valid smatx frames
  uint32_t badFrames;       // wrong trailer
  uint32_t aborted;         // timed out mid-message
  uint32_t commands;
};
static ProtoStats protoStats;

static ProtoState  psState = PS_SYNC;
static uint8_t     psFF = 0;
static char        psCmd[6];
static uint8_t     psCmdLen = 0;
static uint16_t    psPos = 0;
static uint16_t    psLen = 0;
static uint32_t    psLastByteMs = 0;
static CRGB        psFrame[MATRIX_LEDS];          // incoming matrix frame
static char        psVendor[VENDOR_MAX + 1];

static bool cmdIs(const __FlashStringHelper* s) { return strcmp_P(psCmd, (const char*)s) == 0; }

static void protoReset() {
  psState = PS_SYNC;
  psFF = 0;
  psCmdLen = 0;
}

static void protoDispatch() {
  protoStats.commands++;
  onHostActivity();

  if (cmdIs(F("proto")))      Serial.println(F(SH_PROTOCOL_VERSION));
  else if (cmdIs(F("dname"))) Serial.println(F(DEVICE_NAME));
  else if (cmdIs(F("bname"))) Serial.println(F(DEVICE_BRAND));
  else if (cmdIs(F("dpict"))) Serial.println(F(DEVICE_PICTURE_URL));
  else if (cmdIs(F("ddete"))) Serial.println((int)SH_AUTODETECT);
  else if (cmdIs(F("sdete"))) Serial.println((int)SH_SCREEN_RELATION);
  else if (cmdIs(F("dtype"))) Serial.println((int)SH_DEVICE_TYPE);
  else if (cmdIs(F("ulock"))) { Serial.print((int)UPLOAD_PROTECTION); Serial.print(','); Serial.println(UPLOAD_WINDOW_MS); }
  else if (cmdIs(F("snumb")) || cmdIs(F("rnumb"))) {
    if (psCmd[0] == 'r') snRegenerate();
    char sn[SN_LEN + 1];
    snSimHub(sn);
    Serial.println(sn);
  }
  else if (cmdIs(F("ledsc"))) Serial.println(0);
  else if (cmdIs(F("ledsl"))) Serial.println();
  else if (cmdIs(F("butdc"))) Serial.println();
  else if (cmdIs(F("matxc"))) Serial.println(1);
  else if (cmdIs(F("fansc"))) Serial.println(0);
  else if (cmdIs(F("motoc"))) Serial.println(0);
  else if (cmdIs(F("smatx"))) { psState = PS_MATRIX; psPos = 0; return; }
  else if (cmdIs(F("sleds"))) { psState = PS_TRAILER_ONLY; psPos = 0; return; }   // 0 LEDs: trailer only
  else if (cmdIs(F("vendo"))) { psState = PS_VENDOR_LEN; psPos = 0; psLen = 0; return; }
  else if (cmdIs(F("unloc"))) { onUploadUnlock(); Serial.println(F("Upload unlocked")); }
  // sfans / smoto: no fans or motors -> no payload, nothing to do.
  protoReset();
}

static void protoByte(uint8_t c) {
  switch (psState) {
    case PS_SYNC:
      if (c == 0xFF) {
        if (psFF < 6) psFF++;
      } else if (psFF >= 6) {
        psCmd[0] = (char)c;
        psCmdLen = 1;
        psState = PS_CMD;
      } else {
        psFF = 0;
      }
      break;

    case PS_CMD:
      psCmd[psCmdLen++] = (char)c;
      if (psCmdLen == 5) {
        psCmd[5] = 0;
        protoDispatch();
      }
      break;

    case PS_MATRIX:
      if (psPos < MATRIX_LEDS * 3) {
        // CRGB is r,g,b in memory, same order as the wire. SimHub's pixel order is the reverse of
        // our logical row-major order (verified on the device: a "P" arrived rotated 180 deg).
        uint8_t px = psPos / 3, ch = psPos % 3;
#if SIMHUB_FRAME_REVERSED
        px = (MATRIX_LEDS - 1) - px;
#endif
        ((uint8_t*)psFrame)[px * 3 + ch] = c;
        psPos++;
      } else {
        uint8_t k = psPos - MATRIX_LEDS * 3;   // trailer byte index 0..2
        if (c != (uint8_t)(0xFF - k)) {
          protoStats.badFrames++;
          protoReset();
          // the byte may be the start of the next sync sequence
          if (c == 0xFF) psFF = 1;
          break;
        }
        psPos++;
        if (k == 2) {
          protoStats.frames++;
          onMatrixFrame(psFrame);
          protoReset();
        }
      }
      break;

    case PS_TRAILER_ONLY:
      if (c != (uint8_t)(0xFF - psPos)) { protoReset(); if (c == 0xFF) psFF = 1; break; }
      if (++psPos == 3) protoReset();
      break;

    case PS_VENDOR_LEN:
      psLen = (psLen << 8) | c;
      if (++psPos == 2) {
        psPos = 0;
        if (psLen == 0) { onVendorMessage("", 0); protoReset(); }
        else psState = PS_VENDOR_DATA;
      }
      break;

    case PS_VENDOR_DATA:
      if (psPos < VENDOR_MAX) psVendor[psPos] = (char)c;
      psPos++;
      if (psPos >= psLen) {
        uint16_t n = psLen < VENDOR_MAX ? psLen : VENDOR_MAX;
        psVendor[n] = 0;
        protoReset();
        onVendorMessage(psVendor, n);
      }
      break;
  }
}

// Call from loop(). Processes the bytes that are already waiting, never blocks.
static void protoPoll() {
  uint32_t now = millis();
  if (psState != PS_SYNC && (now - psLastByteMs) > PAYLOAD_BYTE_TIMEOUT_MS) {
    protoStats.aborted++;
    protoReset();
  }
  uint16_t budget = 512;                  // keep the main loop responsive
  while (budget-- && Serial.available() > 0) {
    int c = Serial.read();
    if (c < 0) break;
    psLastByteMs = now;
    protoByte((uint8_t)c);
  }
}
