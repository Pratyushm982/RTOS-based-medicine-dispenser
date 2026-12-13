// exp.h: helpers for the Phase 4 experiments.
#pragma once
#include <Arduino.h>

// Keep the CPU busy until we have had `ms` milliseconds ON THE CPU (time spent
// preempted by other tasks doesn't count, same as in the Phase 1 demo).
// This is fake "work": it never blocks, so lower-priority tasks can't run.
inline void burnCpuMs(uint32_t ms) {
  const int64_t need = int64_t(ms) * 1000;
  int64_t done = 0;
  int64_t last = esp_timer_get_time();
  while (done < need) {
    const int64_t now = esp_timer_get_time();
    const int64_t step = now - last;
    if (step < 200) done += step;  // small step = we were running; big = preempted
    last = now;
  }
}
