// Minimal driver for the 160x160 round GC9D01 screen on the Waveshare ESP32-C3-LCD-0.71.
// Pins and the start-up sequence are taken from the maker's example code (ESP32-C3-LCD-0.71-Demo, TFT_eSPI setup):
// MOSI 7, SCLK 6, CS 5, DC 4, RST 8, colour order BGR, no inversion, 27 MHz. No backlight pin is defined there.
// main.cpp reaches it through lcd_c3.h, which chooses between this screen and the 1.47 inch one at start.
#pragma once
#include <Arduino.h>
#include <SPI.h>

namespace gc9d01 {
const int P_MOSI = 7, P_SCLK = 6, P_CS = 5, P_DC = 4, P_RST = 8;
const uint32_t SPI_SPEED = 27000000;

static inline void cmd(uint8_t c) { digitalWrite(P_DC, LOW); SPI.write(c); digitalWrite(P_DC, HIGH); }
static inline void dat(uint8_t d) { SPI.write(d); }
static void seq(uint8_t c, std::initializer_list<uint8_t> d) { cmd(c); for (uint8_t v : d) dat(v); }

// rot 0..3: quarter turns, same values as the maker's rotation table
inline void rotation(uint8_t rot) {
  static const uint8_t mad[4] = { 0x00, 0x40 | 0x20, 0x40 | 0x80, 0x20 | 0x80 };
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  seq(0x36, { mad[rot & 3] });
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
}

inline void begin(uint8_t rot) {
  pinMode(P_CS, OUTPUT); pinMode(P_DC, OUTPUT); pinMode(P_RST, OUTPUT);
  digitalWrite(P_CS, HIGH); digitalWrite(P_DC, HIGH);
  digitalWrite(P_RST, HIGH); delay(20); digitalWrite(P_RST, LOW); delay(20); digitalWrite(P_RST, HIGH); delay(120);
  SPI.begin(P_SCLK, -1, P_MOSI, -1);
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  cmd(0xFE); cmd(0xEF);
  for (uint8_t r = 0x80; r <= 0x8F; r++) seq(r, { 0xFF });
  seq(0x3A, { 0x05 }); seq(0xEC, { 0x01 });
  seq(0x74, { 0x02, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00 });
  seq(0x98, { 0x3E }); seq(0x99, { 0x3E }); seq(0xB5, { 0x0D, 0x0D });
  seq(0x60, { 0x38, 0x0F, 0x79, 0x67 }); seq(0x61, { 0x38, 0x11, 0x79, 0x67 });
  seq(0x64, { 0x38, 0x17, 0x71, 0x5F, 0x79, 0x67 }); seq(0x65, { 0x38, 0x13, 0x71, 0x5B, 0x79, 0x67 });
  seq(0x6A, { 0x00, 0x00 }); seq(0x6C, { 0x22, 0x02, 0x22, 0x02, 0x22, 0x22, 0x50 });
  seq(0x6E, { 0x03, 0x03, 0x01, 0x01, 0x00, 0x00, 0x0f, 0x0f, 0x0d, 0x0d, 0x0b, 0x0b, 0x09, 0x09, 0x00, 0x00,
              0x00, 0x00, 0x0a, 0x0a, 0x0c, 0x0c, 0x0e, 0x0e, 0x10, 0x10, 0x00, 0x00, 0x02, 0x02, 0x04, 0x04 });
  seq(0xBF, { 0x01 }); seq(0xF9, { 0x40 }); seq(0x9B, { 0x3B }); seq(0x93, { 0x33, 0x7F, 0x00 }); seq(0x7E, { 0x30 });
  seq(0x70, { 0x0D, 0x02, 0x08, 0x0D, 0x02, 0x08 }); seq(0x71, { 0x0D, 0x02, 0x08 }); seq(0x91, { 0x0E, 0x09 });
  seq(0xC3, { 0x19 }); seq(0xC4, { 0x19 }); seq(0xC9, { 0x3C });
  seq(0xF0, { 0x53, 0x15, 0x0A, 0x04, 0x00, 0x3E }); seq(0xF2, { 0x53, 0x15, 0x0A, 0x04, 0x00, 0x3A });
  seq(0xF1, { 0x56, 0xA8, 0x7F, 0x33, 0x34, 0x5F }); seq(0xF3, { 0x52, 0xA4, 0x7F, 0x33, 0x34, 0xDF });
  seq(0x36, { 0x00 });
  cmd(0x11);
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
  delay(200);
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  cmd(0x29);
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
  rotation(rot);
}

// whole 160 x 160 frame, RGB565 in the processor's byte order
inline void push(const uint16_t *buf) {
  static uint8_t line[160 * 2];
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  seq(0x2A, { 0, 0, 0, 159 }); seq(0x2B, { 0, 0, 0, 159 }); cmd(0x2C);
  for (int y = 0; y < 160; y++) {
    const uint16_t *p = buf + y * 160;
    for (int x = 0; x < 160; x++) { line[2 * x] = p[x] >> 8; line[2 * x + 1] = p[x] & 0xFF; }
    SPI.writeBytes(line, sizeof(line));
  }
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
}

// rows y0 .. y1-1 only (the rest of the screen keeps what it shows)
inline void pushRows(const uint16_t *buf, int y0, int y1) {
  static uint8_t line[160 * 2];
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  seq(0x2A, { 0, 0, 0, 159 }); seq(0x2B, { 0, (uint8_t)y0, 0, (uint8_t)(y1 - 1) }); cmd(0x2C);
  for (int y = y0; y < y1; y++) {
    const uint16_t *p = buf + y * 160;
    for (int x = 0; x < 160; x++) { line[2 * x] = p[x] >> 8; line[2 * x + 1] = p[x] & 0xFF; }
    SPI.writeBytes(line, sizeof(line));
  }
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
}

inline void fill(uint16_t c) {
  static uint16_t row[160]; for (auto &v : row) v = c;
  static uint8_t line[320]; for (int x = 0; x < 160; x++) { line[2 * x] = c >> 8; line[2 * x + 1] = c & 0xFF; }
  SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); digitalWrite(P_CS, LOW);
  seq(0x2A, { 0, 0, 0, 159 }); seq(0x2B, { 0, 0, 0, 159 }); cmd(0x2C);
  for (int y = 0; y < 160; y++) SPI.writeBytes(line, sizeof(line));
  digitalWrite(P_CS, HIGH); SPI.endTransaction();
}
}  // namespace gc9d01
