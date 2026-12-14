#include "pill_sensor.h"

#include <Arduino.h>

namespace pill_sensor {

namespace {
uint8_t s_pin = 0;     // set once in begin(), read-only afterwards
int s_emptyLevel = 1;
}  // namespace

void begin(uint8_t pin, int emptyLevel) {
  s_pin = pin;
  s_emptyLevel = emptyLevel;
  pinMode(pin, INPUT);
}

bool isEmpty(Override ov) {
  if (ov == Override::ForceEmpty) return true;
  if (ov == Override::ForceFull) return false;
  return digitalRead(s_pin) == s_emptyLevel;
}

}  // namespace pill_sensor
