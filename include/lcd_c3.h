// The screen of the ESP32-C3 build. One firmware runs on two Waveshare boards and finds out at start which one it is
// on: the ESP32-C3-LCD-0.71 of the small door (round GC9D01, gc9d01.h) or the bare ESP32-C3-LCD-1.47 (ST7789,
// st7789_147.h). They are told apart by the 1.47 inch board's helper chip on I2C (st7789::present()). So the web
// installer needs one image for both: it can only tell boards apart by their processor.
// The interface main.cpp uses: begin(rot), rotation(rot), push(frame), pushRows(frame, y0, y1), fill(colour).
#pragma once
#include "gc9d01.h"
#include "st7789_147.h"

namespace lcd {
static bool is147 = false;             // set by begin()
inline void begin(uint8_t rot) { is147 = st7789::present(); if (is147) st7789::begin(rot); else gc9d01::begin(rot); }
inline void rotation(uint8_t rot) { if (is147) st7789::rotation(rot); else gc9d01::rotation(rot); }
inline void push(const uint16_t *buf) { if (is147) st7789::push(buf); else gc9d01::push(buf); }
inline void pushRows(const uint16_t *buf, int y0, int y1) { if (is147) st7789::pushRows(buf, y0, y1); else gc9d01::pushRows(buf, y0, y1); }
inline void fill(uint16_t c) { if (is147) st7789::fill(c); else gc9d01::fill(c); }
}  // namespace lcd
