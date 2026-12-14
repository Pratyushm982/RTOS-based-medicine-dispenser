// schedule.h: the dose table and slot naming.
// Plain C++ on purpose: no FreeRTOS, no Arduino. It runs on the ESP32 and in
// the PC unit tests (pio test -e native).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace schedule {

constexpr uint32_t MIN_PER_DAY  = 24 * 60;
constexpr uint32_t MIN_PER_WEEK = 7 * MIN_PER_DAY;
constexpr uint8_t  SLOTS        = 14;  // slot = day * 2 + (0 = AM, 1 = PM); day 0 = Monday
constexpr uint16_t ALL_SLOTS    = (1u << SLOTS) - 1;
constexpr uint16_t AM_SLOTS     = 0x1555;  // bits 0, 2, 4 ... 12
constexpr uint16_t PM_SLOTS     = 0x2AAA;  // bits 1, 3, 5 ... 13

// "Minute of the week": 0 = Monday 00:00 ... 10079 = Sunday 23:59.
uint32_t simMinute(uint32_t startMinute, uint32_t offsetMinutes,
                   uint32_t elapsedMs, uint32_t msPerMinute);

// Minute of the week at which a slot is due (08:00 or 20:00 on its day).
uint32_t slotMinute(uint8_t slot);

// "MON_AM" ... "SUN_PM".
const char *slotName(uint8_t slot);

// "MON_AM" (any case) -> 0 ... 13, or -1 if it is not a slot name.
int slotFromName(const char *name);

// "Mon_08:00" (underscore so log lines stay key=value without spaces).
void formatMinute(uint32_t minuteOfWeek, char *buf, size_t len);

// Which slots are switched on. Owned by ONE task (the clock); other tasks
// change it by sending a command through a queue, never by writing to it.
class Schedule {
 public:
  explicit Schedule(uint16_t mask = ALL_SLOTS) : mask_(mask & ALL_SLOTS) {}

  uint16_t mask() const { return mask_; }
  void setMask(uint16_t mask) { mask_ = mask & ALL_SLOTS; }
  bool enabled(uint8_t slot) const { return slot < SLOTS && (mask_ >> slot) & 1u; }
  bool any() const { return mask_ != 0; }

  // Slot due exactly at this minute, or -1.
  int slotDueAt(uint32_t minuteOfWeek) const;

  // Minutes from `minuteOfWeek` until the next enabled slot (0 = one is due now).
  // MIN_PER_WEEK when no slot is enabled.
  uint32_t minutesUntilNextSlot(uint32_t minuteOfWeek) const;

 private:
  uint16_t mask_;
};

}  // namespace schedule
