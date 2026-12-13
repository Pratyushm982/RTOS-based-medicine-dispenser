# Predicted vs measured timing

**Predicted:** `tools/gantt.py` with the task numbers from [../design/taskset.csv](../design/taskset.csv) (Phase 2 used guesses).
**Measured:** Wokwi logic-analyzer captures, read by `tools/vcd_report.py`. Each task's trace pin is high while it is inside a job, so a pulse's width is that job's **response time**, including any time it was preempted or waiting.

## 1. Normal firmware

Capture: one full run (MON_AM taken, MON_PM missed, TUE_AM), 51.9 s, recorded with the user's Phase 3 run.

| Task | Guessed work C (Phase 2) | Predicted worst R (Phase 2) | **Measured worst job** | New predicted R (with measured C) | Deadline | OK? |
|---|---|---|---|---|---|---|
| clock | 1 | 1 | **1.06 ms** (normal ticks: 0.04 ms) | 2 | 100 | ✓ |
| pill | 2 | 3 | **11.6 ms** (normal checks: 0.08 ms) | 14 | 50 | ✓ |
| motor | 5 (CPU) | 8 | **1.0 ms CPU** spread over **70 ms** of real time | 16 | 500 | ✓ |
| alert | 10 | 18 | **22.7 ms** | 39 | 1000 | ✓ |
| heartbeat | 2 | 20 | **0.71 ms** | 40 | 1000 | ✓ |

| Other measurement | Value | Target |
|---|---|---|
| Clock period, min / avg / max over 514 runs | **100.0 / 100.0 / 100.0 ms** (jitter < 0.1 ms) | 100 ms |
| Dose latency: dose minute → alarm LED on | **71.7 ms** (both doses) | ≤ 100 ms (Phase 4), ≤ 1 s (D12) ✓ |
| Tray move, MON_AM | 15 pulses (14 steps + log), 70 ms | < 500 ms ✓ |

**What we learned:**
- **Two guesses were too small: pill (2 → 11.6 ms) and alert (10 → 22.7 ms).** Both are the jobs that **print the most**. Writing text to the serial port is by far the slowest thing these tasks do. A normal 50 ms pill check takes only 0.08 ms; the 11.6 ms job is the one that prints `ALARM_ON` plus the sensor hint.
- **The motor's "response" depends on what you count.** It uses only 1 ms of CPU, but the tray takes 70 ms to arrive because the motor *sleeps* 5 ms between steps. That sleeping is free time for other tasks. The prediction (R = 16) counts only CPU time, which is the right thing to count for "does it delay other tasks?". The 70 ms counts for "how long until the alarm sounds?".
- **The new prediction is pessimistic on purpose.** It assumes the pill task does its rare 12 ms job every 50 ms (U = 28.6 %). The real CPU load is a few percent. Worst-case analysis should err on the safe side, and it still says ✓ everywhere.

| Predicted (measured C, first 200 ms) | Measured (one dose) |
|---|---|
| ![predicted](predicted.png) | ![measured dose](measured-dose.png) |

Wider view: [measured-overview.png](measured-overview.png) (2 s around the first dose). Phase 1 check: [predicted-phase1.png](predicted-phase1.png) predicted B = 140 ms, and PulseView measured 140 ms.

## 2. Experiments: breaking it on purpose

Built with `pio run -e <env>`, selected with `python tools/capture.py <env>`. Numbers come from `tools/vcd_report.py captures/<env>.vcd`.

| Experiment | What was changed | Measured | Normal | Verdict |
|---|---|---|---|---|
| `exp_busy_motor` | motor **spins** 40 ms per step instead of sleeping | CPU busy **560 ms** solid during the move; alarm **563 ms** after the dose minute; clock still exactly 100.0 ms | motor CPU 1 ms; alarm 72 ms | lower tasks frozen for 0.56 s; the clock is protected by its higher priority |
| `exp_bad_priorities` | a 600 ms "report" task given priority **6, above the clock** | clock silent for **700.9 ms**; dose fired **≈ 201 ms late**; alarm **≈ 284 ms** after the dose minute; then **6 clock runs in 0.2 ms** (catch-up burst) | clock gap 100.0 ms; alarm 72 ms | the "never late" promise is broken by one wrong priority number |
| `exp_inversion` | pill (4) and heartbeat (1) share a bus guarded by a **plain binary semaphore**; a medium "hog" (2) runs 200 ms | pill job **208.6 ms**, every second, against a **50 ms** deadline | pill job ≤ 11.6 ms | **priority inversion**: the medium task, which never touches the bus, delays the high one |
| `exp_inversion_fix` | same, but the lock is a **mutex** | pill job **18.6 ms** (≈ the rest of the heartbeat's 30 ms bus use) | | ✓ **priority inheritance** bounds the wait to the low task's critical section |

![busy motor](exp-busy-motor.png)
![bad priorities](exp-bad-priorities.png)
![priority inversion](exp-inversion.png)
![priority inversion fixed](exp-inversion-fix.png)

**Note on the busy-motor experiment:** two things changed at once. Spinning instead of sleeping is the bug. The longer 40 ms step (instead of 5 ms) only makes the effect long enough to see. The extra alarm delay (563 ms) comes from the slower stepping. The *damage of busy-waiting* is that the CPU is 100 % busy for the whole move, so every lower-priority task, including the idle task, gets nothing.

## 3. Blocking: the term Phase 2's formula was missing

Response-time analysis with shared locks adds a **blocking term B**: the longest time a lower-priority task can hold a lock this task needs.

    R = C + B + Σ ⌈R / Tj⌉ × Cj

- With a **mutex**, B = the longest lower-priority critical section = the heartbeat's 30 ms on the bus. Measured wait: 18.6 ms ≤ 30 ✓.
- With a **plain semaphore**, B has no bound at all. Any medium-priority work adds to it (here + 200 ms), which is why the 50 ms deadline was missed.
