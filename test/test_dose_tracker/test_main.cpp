// Host tests for the dose state machine: taken, missed, silenced, two doses
// close together (rule D9) and resuming after a reboot.
#include <unity.h>

#include "dose_tracker.h"

using namespace core;

namespace {
const DoseConfig CFG{30000, 1000, 300, 1000};  // 30 s window, 1 s stable, beep 300/1000
constexpr uint32_t STEP = 50;                  // the pill task checks every 50 ms

// Run update() every 50 ms for `ms` with fixed inputs; stop at the first outcome.
DoseStep run(DoseTracker &d, uint64_t &now, uint32_t ms, bool empty) {
  DoseStep st;
  for (uint32_t t = 0; t < ms; t += STEP) {
    now += STEP;
    st = d.update(now, empty, false, false);
    if (st.outcome != DoseOutcome::None) break;
  }
  return st;
}
}  // namespace

void setUp() {}
void tearDown() {}

void test_taken_after_one_second_empty() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);                  // pills in
  TEST_ASSERT_EQUAL(DoseOutcome::None, run(d, now, 2000, false).outcome);
  DoseStep st = run(d, now, 950, true);        // removed, but not for long enough yet
  TEST_ASSERT_EQUAL(DoseOutcome::None, st.outcome);
  st = run(d, now, 200, true);
  TEST_ASSERT_EQUAL(DoseOutcome::Taken, st.outcome);
  TEST_ASSERT_FALSE(d.active());
}

void test_flicker_does_not_count_as_taken() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);
  for (int i = 0; i < 10; ++i) {               // empty 600 ms, full 50 ms, again and again
    TEST_ASSERT_EQUAL(DoseOutcome::None, run(d, now, 600, true).outcome);
    TEST_ASSERT_EQUAL(DoseOutcome::None, run(d, now, 50, false).outcome);
  }
  TEST_ASSERT_TRUE(d.active());
}

void test_empty_from_the_start_is_never_taken() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, true);                   // nobody loaded the compartment
  const DoseStep st = run(d, now, 31000, true);
  TEST_ASSERT_EQUAL(DoseOutcome::MissedWindow, st.outcome);
}

void test_missed_when_window_over() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(1, 1200, now, false);
  DoseStep st = run(d, now, 29950, false);
  TEST_ASSERT_EQUAL(DoseOutcome::None, st.outcome);
  st = run(d, now, 50, false);
  TEST_ASSERT_EQUAL(DoseOutcome::MissedWindow, st.outcome);
  TEST_ASSERT_EQUAL_UINT32(30000, st.sinceAlarmMs);
  TEST_ASSERT_EQUAL_STRING("window_over", outcomeName(st.outcome));
}

void test_two_doses_close_together_first_is_missed() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);
  run(d, now, 500, false);
  now += STEP;
  const DoseStep st = d.update(now, false, false, true);  // next dose arrives (rule D9)
  TEST_ASSERT_EQUAL(DoseOutcome::MissedNextDose, st.outcome);
  TEST_ASSERT_FALSE(d.active());
  d.open(1, 481, now, false);                  // the new one starts cleanly
  TEST_ASSERT_TRUE(d.active());
  TEST_ASSERT_EQUAL_UINT8(1, d.slot());
  TEST_ASSERT_FALSE(d.silenced());
}

void test_next_dose_wins_over_taken_in_same_step() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);
  run(d, now, 100, false);
  run(d, now, 950, true);                      // empty for 900 ms so far
  now += 2 * STEP;                             // this step would complete "taken" ...
  const DoseStep st = d.update(now, true, false, true);  // ... but the next dose came too
  TEST_ASSERT_EQUAL(DoseOutcome::MissedNextDose, st.outcome);
}

void test_button_silences_but_dose_stays_open() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);
  now += STEP;
  DoseStep st = d.update(now, false, false, false);
  TEST_ASSERT_TRUE(st.buzzerOn);               // 50 ms into the 300 ms beep
  now += STEP;
  st = d.update(now, false, true, false);
  TEST_ASSERT_TRUE(st.justSilenced);
  TEST_ASSERT_FALSE(st.buzzerOn);
  TEST_ASSERT_TRUE(d.active());
  now += STEP;
  st = d.update(now, false, true, false);      // second press: nothing new
  TEST_ASSERT_FALSE(st.justSilenced);
}

void test_beep_pattern() {
  DoseTracker d(CFG);
  d.open(0, 480, 0, false);
  TEST_ASSERT_TRUE(d.update(250, false, false, false).buzzerOn);
  TEST_ASSERT_FALSE(d.update(300, false, false, false).buzzerOn);
  TEST_ASSERT_FALSE(d.update(950, false, false, false).buzzerOn);
  TEST_ASSERT_TRUE(d.update(1000, false, false, false).buzzerOn);
}

void test_resume_after_reboot_keeps_the_window() {
  DoseTracker d(CFG);
  uint64_t now = 100000;
  d.open(2, 2 * 1440 + 480, now, false);
  run(d, now, 10000, false);                   // 10 s into the window
  d.update(now, false, true, false);           // silenced
  const DoseSnapshot saved = d.snapshot();

  DoseTracker r(CFG);                          // after the reboot
  r.restore(saved);
  now += 3000;                                 // reboot took 3 s
  TEST_ASSERT_TRUE(r.active());
  TEST_ASSERT_TRUE(r.silenced());
  TEST_ASSERT_EQUAL_UINT32(17000, r.remainingMs(now));
  const DoseStep st = run(r, now, 20000, false);
  TEST_ASSERT_EQUAL(DoseOutcome::MissedWindow, st.outcome);
  TEST_ASSERT_EQUAL_UINT64(100000 + 30000, now);  // still 30 s after the ORIGINAL alarm
}

void test_taken_during_reboot_is_seen_after_it() {
  DoseTracker d(CFG);
  uint64_t now = 0;
  d.open(0, 480, now, false);
  run(d, now, 2000, false);
  DoseTracker r(CFG);
  r.restore(d.snapshot());
  now += 4000;                                 // pills taken while the device was rebooting
  const DoseStep st = run(r, now, 1100, true);
  TEST_ASSERT_EQUAL(DoseOutcome::Taken, st.outcome);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_taken_after_one_second_empty);
  RUN_TEST(test_flicker_does_not_count_as_taken);
  RUN_TEST(test_empty_from_the_start_is_never_taken);
  RUN_TEST(test_missed_when_window_over);
  RUN_TEST(test_two_doses_close_together_first_is_missed);
  RUN_TEST(test_next_dose_wins_over_taken_in_same_step);
  RUN_TEST(test_button_silences_but_dose_stays_open);
  RUN_TEST(test_beep_pattern);
  RUN_TEST(test_resume_after_reboot_keeps_the_window);
  RUN_TEST(test_taken_during_reboot_is_seen_after_it);
  return UNITY_END();
}
