# Timing analysis (done by hand, checked by `tools/gantt.py`)

**Question:** will every task always finish before its deadline, even in the worst moment? We answer it on paper before writing the dispenser code. Phase 4 then measures the real timing and compares.

## 1. The task set

From [taskset.csv](taskset.csv). All tasks run on core 1. Times are in milliseconds.

| Task | Priority | Period T | Work C (WCET guess) | Deadline D | What it does |
|---|---|---|---|---|---|
| clock | 5 (highest) | 100 | 1 | 100 | checks the fake clock and fires dose events |
| pill | 4 | 50 | 2 | 50 | reads the pill sensor while a dose is open |
| motor | 3 | ≥ 1000 (sporadic) | 5 | 500 | rotates the tray to the right compartment |
| alert | 2 | ≥ 1000 (sporadic) | 10 | 1000 | prints the missed-dose alert |
| heartbeat | 1 (lowest) | 1000 | 2 | 1000 | prints a status line |

- **WCET** means worst-case execution time: the longest the task's work can take on the CPU. These values are **guesses** for now. Phase 4 measures them.
- **Sporadic** tasks (motor, alert) don't run on a timer. They run when a message arrives. For the analysis we assume the worst case: a message arrives as often as allowed (once a second at most).
- **Motor's C is small (5 ms) even though a turn takes about 45 ms.** The motor sleeps for 3 ms between steps, and while it sleeps the CPU is free for other tasks. Only the actual stepping counts as CPU work.

## 2. CPU utilisation (how busy the CPU is)

U = sum of C / T:

| Task | C / T |
|---|---|
| clock | 1/100 = 0.010 |
| pill | 2/50 = 0.040 |
| motor | 5/1000 = 0.005 |
| alert | 10/1000 = 0.010 |
| heartbeat | 2/1000 = 0.002 |
| **Total U** | **0.067 → 6.7 %** |

The CPU is idle about 93 % of the time. U > 1 (over 100 %) would mean there is more work than time, and something would *have* to miss its deadline.

## 3. Rate-monotonic (RM) bound

**Rate-monotonic** is a textbook rule for choosing priorities: *the shorter the period, the higher the priority.* Liu & Layland (1973) proved that with RM priorities, n tasks always meet their deadlines if U ≤ n(2^(1/n) − 1).

For n = 5: 5 × (2^0.2 − 1) = **0.743**. Our U = 0.067 is far below it.

**But we did not use RM priorities.** RM would put **pill** (period 50) above **clock** (period 100). We deliberately made clock the top task because it is the most *important*, not the most frequent. If the clock runs late, a dose alarm runs late. The pill sensor being a few ms late doesn't matter. Choosing priorities by importance is common in real systems (it's called criticality), but it means the RM bound no longer proves anything. So we use a test that works for **any** priority order: response-time analysis.

## 4. Response-time analysis (RTA)

**Response time R** is the time from a task becoming ready (released) to finishing its job. The worst case is when every task is released at the same instant (the critical instant). Then a task has to wait for all higher-priority work first, and that work can come back again while it waits.

Formula, repeated until R stops changing:

    R = C + Σ over every higher-priority task j of  ⌈R / Tj⌉ × Cj

⌈x⌉ means round up. ⌈R / Tj⌉ counts how many times task j can start during our window R.

**clock (prio 5):** nothing is above it.
R = 1. **R = 1 ≤ D = 100 ✓**

**pill (prio 4):** clock is above it.
- R = 2 → 2 + ⌈2/100⌉·1 = 3
- R = 3 → 2 + ⌈3/100⌉·1 = 3 (stable)
- **R = 3 ≤ 50 ✓**

**motor (prio 3):** clock and pill are above it.
- R = 5 → 5 + ⌈5/100⌉·1 + ⌈5/50⌉·2 = 8
- R = 8 → 5 + 1 + 2 = 8 (stable)
- **R = 8 ≤ 500 ✓**

**alert (prio 2):** clock, pill and motor are above it.
- R = 10 → 10 + ⌈10/100⌉·1 + ⌈10/50⌉·2 + ⌈10/1000⌉·5 = 18
- R = 18 → 10 + 1 + 2 + 5 = 18 (stable)
- **R = 18 ≤ 1000 ✓**

**heartbeat (prio 1):** everything is above it.
- R = 2 → 2 + 1 + 2 + 5 + 10 = 20
- R = 20 → 2 + ⌈20/100⌉·1 + ⌈20/50⌉·2 + 5 + 10 = 20 (stable)
- **R = 20 ≤ 1000 ✓**

## 5. Check against the tool

```powershell
python tools/gantt.py docs/design/taskset.csv -o docs/timing/predicted.png --show 200
```

| Task | R by hand | R sim (tool) | R RTA (tool) |
|---|---|---|---|
| clock | 1 | 1 | 1 |
| pill | 3 | 3 | 3 |
| motor | 8 | 8 | 8 |
| alert | 18 | 18 | 18 |
| heartbeat | 20 | 20 | 20 |

All three match. Chart: [../timing/predicted.png](../timing/predicted.png).

## 6. Sanity check with Phase 1 (predicted vs measured)

The same method applied to the Phase 1 demo ([taskset-phase1.csv](taskset-phase1.csv)): A = prio 2, T 200, C 20; B = prio 1, T 500, C 120.

- U = 20/200 + 120/500 = 0.34
- R_A = 20
- R_B: R = 120 → 120 + ⌈120/200⌉·20 = 140 → 120 + ⌈140/200⌉·20 = 140. **R_B = 140 ms**

PulseView showed B's job taking **140 ms** when A interrupted it (about 970 to 1110 ms on the ruler). The prediction and the measurement agree. Chart: [../timing/predicted-phase1.png](../timing/predicted-phase1.png).

## 7. What this analysis ignores (Phase 4 checks these)

- **WCETs are guesses.** Real values come from the trace pins.
- **Tick granularity.** FreeRTOS on the ESP32 counts time in 1 ms ticks, so a task can wake up to about 1 ms "late".
- **Overheads.** The tick interrupt, context switches and the Serial driver all cost a little time.
- **Shared resources.** If a low-priority task holds the Serial mutex, a high-priority task that wants it has to wait. That's called **blocking**, and the formula above has no term for it. Phase 4's priority-inversion experiment shows what happens.
- **Core 0.** WiFi and system tasks run on the other core and don't take time from these tasks.
