#include "rtc_clock.h"

#include <RTClib.h>

RtcClock g_clock;

bool RtcClock::begin() {
  static RTC_DS1307 rtc;
  ok_ = rtc.begin();
  if (!ok_ || !rtc.isrunning()) {
    ok_ = false;
    syncBootMs_ = esp_timer_get_time() / 1000;
    syncEpochMs_ = 0;
    return false;
  }
  // The RTC only tells whole seconds. Wait (at most ~1 s) for the next second
  // to start: at that instant the time is exactly N.000 s.
  const uint32_t first = rtc.now().unixtime();
  uint32_t now = first;
  const uint32_t t0 = millis();
  while (now == first && millis() - t0 < 1100) {
    delay(5);
    now = rtc.now().unixtime();
  }
  syncBootMs_ = esp_timer_get_time() / 1000;
  syncEpochMs_ = (uint64_t)now * 1000;
  return true;
}
