// trace.h: logic-analyzer trace pins.
// Rule: a task drives its pin HIGH while it is doing work and LOW before it
// blocks (waits on a queue, sleeps, waits for an event). In PulseView, a high
// pulse = "this task is in the middle of a job".
#pragma once
#include <Arduino.h>

inline void traceOn(uint8_t pin) { digitalWrite(pin, HIGH); }
inline void traceOff(uint8_t pin) { digitalWrite(pin, LOW); }
