// clock_source.h: where "now" comes from.
//
// The logic in lib/core never calls millis() or xTaskGetTickCount() itself.
// It asks an IClock. On the ESP32 that is the tick counter (or the RTC chip);
// in the PC tests it is a FakeClock that the test moves forward by hand, so a
// test can "wait" 30 minutes in a microsecond.
#pragma once
#include <stdint.h>

namespace core {

struct IClock {
  virtual ~IClock() = default;
  // Milliseconds on a counter that only ever goes forward.
  virtual uint64_t nowMs() const = 0;
};

class FakeClock : public IClock {
 public:
  explicit FakeClock(uint64_t startMs = 0) : t_(startMs) {}
  uint64_t nowMs() const override { return t_; }
  void advance(uint64_t ms) { t_ += ms; }
  void set(uint64_t ms) { t_ = ms; }

 private:
  uint64_t t_;
};

}  // namespace core
