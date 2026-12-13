#include "schedule.h"

#include <stdio.h>

namespace schedule {

namespace {
constexpr uint32_t AM_MINUTE = 8 * 60;   // 08:00
constexpr uint32_t PM_MINUTE = 20 * 60;  // 20:00

// Which slots are switched on. All 14 for the prototype; Stage B sets this from the phone.
constexpr bool ENABLED[SLOTS] = {true, true, true, true, true, true, true,
                                 true, true, true, true, true, true, true};

const char *const NAMES[SLOTS] = {"MON_AM", "MON_PM", "TUE_AM", "TUE_PM", "WED_AM",
                                  "WED_PM", "THU_AM", "THU_PM", "FRI_AM", "FRI_PM",
                                  "SAT_AM", "SAT_PM", "SUN_AM", "SUN_PM"};
const char *const DAYS[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
}  // namespace

uint32_t simMinute(uint32_t startMinute, uint32_t offsetMinutes, uint32_t elapsedMs,
                   uint32_t msPerMinute) {
  return (startMinute + offsetMinutes + elapsedMs / msPerMinute) % MIN_PER_WEEK;
}

uint32_t slotMinute(uint8_t slot) {
  return (slot / 2) * MIN_PER_DAY + ((slot % 2) ? PM_MINUTE : AM_MINUTE);
}

int slotDueAt(uint32_t minuteOfWeek) {
  for (uint8_t s = 0; s < SLOTS; ++s) {
    if (ENABLED[s] && slotMinute(s) == minuteOfWeek) return s;
  }
  return -1;
}

uint32_t minutesUntilNextSlot(uint32_t minuteOfWeek) {
  uint32_t best = MIN_PER_WEEK;
  for (uint8_t s = 0; s < SLOTS; ++s) {
    if (!ENABLED[s]) continue;
    const uint32_t d = (slotMinute(s) + MIN_PER_WEEK - minuteOfWeek) % MIN_PER_WEEK;
    if (d < best) best = d;
  }
  return best;
}

const char *slotName(uint8_t slot) { return slot < SLOTS ? NAMES[slot] : "?"; }

void formatMinute(uint32_t minuteOfWeek, char *buf, size_t len) {
  const uint32_t m = minuteOfWeek % MIN_PER_WEEK;
  snprintf(buf, len, "%s_%02lu:%02lu", DAYS[m / MIN_PER_DAY],
           (unsigned long)((m % MIN_PER_DAY) / 60), (unsigned long)(m % 60));
}

}  // namespace schedule
