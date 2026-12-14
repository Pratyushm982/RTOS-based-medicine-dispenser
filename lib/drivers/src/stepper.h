// stepper.h: 4-wire stepper driver (Wokwi stepper, standing in for a
// 28BYJ-48 + ULN2003). Full-step sequence, one step per call.
#pragma once
#include <stdint.h>

class Stepper {
 public:
  Stepper(const uint8_t coilPins[4], uint32_t stepsPerRev) : steps_(stepsPerRev) {
    for (int i = 0; i < 4; ++i) pins_[i] = coilPins[i];
  }
  void begin();
  void step();        // one step forward
  void release();     // all coils off (saves power, motor stays put)

  uint32_t position() const { return pos_; }       // 0 .. stepsPerRev-1
  void setPosition(uint32_t p) { pos_ = p % steps_; }

 private:
  uint8_t pins_[4];
  uint32_t steps_;
  uint32_t pos_ = 0;
  uint8_t phase_ = 0;
};
