#include "stepper.h"

#include <Arduino.h>

namespace {
// Full-step sequence, coil order A+, A-, B+, B-.
constexpr uint8_t SEQ[4][4] = {
    {1, 0, 1, 0},
    {0, 1, 1, 0},
    {0, 1, 0, 1},
    {1, 0, 0, 1},
};
}  // namespace

void Stepper::begin() {
  for (int i = 0; i < 4; ++i) pinMode(pins_[i], OUTPUT);
  release();
}

void Stepper::step() {
  phase_ = (phase_ + 1) & 3;
  for (int i = 0; i < 4; ++i) digitalWrite(pins_[i], SEQ[phase_][i]);
  pos_ = (pos_ + 1) % steps_;
}

void Stepper::release() {
  for (int i = 0; i < 4; ++i) digitalWrite(pins_[i], LOW);
}
