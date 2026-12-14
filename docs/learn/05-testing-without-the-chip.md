# 05 · Testing the logic without the chip

Code: [lib/core/](../../lib/core/). Tests: [test/](../../test/). Run them with `pio test -e native`.

## Rehearsing the recipes on paper

So far, the only way to check the kitchen was to run the whole kitchen in the simulator: wait for 08:00, flip the switch, wait 30 seconds for a miss. That is slow, and some situations are almost impossible to stage by hand ("the clock task was held up for exactly 5 seconds across 08:00").

A real kitchen has two kinds of knowledge:

- **The recipes:** "if the pills are still there after 30 minutes, call the family". These are just rules. They don't need a stove.
- **The cooking:** the stove, the timers and the cook running between jobs. That's FreeRTOS and the hardware.

Phase 6 splits the two. The recipes now live in `lib/core/`, in plain C++ with **no FreeRTOS and no Arduino** inside. Your PC compiles them with GCC and runs **38 small tests** in about a second. The ESP32 tasks became thin: they read the inputs, ask the core what to do, and do it.

| Piece of `lib/core` | What it decides | Used by |
|---|---|---|
| `schedule` | which slots are on; when the next one is | clock task |
| `dose_clock` | "is a dose due now?", fast-forward, catch-up after a late tick or a reboot | clock task |
| `dose_tracker` | taken / missed / silenced, the beep pattern, rule D9 | pill task |
| `alert_outbox` | alerts waiting for WiFi, retries with growing waits | alert task (Phase 8) |
| `command` | understands `disable TUE_PM`, `status`, `reboot` ... | heartbeat (serial) now, phone in Phase 8 |

## The fake clock trick

The rules depend on time ("30 minutes later"). If the core called `millis()` itself, a test would really have to wait 30 seconds.

So the core never asks the chip for the time. It asks an **`IClock`**: "what time is it?". On the ESP32 the answer comes from the FreeRTOS tick counter (and in Phase 7, from the RTC chip). In a test the answer comes from a **`FakeClock`**, which only moves when the test says `clk.advance(30000)`. A test can "wait" half an hour in a microsecond, and it gets the same answer every time it runs.

This is called **dependency injection**: hand the code the things it depends on, instead of letting it grab them. It's the standard way to unit-test embedded code.

## A real bug the tests made us fix

Writing the test "what if the clock task runs late?" exposed a hole in the Stage A clock. It only checked the *current* minute. Suppose the clock task was held up (remember `exp_bad_priorities`) and the minute jumped straight from 07:59 to 08:01. Then **08:00 was never checked, and the dose silently never happened.**

The new `dose_clock` remembers the last minute it checked and walks through every minute it skipped, oldest first. A dose is fired late (and the log says `late_min=2`) instead of not at all. If the gap is longer than the dose window (the device was off for hours), ringing makes no sense any more, so it reports the dose as **lost** and the family is alerted (`reason=missed_while_off`).

## What the tests cover

- Doses fire at exactly 08:00 / 20:00, once, and never when switched off.
- **Week wrap-around:** Sunday 20:00 → fast-forward → Monday 08:00 of the next week.
- **Two doses close together:** if the next dose arrives while one is still open, the first is closed as missed (rule D9). If two fall due in one catch-up, they fire on two consecutive ticks, oldest first.
- Taken needs "full, then empty for 1 s". A flickering sensor or a compartment that was empty from the start never counts.
- **Reboot mid-dose:** the saved state brings back the same window end (the 30 minutes don't restart), the silenced buzzer stays silent, and pills taken *during* the reboot are still noticed.
- The outbox keeps an alert through any number of failed sends, retrying after 1, 2, 4, 8 ... seconds. It only drops the oldest alert when all 8 places are full.
- Commands in any case and with extra spaces; nonsense is rejected.

## Experiment

Break the catch-up and watch a test catch it. In [lib/core/src/dose_clock.cpp](../../lib/core/src/dose_clock.cpp), find the line that starts `uint32_t behind = forward(...)`. Temporarily put this line right after it:

```cpp
if (behind > 1) { lastChecked_ = (cur + MIN_PER_WEEK - 1) % MIN_PER_WEEK; behind = 1; }  // "only check the current minute"
```

That is the Stage A behaviour. Run `pio test -e native -f test_dose_clock`. **`test_late_tick_never_skips_a_dose` fails** (`Expected 0 Was -1`: no dose was fired), and so do the two-doses, lost-dose and reboot-across-08:00 tests: 4 of 10. Remove the line and all 10 pass again.

**Lesson:** the timing diagrams in notes 02 and 04 tell you *when* things run. Unit tests tell you that *what* they decide is right, including in situations you can't easily stage in the simulator.
