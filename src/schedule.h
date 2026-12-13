// schedule.h: the dose table and the fake clock maths.
// Plain C++ on purpose: no FreeRTOS, no Arduino. Time is passed in as numbers,
// so Stage B can test this on the PC without an ESP32.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace schedule {

constexpr uint32_t MIN_PER_DAY  = 24 * 60;
constexpr uint32_t MIN_PER_WEEK = 7 * MIN_PER_DAY;
constexpr uint8_t  SLOTS        = 14;  // slot = day * 2 + (0 = AM, 1 = PM); day 0 = Monday

// "Minute of the week": 0 = Monday 00:00 ... 10079 = Sunday 23:59.
uint32_t simMinute(uint32_t startMinute, uint32_t offsetMinutes,
                   uint32_t elapsedMs, uint32_t msPerMinute);

// Slot due exactly at this minute, or -1.
int slotDueAt(uint32_t minuteOfWeek);

// Minutes from `minuteOfWeek` until the next enabled slot (0 = one is due now).
uint32_t minutesUntilNextSlot(uint32_t minuteOfWeek);

// Minute of the week at which a slot is due (08:00 or 20:00 on its day).
uint32_t slotMinute(uint8_t slot);

// "MON_AM" ... "SUN_PM".
const char *slotName(uint8_t slot);

// "Mon_08:00" (underscore so log lines stay key=value without spaces).
void formatMinute(uint32_t minuteOfWeek, char *buf, size_t len);

}  // namespace schedule
