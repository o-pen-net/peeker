// Touch on the XL door's screen (Waveshare ESP32-S3-Touch-LCD-1.28): a CST816S controller on the board's own I2C
// bus. Pins from Waveshare's schematic (Rev3): SDA 6, SCL 7, interrupt 5 (low while there is news), reset 13.
// Registers (CST816S data sheet): 0x01 gesture (0 none, 1-4 swipes, 5 tap, 0x0B double tap, 0x0C long press),
// 0x02 fingers, 0x03-0x06 position, 0xA7 chip id, 0xA9 firmware version, 0xFE 1 = don't fall asleep.
#pragma once
#include <Arduino.h>
#include <Wire.h>

namespace touch {
const int P_SDA = 6, P_SCL = 7, P_INT = 5, P_RST = 13, ADDR = 0x15;
enum Event : uint8_t { NONE, TAP, DOUBLE_TAP, LONG_PRESS, SWIPE };
static uint8_t chipId = 0, fwVersion = 0; static uint32_t taps = 0;
static volatile bool news = false;
static void IRAM_ATTR onInt() { news = true; }

inline bool readRegs(uint8_t reg, uint8_t *out, int n) {
  Wire.beginTransmission(ADDR); Wire.write(reg); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADDR, n) != n) return false;
  for (int i = 0; i < n; i++) out[i] = Wire.read();
  return true;
}
inline void writeReg(uint8_t reg, uint8_t v) { Wire.beginTransmission(ADDR); Wire.write(reg); Wire.write(v); Wire.endTransmission(); }

// true if the controller answered
inline bool begin() {
  pinMode(P_RST, OUTPUT); digitalWrite(P_RST, LOW); delay(10); digitalWrite(P_RST, HIGH); delay(60);
  Wire.begin(P_SDA, P_SCL, 400000);
  uint8_t id[3] = {};
  if (!readRegs(0xA7, id, 3)) return false;                      // 0xA7 chip id, 0xA8 project id, 0xA9 firmware
  chipId = id[0]; fwVersion = id[2];
  writeReg(0xFE, 0x01);                                           // stay awake, so a tap is never missed
  pinMode(P_INT, INPUT_PULLUP); attachInterrupt(digitalPinToInterrupt(P_INT), onInt, FALLING);
  return chipId != 0 && chipId != 0xFF;
}

// what happened since the last call (the controller does the gesture recognition itself)
inline Event poll() {
  if (!news) return NONE;
  news = false;
  uint8_t r[2] = {};
  if (!readRegs(0x01, r, 2)) return NONE;
  switch (r[0]) {
    case 0x05: taps++; return TAP;
    case 0x0B: taps++; return DOUBLE_TAP;
    case 0x0C: return LONG_PRESS;
    case 0x01: case 0x02: case 0x03: case 0x04: return SWIPE;
    default: return NONE;
  }
}
}  // namespace touch
