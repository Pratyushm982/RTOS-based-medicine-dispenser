# 04 · Measuring and breaking things

Results and charts: [../timing/comparison.md](../timing/comparison.md). Tools: [tools/capture.py](../../tools/capture.py), [tools/vcd_report.py](../../tools/vcd_report.py).

## The kitchen, filmed

In Phase 2 we *planned* the kitchen on paper. Now we put a camera in it. Each job raises a little flag (its trace pin) while it's busy, and the logic analyzer films all the flags at once. `vcd_report.py` then measures every flag-up period with a ruler.

Three words you'll use a lot:

| Word | Plain meaning | Our number |
|---|---|---|
| **Latency** | how long from "it's time" to "it happened" | dose minute → alarm on: **71.7 ms** |
| **Jitter** | how much a regular thing wobbles | clock every 100 ms, wobble **< 0.1 ms** |
| **WCET** (worst-case execution time) | the longest one job ever took | pill 11.6 ms, alert 22.7 ms |

## What the camera showed (normal firmware)

- **The guesses were partly wrong.** The pill and alert jobs took 5× and 2× longer than guessed. The reason is **printing**. Sending text out of the serial port is slow compared with everything else. Real engineers know logging is expensive; now you've measured it.
- **The plan still holds.** With the real numbers, every job still meets its deadline. That's what measuring is for: confirming the plan with evidence instead of hope.

## Breaking the kitchen on purpose

Each experiment changes one rule and films what happens.

### 1. The motor that won't let go (`exp_busy_motor`)

**Normal:** between steps, the motor says "wake me in 5 ms" and steps aside. The cook is free for others.
**Broken:** the motor stands at the lazy Susan *staring at the clock* between steps (busy-waiting). The cook is stuck there for 560 ms.

**What we saw:** the motor bar is solid for 560 ms. The **clock still ran exactly every 100 ms**, because it's more important, so the manager pulled the cook away. But every *less* important job (alert, heartbeat, idle) got nothing for half a second.

**Lesson:** never wait by spinning. Wait by blocking (`vTaskDelay`, a queue, an event). Priorities protect the jobs *above* you, not the ones below.

### 2. The wrong boss (`exp_bad_priorities`)

Someone gives a big "print a report" job (600 ms of work) **priority 6, above the clock**.

**What we saw:** the clock went **silent for 700 ms**. The 08:00 dose fired **≈ 200 ms late** and the alarm sounded **≈ 284 ms** after dose time, instead of 72 ms. Then the clock ran **6 times in a row within 0.2 ms**, catching up on the runs it missed (`vTaskDelayUntil` does that).

**Lesson:** one wrong priority number breaks the device's main promise. Priority should mean *how bad it is if this is late*. A late report is harmless; a late dose alarm isn't.

### 3. Priority inversion: the famous one (`exp_inversion`)

The setup, as a kitchen:
- The **pill** job (important) and the **heartbeat** job (unimportant) share one tool, the "sensor bus". Think of it as the only knife.
- The heartbeat grabs the knife for a 30 ms job.
- The pill job needs the knife, so it waits. That's fair, it only takes 30 ms.
- **But** a medium-importance "hog" job wakes up and wants the cook for 200 ms. It's more important than the heartbeat, so the manager gives it the cook. **The heartbeat can't finish, so it can't put the knife down. So the important pill job waits for the hog job, which doesn't even use the knife.**

**What we saw:** the pill job stuck for **208.6 ms**, every second, against a 50 ms deadline. In [exp-inversion.png](../timing/exp-inversion.png) you can see the pill bar stretched across the whole hog bar.

The same bug happened on **NASA's Mars Pathfinder rover in 1997**: it kept rebooting on Mars until engineers sent a fix.

### 4. The fix: priority inheritance (`exp_inversion_fix`)

Same kitchen, but the knife is now guarded by a **mutex** instead of a plain semaphore. A FreeRTOS mutex has one extra rule: **whoever holds the knife is temporarily promoted to the rank of the most important job waiting for it.** So the heartbeat, holding the knife, briefly outranks the hog, finishes its 30 ms, puts the knife down, and drops back to its normal rank.

**What we saw:** the pill job waited only **18.6 ms**, the rest of the heartbeat's 30 ms knife time. The hog still ran its 200 ms, just a little later. Compare [exp-inversion-fix.png](../timing/exp-inversion-fix.png) with the broken one.

**Lesson:** use a **mutex** (not a binary semaphore) to protect anything shared between tasks of different priorities. Our Serial port already uses one (`m_serial`).

## Re-run any of it yourself

```powershell
python tools/capture.py exp_inversion
```
Then Wokwi: Start Simulator, wait about 12 s, stop.
```powershell
python tools/vcd_report.py captures/exp_inversion.vcd
```
```powershell
python tools/vcd_report.py captures/exp_inversion.vcd -o my-chart.png --from 4490 --to 4770
```
Afterwards, to go back to the normal firmware:
```powershell
python tools/capture.py reset
```

You can also open any `captures/*.vcd` in **PulseView** (File → Import Value Change Dump) and measure with its cursors.

## Self-check

1. Why didn't the busy motor make the clock late, but the report task did?
2. In the inversion experiment, the hog never touches the bus. How does it still delay the pill task?
3. What exactly does a mutex do that a binary semaphore doesn't?
4. Why is 18.6 ms in the fixed version allowed, but 208.6 ms isn't? (Hint: the blocking term B in comparison.md.)
5. Printing made two jobs much slower than guessed. Name one way to make logging cheaper for the high-priority tasks. (Idea: let a low-priority logger task do the printing from a queue.)
