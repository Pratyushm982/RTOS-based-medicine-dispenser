// storage.h: what must survive a reboot, kept in the ESP32's flash (NVS).
// Saved only when something changes (a dose fires, is silenced, ends; the tray
// moves; the schedule changes), never every second: flash wears out.
#pragma once
#include <stdint.h>

#include "dose_clock.h"
#include "dose_tracker.h"

namespace storage {

bool loadClock(core::ClockState &out);
void saveClock(const core::ClockState &s);

bool loadDose(core::DoseSnapshot &out);
void saveDose(const core::DoseSnapshot &s);

bool loadTray(uint32_t &stepPosition);
void saveTray(uint32_t stepPosition);

void eraseAll();  // forget everything (fresh start)

}  // namespace storage
