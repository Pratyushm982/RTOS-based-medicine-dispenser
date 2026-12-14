// rtc_clock.h: the dispenser's sense of time (IClock for lib/core).
//
// The RTC chip (DS1307 in the sim, standing in for a DS3231) keeps counting
// while the ESP32 is off or rebooting. Reading it means an I2C transfer, so we
// read it ONCE at boot, waiting for the seconds to tick over so we know the
// exact millisecond, and from then on add the ESP32's own microsecond timer.
// Result: time that survives reboots, with no I2C traffic on the dose path.
#pragma once
#include <Arduino.h>

#include "clock_source.h"

class RtcClock : public core::IClock {
 public:
  // Call once from setup(), before the tasks exist (nobody else uses I2C yet).
  // Returns false if no RTC answered; time then starts at 0 (not reboot-safe).
  bool begin();

  // Milliseconds since 1970 (Unix time) on the RTC's timeline.
  uint64_t nowMs() const override {
    return syncEpochMs_ + (uint64_t)(esp_timer_get_time() / 1000) - syncBootMs_;
  }

  bool hasRtc() const { return ok_; }

 private:
  bool ok_ = false;
  uint64_t syncEpochMs_ = 0;  // RTC time at the sync moment
  uint64_t syncBootMs_ = 0;   // ESP32 timer at the same moment
};

// The one clock, set up in setup() and read-only afterwards (safe to share).
extern RtcClock g_clock;
