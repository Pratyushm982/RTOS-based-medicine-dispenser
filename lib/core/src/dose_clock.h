// dose_clock.h: the clock task's brain, without the task.
//
// Turns "milliseconds on some counter" into "simulated minute of the week",
// decides when a dose is due, and fast-forwards through quiet hours (D19).
// Two safety rules the Stage A clock did not have:
//   * A late tick never skips a dose. If the clock task was held up and the
//     minute jumps from 07:59 to 08:01, 08:00 is still checked (catch-up).
//   * After a reboot (Phase 7) the saved state lets it catch up on doses that
//     fell due while it was off, and report the ones that are too old to ring.
#pragma once
#include <stdint.h>

#include "clock_source.h"
#include "schedule.h"

namespace core {

struct ClockConfig {
  uint32_t msPerMinute;         // 1000 in the demo (1 sim minute = 1 s), 60000 in real time
  uint32_t fastForwardLeadMin;  // jump to this many minutes before the next dose; 0 = never jump
  uint32_t maxCatchUpMin;       // a dose older than this is reported as lost, not rung
};

// Everything needed to continue after a reboot (saved to flash in Phase 7).
struct ClockState {
  uint64_t anchorMs;      // counter value at which anchorMinute began
  uint32_t anchorMinute;  // minute of the week
  uint32_t lastChecked;   // last minute already checked for doses
  uint16_t scheduleMask;  // enabled slots
};

struct ClockTick {
  uint32_t minute = 0;          // current minute of the week (after any fast-forward)
  int      dueSlot = -1;        // slot to fire now, or -1
  uint32_t dueMinute = 0;       // minute that slot was due
  uint64_t dueBoundaryMs = 0;   // counter value when that minute began (for latency)
  uint32_t lateMin = 0;         // how many minutes late the slot is being fired
  int      lostSlot = -1;       // a slot that fell due too long ago (report as missed), or -1
  uint32_t lostMinute = 0;
  bool     fastForwarded = false;
};

class DoseClock {
 public:
  DoseClock(const IClock &clock, const ClockConfig &cfg, uint32_t startMinute,
            uint16_t scheduleMask = schedule::ALL_SLOTS);

  // Call every clock period. `doseOpen` = a dose is still being handled
  // (no fast-forward then). Fires at most one slot per call.
  ClockTick tick(bool doseOpen);

  // Current minute without changing any state.
  uint32_t minuteNow() const;

  schedule::Schedule &schedule() { return sched_; }
  const schedule::Schedule &schedule() const { return sched_; }

  ClockState state() const;
  void restore(const ClockState &s);

 private:
  const IClock &clk_;
  ClockConfig cfg_;
  schedule::Schedule sched_;
  uint64_t anchorMs_;
  uint32_t anchorMinute_;
  uint32_t lastChecked_;
};

}  // namespace core
