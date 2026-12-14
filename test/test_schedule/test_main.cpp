// Host tests for the dose table (runs on the PC: pio test -e native).
#include <string.h>
#include <unity.h>

#include "schedule.h"

using namespace schedule;

void setUp() {}
void tearDown() {}

void test_slot_minutes() {
  TEST_ASSERT_EQUAL_UINT32(8 * 60, slotMinute(0));                      // MON 08:00
  TEST_ASSERT_EQUAL_UINT32(20 * 60, slotMinute(1));                     // MON 20:00
  TEST_ASSERT_EQUAL_UINT32(6 * MIN_PER_DAY + 20 * 60, slotMinute(13));  // SUN 20:00
}

void test_names_round_trip() {
  for (uint8_t s = 0; s < SLOTS; ++s) TEST_ASSERT_EQUAL_INT(s, slotFromName(slotName(s)));
  TEST_ASSERT_EQUAL_INT(3, slotFromName("tue_pm"));  // any case
  TEST_ASSERT_EQUAL_INT(-1, slotFromName("TUE"));
  TEST_ASSERT_EQUAL_INT(-1, slotFromName("TUE_PMX"));
  TEST_ASSERT_EQUAL_STRING("?", slotName(14));
}

void test_slot_due_only_at_its_minute() {
  Schedule s;
  TEST_ASSERT_EQUAL_INT(0, s.slotDueAt(480));
  TEST_ASSERT_EQUAL_INT(-1, s.slotDueAt(479));
  TEST_ASSERT_EQUAL_INT(-1, s.slotDueAt(481));
}

void test_disabled_slot_never_due() {
  Schedule s;
  s.setMask(ALL_SLOTS & ~1u);  // MON_AM off
  TEST_ASSERT_EQUAL_INT(-1, s.slotDueAt(480));
  TEST_ASSERT_EQUAL_UINT32(20 * 60 - 480, s.minutesUntilNextSlot(480));  // next is MON_PM
}

void test_minutes_until_next_wraps_the_week() {
  Schedule s;
  const uint32_t sun2001 = 6 * MIN_PER_DAY + 20 * 60 + 1;
  // Sunday 20:01 -> Monday 08:00 is 11 h 59 min away, across the week boundary.
  TEST_ASSERT_EQUAL_UINT32(11 * 60 + 59, s.minutesUntilNextSlot(sun2001));
  TEST_ASSERT_EQUAL_UINT32(0, s.minutesUntilNextSlot(480));
}

void test_no_slots_enabled() {
  Schedule s(0);
  TEST_ASSERT_FALSE(s.any());
  TEST_ASSERT_EQUAL_UINT32(MIN_PER_WEEK, s.minutesUntilNextSlot(0));
}

void test_sim_minute_wraps() {
  // Sunday 23:59 + 2 minutes = Monday 00:01
  TEST_ASSERT_EQUAL_UINT32(1, simMinute(MIN_PER_WEEK - 1, 0, 2000, 1000));
}

void test_format_minute() {
  char buf[16];
  formatMinute(slotMinute(13), buf, sizeof(buf));
  TEST_ASSERT_EQUAL_STRING("Sun_20:00", buf);
  formatMinute(MIN_PER_WEEK + 61, buf, sizeof(buf));  // wraps
  TEST_ASSERT_EQUAL_STRING("Mon_01:01", buf);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_slot_minutes);
  RUN_TEST(test_names_round_trip);
  RUN_TEST(test_slot_due_only_at_its_minute);
  RUN_TEST(test_disabled_slot_never_due);
  RUN_TEST(test_minutes_until_next_wraps_the_week);
  RUN_TEST(test_no_slots_enabled);
  RUN_TEST(test_sim_minute_wraps);
  RUN_TEST(test_format_minute);
  return UNITY_END();
}
