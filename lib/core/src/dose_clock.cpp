#include "dose_clock.h"

namespace core {

using schedule::MIN_PER_WEEK;

namespace {
uint32_t wrap(uint64_t m) { return (uint32_t)(m % MIN_PER_WEEK); }
// Minutes from a to b going forward round the week.
uint32_t forward(uint32_t a, uint32_t b) { return (b + MIN_PER_WEEK - a) % MIN_PER_WEEK; }
}  // namespace

DoseClock::DoseClock(const IClock &clock, const ClockConfig &cfg, uint32_t startMinute,
                     uint16_t scheduleMask)
    : clk_(clock),
      cfg_(cfg),
      sched_(scheduleMask),
      anchorMs_(clock.nowMs()),
      anchorMinute_(startMinute % MIN_PER_WEEK),
      lastChecked_(wrap(startMinute + MIN_PER_WEEK - 1)) {}  // so startMinute itself is checked

uint32_t DoseClock::minuteNow() const {
  const uint64_t elapsed = (clk_.nowMs() - anchorMs_) / cfg_.msPerMinute;
  return wrap(anchorMinute_ + elapsed);
}

ClockTick DoseClock::tick(bool doseOpen) {
  const uint64_t now = clk_.nowMs();
  const uint64_t elapsedMin = (now - anchorMs_) / cfg_.msPerMinute;
  const uint32_t cur = wrap(anchorMinute_ + elapsedMin);
  const uint64_t curBoundary = anchorMs_ + elapsedMin * cfg_.msPerMinute;

  // Keep the anchor recent, so the maths never has to span more than a week.
  anchorMs_ = curBoundary;
  anchorMinute_ = cur;

  ClockTick t;
  t.minute = cur;

  uint32_t behind = forward(lastChecked_, cur);  // minutes not yet checked
  // Too far behind (e.g. the device was off for hours): those minutes are
  // too old to ring for. Report the newest dose among them as lost.
  if (behind > cfg_.maxCatchUpMin) {
    const uint32_t keepFrom = wrap(cur + MIN_PER_WEEK - cfg_.maxCatchUpMin);  // first minute kept
    for (uint32_t m = wrap(lastChecked_ + 1); m != keepFrom; m = wrap(m + 1)) {
      const int s = sched_.slotDueAt(m);
      if (s >= 0) {
        t.lostSlot = s;
        t.lostMinute = m;
      }
    }
    lastChecked_ = wrap(keepFrom + MIN_PER_WEEK - 1);
    behind = cfg_.maxCatchUpMin;
  }

  // Check the unchecked minutes oldest first. One dose per tick: if two are
  // due, the second fires on the next tick (100 ms later).
  while (behind > 0) {
    const uint32_t m = wrap(lastChecked_ + 1);
    lastChecked_ = m;
    --behind;
    const int s = sched_.slotDueAt(m);
    if (s >= 0) {
      t.dueSlot = s;
      t.dueMinute = m;
      t.lateMin = behind;
      t.dueBoundaryMs = curBoundary - (uint64_t)behind * cfg_.msPerMinute;
      return t;  // anything left is checked next tick
    }
  }

  // All caught up and nothing to do: fast-forward through the quiet hours.
  if (!doseOpen && cfg_.fastForwardLeadMin > 0 && sched_.any()) {
    const uint32_t toNext = sched_.minutesUntilNextSlot(wrap(cur + 1)) + 1;  // next one after cur
    if (toNext > cfg_.fastForwardLeadMin) {
      const uint32_t delta = toNext - cfg_.fastForwardLeadMin;
      anchorMinute_ = wrap(anchorMinute_ + delta);
      lastChecked_ = wrap(cur + delta);  // the skipped minutes have no dose in them
      t.minute = lastChecked_;
      t.fastForwarded = true;
    }
  }
  return t;
}

ClockState DoseClock::state() const {
  return ClockState{anchorMs_, anchorMinute_, lastChecked_, sched_.mask()};
}

void DoseClock::restore(const ClockState &s) {
  anchorMs_ = s.anchorMs;
  anchorMinute_ = s.anchorMinute % MIN_PER_WEEK;
  lastChecked_ = s.lastChecked % MIN_PER_WEEK;
  sched_.setMask(s.scheduleMask);
}

}  // namespace core
