// display.h: the 128x64 OLED (SSD1306 over I2C).
// Drawing happens in RAM; only show() talks on the I2C bus, so only show()
// needs the bus lock. The UI task fills a ScreenData and picks a page.
#pragma once
#include <stdint.h>

struct ScreenData {
  // clock
  uint32_t minute;          // minute of the week
  uint16_t scheduleMask;
  int      nextSlot;        // -1 = none enabled
  uint32_t minutesToNext;
  // dose
  bool     doseActive;
  uint8_t  doseSlot;
  uint32_t doseRemainingS;
  bool     silenced;
  int      lastSlot;        // -1 = none yet
  const char *lastOutcome;  // "taken", "window_over", ...
  // system
  uint32_t uptimeS;
  bool     rtcOk;
  uint32_t rtcEpochS;
  const char *wifi;         // "n/a", "up", "down", "off"
  uint8_t  outboxSize;
  uint32_t alertsSent;
};

namespace display {

constexpr uint8_t PAGES = 3;  // 0 home, 1 schedule, 2 system

bool begin();                                   // call from setup(), before tasks
void render(const ScreenData &d, uint8_t page); // draw into RAM (no I2C)
void show();                                    // push RAM to the panel (I2C: hold the bus lock)

}  // namespace display
