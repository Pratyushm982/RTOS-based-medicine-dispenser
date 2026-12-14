// Host tests for the clock logic: when doses fire, fast-forward, catch-up,
// week wrap-around and resuming after a reboot. A FakeClock replaces real time.
#include <unity.h>

#include "dose_clock.h"

using namespace core;
using schedule::MIN_PER_DAY;
using schedule::MIN_PER_WEEK;

namespace {
const ClockConfig CFG{1000, 3, 30};        // 1 sim min = 1 s, lead 3 min, catch up 30 min
constexpr uint32_t MON_0757 = 7 * 60 + 57;
constexpr uint32_t SUN_1958 = 6 * MIN_PER_DAY + 19 * 60 + 58;
}  // namespace

void setUp() {}
void tearDown() {}

void test_fires_exactly_at_0800() {
  FakeClock clk(5000);
  DoseClock dc(clk, CFG, MON_0757);
  TEST_ASSERT_EQUAL_INT(-1, dc.tick(false).dueSlot);  // 07:57
  clk.advance(2999);
  TEST_ASSERT_EQUAL_INT(-1, dc.tick(false).dueSlot);  // 07:59.999
  clk.advance(1);
  const ClockTick t = dc.tick(false);                  // 08:00
  TEST_ASSERT_EQUAL_INT(0, t.dueSlot);
  TEST_ASSERT_EQUAL_UINT32(480, t.dueMinute);
  TEST_ASSERT_EQUAL_UINT32(0, t.lateMin);
  TEST_ASSERT_EQUAL_UINT64(8000, t.dueBoundaryMs);
  clk.advance(100);
  TEST_ASSERT_EQUAL_INT(-1, dc.tick(true).dueSlot);   // fires only once
}

void test_fast_forward_only_when_no_dose_open() {
  FakeClock clk;
  DoseClock dc(clk, CFG, MON_0757);
  clk.advance(3000);
  TEST_ASSERT_EQUAL_INT(0, dc.tick(false).dueSlot);
  clk.advance(5000);  // dose still open: time runs normally
  ClockTick t = dc.tick(true);
  TEST_ASSERT_FALSE(t.fastForwarded);
  TEST_ASSERT_EQUAL_UINT32(485, t.minute);
  t = dc.tick(false);  // dose closed: jump to 3 min before MON_PM (19:57)
  TEST_ASSERT_TRUE(t.fastForwarded);
  TEST_ASSERT_EQUAL_UINT32(20 * 60 - 3, t.minute);
  TEST_ASSERT_EQUAL_UINT32(20 * 60 - 3, dc.minuteNow());
  clk.advance(3000);
  t = dc.tick(false);
  TEST_ASSERT_EQUAL_INT(1, t.dueSlot);  // MON_PM, 3 s later
  TEST_ASSERT_EQUAL_UINT32(0, t.lateMin);
}

void test_week_wraps_from_sunday_to_monday() {
  FakeClock clk;
  DoseClock dc(clk, CFG, SUN_1958);
  clk.advance(2000);
  ClockTick t = dc.tick(false);
  TEST_ASSERT_EQUAL_INT(13, t.dueSlot);  // SUN_PM
  clk.advance(1000);
  t = dc.tick(false);                    // dose closed -> next is MONDAY 08:00, next week
  TEST_ASSERT_TRUE(t.fastForwarded);
  TEST_ASSERT_EQUAL_UINT32(MON_0757, t.minute);
  clk.advance(3000);
  t = dc.tick(false);
  TEST_ASSERT_EQUAL_INT(0, t.dueSlot);   // MON_AM
}

void test_late_tick_never_skips_a_dose() {
  FakeClock clk;
  DoseClock dc(clk, CFG, 7 * 60 + 59);
  dc.tick(false);
  clk.advance(5000);  // the clock task was held up for 5 s: minute jumps 07:59 -> 08:04
  const ClockTick t = dc.tick(false);
  TEST_ASSERT_EQUAL_INT(0, t.dueSlot);
  TEST_ASSERT_EQUAL_UINT32(4, t.lateMin);
  TEST_ASSERT_EQUAL_UINT64(1000, t.dueBoundaryMs);  // when 08:00 really began
}

void test_two_doses_due_together_fire_one_per_tick() {
  const ClockConfig wide{1000, 3, 24 * 60};  // allow a long catch-up
  FakeClock clk;
  DoseClock dc(clk, wide, 7 * 60 + 59);
  dc.tick(true);
  clk.advance((12 * 60 + 2) * 1000ull);  // jump past 08:00 AND 20:00
  ClockTick a = dc.tick(true);
  TEST_ASSERT_EQUAL_INT(0, a.dueSlot);   // oldest first
  ClockTick b = dc.tick(true);
  TEST_ASSERT_EQUAL_INT(1, b.dueSlot);   // then the next one
  TEST_ASSERT_EQUAL_UINT32(1, b.lateMin);
  TEST_ASSERT_EQUAL_INT(-1, dc.tick(true).dueSlot);
}

void test_dose_too_old_is_reported_lost() {
  FakeClock clk;
  DoseClock dc(clk, CFG, 7 * 60 + 59);
  dc.tick(true);
  clk.advance(60 * 1000);  // 1 h gap (e.g. power off), catch-up limit 30 min
  const ClockTick t = dc.tick(true);
  TEST_ASSERT_EQUAL_INT(-1, t.dueSlot);
  TEST_ASSERT_EQUAL_INT(0, t.lostSlot);
  TEST_ASSERT_EQUAL_UINT32(480, t.lostMinute);
}

void test_disabled_slot_does_not_fire() {
  FakeClock clk;
  DoseClock dc(clk, CFG, MON_0757, schedule::ALL_SLOTS & ~1u);
  const ClockTick t = dc.tick(false);  // MON_AM off -> jump straight to before MON_PM
  TEST_ASSERT_TRUE(t.fastForwarded);
  TEST_ASSERT_EQUAL_UINT32(20 * 60 - 3, t.minute);
}

void test_nothing_enabled_never_fast_forwards() {
  FakeClock clk;
  DoseClock dc(clk, CFG, MON_0757, 0);
  for (int i = 0; i < 50; ++i) {
    clk.advance(1000);
    const ClockTick t = dc.tick(false);
    TEST_ASSERT_FALSE(t.fastForwarded);
    TEST_ASSERT_EQUAL_INT(-1, t.dueSlot);
  }
}

void test_resume_after_reboot_continues_time() {
  FakeClock clk;  // stands in for the RTC: keeps counting through the reboot
  DoseClock before(clk, CFG, MON_0757);
  before.tick(false);
  clk.advance(1500);
  before.tick(false);
  const ClockState saved = before.state();

  clk.advance(1000);                      // 1 s of "power off"
  DoseClock after(clk, CFG, 0);           // a fresh boot would start at Monday 00:00 ...
  after.restore(saved);                   // ... but the saved state wins
  TEST_ASSERT_EQUAL_UINT32(7 * 60 + 59, after.minuteNow());
  clk.advance(500);
  const ClockTick t = after.tick(false);  // 08:00 exactly
  TEST_ASSERT_EQUAL_INT(0, t.dueSlot);
  TEST_ASSERT_EQUAL_UINT32(0, t.lateMin);
}

void test_reboot_across_dose_time_fires_it_late() {
  FakeClock clk;
  DoseClock before(clk, CFG, 7 * 60 + 58);
  before.tick(false);
  const ClockState saved = before.state();
  clk.advance(5000);  // off from 07:58 to 08:03
  DoseClock after(clk, CFG, 0);
  after.restore(saved);
  const ClockTick t = after.tick(false);
  TEST_ASSERT_EQUAL_INT(0, t.dueSlot);
  TEST_ASSERT_EQUAL_UINT32(3, t.lateMin);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_fires_exactly_at_0800);
  RUN_TEST(test_fast_forward_only_when_no_dose_open);
  RUN_TEST(test_week_wraps_from_sunday_to_monday);
  RUN_TEST(test_late_tick_never_skips_a_dose);
  RUN_TEST(test_two_doses_due_together_fire_one_per_tick);
  RUN_TEST(test_dose_too_old_is_reported_lost);
  RUN_TEST(test_disabled_slot_does_not_fire);
  RUN_TEST(test_nothing_enabled_never_fast_forwards);
  RUN_TEST(test_resume_after_reboot_continues_time);
  RUN_TEST(test_reboot_across_dose_time_fires_it_late);
  return UNITY_END();
}
