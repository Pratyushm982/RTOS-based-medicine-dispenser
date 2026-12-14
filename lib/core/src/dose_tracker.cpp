#include "dose_tracker.h"

namespace core {

const char *outcomeName(DoseOutcome o) {
  switch (o) {
    case DoseOutcome::Taken: return "taken";
    case DoseOutcome::MissedWindow: return "window_over";
    case DoseOutcome::MissedNextDose: return "next_dose_due";
    default: return "none";
  }
}

void DoseTracker::open(uint8_t slot, uint32_t minute, uint64_t nowMs, bool sensorEmpty) {
  snap_ = DoseSnapshot{};
  snap_.active = 1;
  snap_.slot = slot;
  snap_.minute = minute;
  snap_.alarmStartMs = nowMs;
  snap_.seenFull = sensorEmpty ? 0 : 1;  // "taken" means: was full, then became empty
  emptyRun_ = false;
}

void DoseTracker::restore(const DoseSnapshot &s) {
  snap_ = s;
  emptyRun_ = false;  // the 1 s "stays empty" check starts again after a reboot
}

uint32_t DoseTracker::remainingMs(uint64_t nowMs) const {
  if (!active()) return 0;
  const uint64_t since = nowMs - snap_.alarmStartMs;
  return since >= cfg_.windowMs ? 0 : (uint32_t)(cfg_.windowMs - since);
}

DoseStep DoseTracker::update(uint64_t nowMs, bool sensorEmpty, bool buttonPressed,
                             bool nextDoseArrived) {
  DoseStep st;
  if (!active()) return st;
  st.sinceAlarmMs = (uint32_t)(nowMs - snap_.alarmStartMs);

  if (buttonPressed && !snap_.silenced) {
    snap_.silenced = 1;
    st.justSilenced = true;
  }

  // Order matters and matches Stage A: next dose first (D9), then sensor, then window.
  if (nextDoseArrived) {
    st.outcome = DoseOutcome::MissedNextDose;
    close();
    return st;
  }

  if (!sensorEmpty) {
    snap_.seenFull = 1;
    emptyRun_ = false;
  } else if (snap_.seenFull) {
    if (!emptyRun_) {
      emptyRun_ = true;
      emptySinceMs_ = nowMs;
    }
    if (nowMs - emptySinceMs_ >= cfg_.takenStableMs) {
      st.outcome = DoseOutcome::Taken;
      close();
      return st;
    }
  }

  if (st.sinceAlarmMs >= cfg_.windowMs) {
    st.outcome = DoseOutcome::MissedWindow;
    close();
    return st;
  }

  st.buzzerOn = !snap_.silenced && (st.sinceAlarmMs % cfg_.beepCycleMs) < cfg_.beepOnMs;
  return st;
}

}  // namespace core
