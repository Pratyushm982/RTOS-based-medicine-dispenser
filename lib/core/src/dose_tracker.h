// dose_tracker.h: the pill-check task's brain, without the task.
//
// One open dose at a time. The pill task calls update() every 50 ms with what
// it sees (sensor, button, "has the next dose arrived?") and gets back what to
// do (buzzer on/off, and whether the dose just ended as TAKEN or MISSED).
//
//   open() --> ALARMING --(sensor full, then empty for takenStableMs)--> TAKEN
//                  |----(window over)------------------------------> MISSED window_over
//                  |----(next dose arrives first, rule D9)---------> MISSED next_dose_due
#pragma once
#include <stdint.h>

namespace core {

struct DoseConfig {
  uint32_t windowMs;       // 30 sim minutes
  uint32_t takenStableMs;  // compartment must read empty this long
  uint32_t beepOnMs;       // buzzer on for this long ...
  uint32_t beepCycleMs;    // ... every this long
};

enum class DoseOutcome : uint8_t { None, Taken, MissedWindow, MissedNextDose };

const char *outcomeName(DoseOutcome o);  // "none", "taken", "window_over", "next_dose_due"

// Everything needed to resume after a reboot (saved to flash in Phase 7).
struct DoseSnapshot {
  uint8_t  active;        // 1 = a dose is open
  uint8_t  slot;
  uint8_t  silenced;
  uint8_t  seenFull;
  uint32_t minute;        // minute of the week it was due
  uint64_t alarmStartMs;  // counter value when the alarm started
};

struct DoseStep {
  DoseOutcome outcome = DoseOutcome::None;
  bool buzzerOn = false;
  bool justSilenced = false;
  uint32_t sinceAlarmMs = 0;
};

class DoseTracker {
 public:
  explicit DoseTracker(const DoseConfig &cfg) : cfg_(cfg) {}

  // Alarm starts now. `sensorEmpty` = what the sensor reads right now.
  void open(uint8_t slot, uint32_t minute, uint64_t nowMs, bool sensorEmpty);

  // Called every check period while a dose is open.
  DoseStep update(uint64_t nowMs, bool sensorEmpty, bool buttonPressed, bool nextDoseArrived);

  bool active() const { return snap_.active != 0; }
  uint8_t slot() const { return snap_.slot; }
  uint32_t minute() const { return snap_.minute; }
  bool silenced() const { return snap_.silenced != 0; }
  // Time left in the window (0 if over or no dose open).
  uint32_t remainingMs(uint64_t nowMs) const;

  DoseSnapshot snapshot() const { return snap_; }
  void restore(const DoseSnapshot &s);

 private:
  void close() { snap_.active = 0; }

  DoseConfig cfg_;
  DoseSnapshot snap_{};
  uint64_t emptySinceMs_ = 0;
  bool emptyRun_ = false;
};

}  // namespace core
