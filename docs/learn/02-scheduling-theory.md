# 02 · Scheduling theory: predicting the timing before you build

In Phase 1 you *measured* timing: you ran the code and looked at PulseView. This phase does the opposite: **predict the timing on paper first**, then build. Real RTOS engineers work this way. For a pacemaker or an airbag you can't just "try it and see".

## The kitchen picture (same as Phase 1)

- The **CPU** is one cook. It can only do one thing at a time.
- **Tasks** are jobs, like "stir the pot" or "chop vegetables".
- The **scheduler** (FreeRTOS) is the kitchen manager. Its one rule: *the most important job that is waiting always gets the cook.*

For each job we write down four numbers:

| Word | Plain meaning | Kitchen example |
|---|---|---|
| **Period (T)** | how often the job comes back | "stir every 200 ms" |
| **Work time (C, or WCET)** | the longest the job can take, counting only the time the cook spends on it | "stirring takes 20 ms" |
| **Deadline (D)** | when it must be done, counted from when it became due | "before the next stir" |
| **Priority** | how important it is | stirring > chopping |

From these we can work out two things.

**1. Utilisation (U):** what share of the cook's time all the jobs need. Stirring 20 ms every 200 ms = 10 %, chopping 120 ms every 500 ms = 24 %, so U = 34 %. Over 100 % means "more work than time" and something *will* be late.

**2. Response time (R):** from the moment a job becomes due to the moment it's finished, *including the waiting*. Chopping is due at 0, but stirring is also due at 0 and is more important. So chopping waits 20 ms, chops 120 ms, and gets interrupted once more for 20 ms if a stir comes up in the middle. R = 140 ms. That's exactly the 140 ms pulse you saw in PulseView in Phase 1.

The response-time formula is just that sentence written as maths:

    R = my own work + (all the more-important work that can show up while I'm waiting)
    R = C + Σ ⌈R / Tj⌉ × Cj

You start with R = C and repeat until R stops changing. Every step is worked through in [../design/analysis.md](../design/analysis.md).

## Rate-monotonic: a textbook rule for priorities

**Rate-monotonic (RM)** means "jobs that come back more often get higher priority." There's a famous result (Liu & Layland, 1973): with RM priorities, if U stays under a limit (about 74 % for 5 tasks, about 69 % for many), every deadline is always met.

**We broke this rule on purpose.** The pill task runs more often (every 50 ms) than the clock (every 100 ms), so RM would rank pill higher. We put the **clock on top anyway**, because a late clock means a late dose alarm, and that's the one thing this device must never do. Ranking by importance is normal in real products. You then can't use the RM shortcut, so you check with the response-time formula instead. It works for any priority order.

## Preemption and priority inversion (two words you'll hear a lot)

- **Preemption:** the manager takes the cook away from a less important job because a more important one is due. You saw this in Phase 1.
- **Priority inversion:** the bad version. A less important job is holding something the important job needs (say, the only knife: in our code that's the Serial port mutex). The important job has to wait for the unimportant one. Worse, a *medium* job can keep the unimportant one from finishing, so the important job waits even longer. This famously happened on the Mars Pathfinder rover in 1997. FreeRTOS mutexes fight it with **priority inheritance**: while the low job holds the knife, it's temporarily treated as important. **Phase 4 makes this happen on purpose** so you can see it in PulseView.

## The tool: `tools/gantt.py`

It plays the role of the kitchen manager, 1 ms at a time, using the numbers in a CSV file. Then it draws a **Gantt chart**: one row per task and a coloured bar whenever that task has the CPU.

```powershell
python tools/gantt.py docs/design/taskset.csv -o docs/timing/predicted.png --show 200
python tools/gantt.py docs/design/taskset-phase1.csv -o docs/timing/predicted-phase1.png
```

It prints a table. **R sim** is what the simulation saw, **R RTA** is the formula, and they should always match. The script exits with code 1 if any deadline is missed.

### Reading the charts

- **[predicted-phase1.png](../timing/predicted-phase1.png):** Phase 1 drawn *before* running it. B's bar at 500 ms has a **gap at 600-620 ms**: that's A cutting in. In PulseView, B's pin stayed high through that gap, because the pin means "B is in the middle of its job", while the Gantt bar means "B has the CPU right now". Same story, two views.
- **[predicted.png](../timing/predicted.png):** the dispenser's five tasks in the worst moment, when everything is due at once at t = 0. They run in priority order: clock, pill, motor, alert, heartbeat. Heartbeat, the least important, finishes last at 20 ms, well inside its 1000 ms deadline. The CPU is idle about 93 % of the time.

## Experiments (edit the CSV and re-run; each takes a minute)

1. **Overload the CPU.** In `taskset-phase1.csv`, change taskB's `wcet_ms` from 120 to 450. U becomes 100 % (10 % for A + 90 % for B). Run the tool: B finishes at 510 ms, past its 500 ms deadline. The table says DEADLINE MISS and the chart shows a red ✕. (At 400, U is 90 % and B still just makes it, finishing at 460. Try it.) Put it back afterwards.
2. **Swap priorities.** Give taskB priority 3, which puts it above A. Now A has to wait up to 120 ms behind B, and its response time jumps from 20 to 140. Nothing misses yet, but the "important" job is now the slow one. That's why priority choice matters.
3. **A slow alert.** In `taskset.csv`, set alert's `wcet_ms` to 900 (as if printing were very slow). Heartbeat's R jumps from 20 to 957 ms, only just inside its deadline, but clock and pill **don't change at all** (still 1 and 3 ms). Lower-priority work can't slow down higher-priority work. That's the main promise of an RTOS, and the reason the dose alarm is safe.

## Self-check

1. Why do we assume every task becomes due at the same instant (t = 0)?
2. The motor needs about 45 ms to turn the tray, but its C is only 5 ms. Why?
3. Clock has a longer period than pill but a higher priority. What do we lose by doing that, and what do we use instead?
4. In experiment 3, why don't clock and pill get any slower?

## Further reading

- **SimSo** and **Cheddar** are research tools that do what `gantt.py` does, with many more scheduling policies. They're good to know by name.
- Liu & Layland, "Scheduling Algorithms for Multiprogramming in a Hard-Real-Time Environment" (1973): the original RM paper.
- FreeRTOS docs, "Mutexes" (priority inheritance).
