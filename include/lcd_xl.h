// Screen of the Waveshare ESP32-S3-Touch-LCD-1.28 (Rev3): round 240 x 240 IPS, GC9A01 controller, on SPI.
// Pins from Waveshare's schematic (ESP32-S3-Touch-LCD-1.28-Sch.pdf, Rev3), the same as the product wiki:
//   LCD_DC 8, LCD_CS 9, LCD_CLK 10, LCD_MOSI 11, LCD_MISO 12 (unused), LCD_RST 14, LCD_BL 2 (backlight).
// The GC9A01 start-up sequence comes from LovyanGFX's Panel_GC9A01. Same small interface as gc9d01.h:
// begin(rot), rotation(rot), push(frame), fill(colour). Frames are RGB565 in the processor's byte order.
#pragma once
#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

namespace lcd {
const int P_SCLK = 10, P_MOSI = 11, P_DC = 8, P_CS = 9, P_RST = 14, P_BL = 2;
const int W = 240, H = 240;

class Panel : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel_; lgfx::Bus_SPI bus_; lgfx::Light_PWM light_;
public:
  Panel() {
    { auto b = bus_.config();
      b.spi_host = SPI2_HOST; b.spi_mode = 0; b.freq_write = 80000000; b.freq_read = 16000000; b.spi_3wire = true;
      b.use_lock = true; b.dma_channel = SPI_DMA_CH_AUTO; b.pin_sclk = P_SCLK; b.pin_mosi = P_MOSI; b.pin_miso = -1; b.pin_dc = P_DC;
      bus_.config(b); panel_.setBus(&bus_); }
    { auto p = panel_.config();
      p.pin_cs = P_CS; p.pin_rst = P_RST; p.pin_busy = -1; p.panel_width = W; p.panel_height = H; p.offset_x = 0; p.offset_y = 0;
      p.offset_rotation = 0; p.readable = false; p.invert = true; p.rgb_order = false; p.dlen_16bit = false; p.bus_shared = false;
      panel_.config(p); }
    { auto l = light_.config(); l.pin_bl = P_BL; l.invert = false; l.freq = 44100; l.pwm_channel = 7;
      light_.config(l); panel_.setLight(&light_); }
    setPanel(&panel_);
  }
};
inline Panel &dev() { static Panel d; return d; }

inline void rotation(uint8_t rot) { dev().setRotation(rot & 3); }

inline void begin(uint8_t rot) {
  dev().init(); dev().setSwapBytes(true); dev().setBrightness(255); rotation(rot);
}

// whole frame
inline void push(const uint16_t *buf) {
  dev().startWrite(); dev().pushImage(0, 0, W, H, buf); dev().endWrite();
}

// rows y0 .. y1-1 only (the rest of the screen keeps what it shows)
inline void pushRows(const uint16_t *buf, int y0, int y1) {
  dev().startWrite(); dev().pushImage(0, y0, W, y1 - y0, buf + y0 * W); dev().endWrite();
}

inline void fill(uint16_t c) { dev().fillScreen(c); }
}  // namespace lcd
