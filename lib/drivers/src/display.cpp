#include "display.h"

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Wire.h>

#include "schedule.h"

namespace display {

namespace {
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool s_ok = false;

const char *const DAYS[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

void header(const ScreenData &d, uint8_t page, const char *title) {
  const uint32_t m = d.minute % schedule::MIN_PER_WEEK;
  oled.setCursor(0, 0);
  oled.printf("%s %02lu:%02lu", DAYS[m / schedule::MIN_PER_DAY],
              (unsigned long)((m % schedule::MIN_PER_DAY) / 60), (unsigned long)(m % 60));
  oled.setCursor(66, 0);
  oled.printf("%-6s%u/%u", title, page + 1, PAGES);
  oled.drawFastHLine(0, 10, 128, SSD1306_WHITE);
}

void homePage(const ScreenData &d) {
  oled.setCursor(0, 14);
  if (d.nextSlot >= 0) {
    char when[16];
    schedule::formatMinute(schedule::slotMinute((uint8_t)d.nextSlot), when, sizeof(when));
    oled.printf("Next: %s", schedule::slotName((uint8_t)d.nextSlot));
    oled.setCursor(0, 24);
    oled.printf("%s in %lu min", when + 4, (unsigned long)d.minutesToNext);
  } else {
    oled.print("No doses scheduled");
  }
  oled.drawFastHLine(0, 35, 128, SSD1306_WHITE);
  oled.setCursor(0, 40);
  if (d.doseActive) {
    oled.setTextSize(1);
    oled.printf("TAKE %s NOW", schedule::slotName(d.doseSlot));
    oled.setCursor(0, 52);
    oled.printf("%lus left %s", (unsigned long)d.doseRemainingS, d.silenced ? "(silenced)" : "");
  } else if (d.lastSlot >= 0) {
    oled.printf("Last: %s", schedule::slotName((uint8_t)d.lastSlot));
    oled.setCursor(0, 52);
    oled.print(d.lastOutcome);
  } else {
    oled.print("All good");
  }
}

void schedulePage(const ScreenData &d) {
  for (uint8_t day = 0; day < 7; ++day) {
    oled.setCursor(day < 4 ? 0 : 66, 14 + (day % 4) * 12);
    const bool am = (d.scheduleMask >> (day * 2)) & 1u;
    const bool pm = (d.scheduleMask >> (day * 2 + 1)) & 1u;
    oled.printf("%s %s %s", DAYS[day], am ? "AM" : "--", pm ? "PM" : "--");
  }
}

void systemPage(const ScreenData &d) {
  oled.setCursor(0, 14);
  oled.printf("Up   %lus", (unsigned long)d.uptimeS);
  oled.setCursor(0, 24);
  oled.printf("RTC  %s", d.rtcOk ? "ok" : "MISSING");
  oled.setCursor(0, 34);
  oled.printf("WiFi %s", d.wifi);
  oled.setCursor(0, 44);
  oled.printf("Sent %lu  queued %u", (unsigned long)d.alertsSent, d.outboxSize);
}
}  // namespace

bool begin() {
  s_ok = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (s_ok) {
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.clearDisplay();
    oled.display();
  }
  return s_ok;
}

void render(const ScreenData &d, uint8_t page) {
  if (!s_ok) return;
  oled.clearDisplay();
  oled.setTextSize(1);
  switch (page % PAGES) {
    case 0: header(d, page, "Home"); homePage(d); break;
    case 1: header(d, page, "Plan"); schedulePage(d); break;
    default: header(d, page, "Sys"); systemPage(d); break;
  }
}

void show() {
  if (s_ok) oled.display();
}

}  // namespace display
