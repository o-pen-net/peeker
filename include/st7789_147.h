// Screen of the Waveshare ESP32-C3-LCD-1.47: 172 x 320 IPS, ST7789, on SPI. Not round: the elf's 160 x 160 picture is
// shown in the middle of it, the rest stays black.
// Pins and the start-up sequence are from the maker's demo (github.com/waveshareteam/ESP32-C3-LCD-1.47, Arduino library
// ESP32_C3_LCD_1in47): SCLK 7, MOSI 5, DC 8. The screen's CS, RST and backlight are NOT on the processor: they hang off
// a small I2C helper chip (address 0x24, SDA 4, SCL 3): register 2 = pin directions, 3 = outputs (bit 0 screen CS,
// bit 1 screen RST, bit 2 SD card CS), 5 = backlight (0..255). The maker starts the outputs at 0xF7.
// The glass shows columns 34..205 of the controller's 240 (the same on both sides), so in every rotation the picture
// starts at 40 on the short side and at 80 on the long side.
// Same small interface as gc9d01.h: begin(rot), rotation(rot), push(frame), pushRows(frame, y0, y1), fill(colour),
// and present(): lcd_c3.h asks it at start, and uses this screen if the board is this one.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <driver/gpio.h>

namespace st7789 {
const int P_MOSI = 5, P_SCLK = 7, P_DC = 8, P_SDA = 4, P_SCL = 3;
const uint8_t IO_ADDR = 0x24, IO_DIR = 0x02, IO_OUT = 0x03, IO_PWM = 0x05;
const uint32_t SPI_SPEED = 40000000;
const int PIC = 160, SHORT0 = 40, LONG0 = 80;      // the picture, and where it starts on the 172 side and on the 320 side
static uint8_t ioOut = 0xF7, curRot = 0;
static bool ioOk = false;                           // the helper chip answered: this is the 1.47 inch board (present())

static bool ioWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(IO_ADDR); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0;
}
static void ioPin(uint8_t bit, bool high) { if (high) ioOut |= (1 << bit); else ioOut &= ~(1 << bit); ioWrite(IO_OUT, ioOut); }
inline void backlight(uint8_t v) { ioWrite(IO_PWM, v); }

static inline void cmd(uint8_t c) { digitalWrite(P_DC, LOW); SPI.write(c); digitalWrite(P_DC, HIGH); }
static inline void dat(uint8_t d) { SPI.write(d); }
static void seq(uint8_t c, std::initializer_list<uint8_t> d) { cmd(c); for (uint8_t v : d) dat(v); }
static inline void open() { SPI.beginTransaction(SPISettings(SPI_SPEED, MSBFIRST, SPI_MODE0)); }
static inline void close() { SPI.endTransaction(); }

// an area of the screen, in the current rotation: x0..x1 across, y0..y1 down (inclusive), then pixel data follows
static void window(int x0, int y0, int x1, int y1) {
  seq(0x2A, { (uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1 });
  seq(0x2B, { (uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1 });
  cmd(0x2C);
}
static inline bool sideways() { return curRot & 1; }
static inline int picX() { return sideways() ? LONG0 : SHORT0; }
static inline int picY() { return sideways() ? SHORT0 : LONG0; }

// everything black, the borders round the picture too
inline void clear() {
  static uint8_t line[320 * 2]; memset(line, 0, sizeof(line));
  const int w = sideways() ? 320 : 240, h = sideways() ? 240 : 320;
  open(); window(0, 0, w - 1, h - 1);
  for (int y = 0; y < h; y++) SPI.writeBytes(line, w * 2);
  close();
}

// rot 0..3: quarter turns. The maker's upright value is 0x48 (mirror X + BGR); the other three follow from it.
inline void rotation(uint8_t rot) {
  static const uint8_t mad[4] = { 0x48, 0x28, 0x88, 0xE8 };
  curRot = rot & 3;
  open(); seq(0x36, { mad[curRot] }); close();
  clear();
}

// Is this the 1.47 inch board? Asks for the helper chip: up to 20 times, 10 ms apart (it may still be starting), and
// it has to answer twice. On the small door's board nothing answers: pin 4 is that screen's DC line (an input on the
// screen's side) and its clock, pin 6, is not touched, so the round screen sees nothing of the question. The pins are
// let go again if nothing is there.
inline bool present() {
  Wire.begin(P_SDA, P_SCL, 400000);
  for (int i = 0; i < 20 && !ioOk; i++) { ioOk = ioWrite(IO_DIR, 0xFF) && ioWrite(IO_DIR, 0xFF); if (!ioOk) delay(10); }
  if (!ioOk) { Wire.end(); gpio_reset_pin((gpio_num_t)P_SDA); gpio_reset_pin((gpio_num_t)P_SCL); }     // plain pins again, for the other screen
  return ioOk;
}

// (after present() said yes)
inline void begin(uint8_t rot) {
  ioOut = 0xF7; ioWrite(IO_OUT, ioOut);
  backlight(0);
  ioPin(2, true); ioPin(0, false);                  // SD card off the bus, screen selected (it stays selected)
  ioPin(1, true); delay(20); ioPin(1, false); delay(20); ioPin(1, true); delay(120);
  pinMode(P_DC, OUTPUT); digitalWrite(P_DC, HIGH);
  SPI.begin(P_SCLK, -1, P_MOSI, -1);
  open();
  cmd(0x11);
  close(); delay(120); open();
  seq(0x36, { 0x00 }); seq(0x3A, { 0x55 }); seq(0xB0, { 0x00, 0xE0 });   // the maker sends 0xE8 = low byte first; we send the high byte first, like the doors
  seq(0xB2, { 0x0C, 0x0C, 0x00, 0x33, 0x33 }); seq(0xB7, { 0x75 }); seq(0xBB, { 0x1A }); seq(0xC0, { 0x80 });
  seq(0xC2, { 0x01, 0xFF }); seq(0xC3, { 0x13 }); seq(0xC4, { 0x20 }); seq(0xC6, { 0x0F }); seq(0xD0, { 0xA4, 0xA1 });
  seq(0xE0, { 0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38, 0x44, 0x4E, 0x3A, 0x17, 0x18, 0x2F, 0x30 });
  seq(0xE1, { 0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37, 0x44, 0x4D, 0x38, 0x15, 0x16, 0x2C, 0x2E });
  cmd(0x21);
  close();
  rotation(rot);                                    // sets the direction and blacks the whole glass
  open(); cmd(0x29); close();
  delay(20);
  backlight(255);
}

// rows y0 .. y1-1 of the 160 x 160 frame (RGB565 in the processor's byte order); the rest of the screen keeps what it shows
inline void pushRows(const uint16_t *buf, int y0, int y1) {
  static uint8_t line[PIC * 2];
  open(); window(picX(), picY() + y0, picX() + PIC - 1, picY() + y1 - 1);
  for (int y = y0; y < y1; y++) {
    const uint16_t *p = buf + y * PIC;
    for (int x = 0; x < PIC; x++) { line[2 * x] = p[x] >> 8; line[2 * x + 1] = p[x] & 0xFF; }
    SPI.writeBytes(line, sizeof(line));
  }
  close();
}
inline void push(const uint16_t *buf) { pushRows(buf, 0, PIC); }

// the picture's square in one colour (the test colours)
inline void fill(uint16_t c) {
  static uint8_t line[PIC * 2]; for (int x = 0; x < PIC; x++) { line[2 * x] = c >> 8; line[2 * x + 1] = c & 0xFF; }
  open(); window(picX(), picY(), picX() + PIC - 1, picY() + PIC - 1);
  for (int y = 0; y < PIC; y++) SPI.writeBytes(line, sizeof(line));
  close();
}
}  // namespace st7789
