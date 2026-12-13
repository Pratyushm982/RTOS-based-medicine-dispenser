# 01: Tasks and the scheduler

Code: [code/01-two-tasks.cpp](code/01-two-tasks.cpp). Since Phase 3, `src/main.cpp` runs the dispenser instead. To re-run this demo, temporarily copy this file over `src/main.cpp` (and restore it afterwards). The demo's LEDs and trace pins (25/26, 16/17) still exist in the Phase 3 circuit.

## The idea in one paragraph

A normal Arduino program is one loop doing one thing after another. FreeRTOS lets you split the program into **tasks**: small independent programs, each with its own `for(;;)` loop and its own stack. The **scheduler** decides which task uses the CPU. The rule is simple: **the highest-priority task that is ready to run always runs.** If two ready tasks have the same priority, they take turns every tick.

## Words you'll see

| Word | Meaning here |
|---|---|
| **Task** | A function with an endless loop, started with `xTaskCreatePinnedToCore()`. Ours: `taskA`, `taskB`. |
| **Priority** | A number. Bigger = more important. Task A = 2, task B = 1. |
| **Tick** | A timer interrupt that fires 1000 times a second here (`configTICK_RATE_HZ`). On each tick the scheduler checks whether a different task should run. |
| **Ready / Running / Blocked** | A task is *Running* (on the CPU), *Ready* (wants the CPU), or *Blocked* (sleeping or waiting for something; uses no CPU). |
| **`vTaskDelayUntil()`** | "Block me until exactly N ms after my last wake-up." This is how a periodic task gives the CPU away. Unlike `vTaskDelay()`, it does not drift when the work takes longer. |
| **Preemption** | When a higher-priority task becomes ready, the scheduler pauses the running lower-priority task *immediately* and switches. |
| **Idle task** | A task FreeRTOS creates at priority 0. It runs when nothing else wants the CPU. |
| **Core pinning** | The ESP32 has two cores. We pin both tasks to core 1 so they compete for the same CPU, which makes scheduling easy to see. |
| **Mutex** | A lock. `serialMutex` lets only one task print at a time. |

Fun fact: Arduino's `setup()` and `loop()` themselves run inside a FreeRTOS task called `loopTask`. Our `loop()` deletes that task because we don't need it.

## What the program does

```
Task A  prio 2  every 200 ms  ~20 ms of work   LED green, TRACE pin GPIO16 → analyzer D0 "taskA"
Task B  prio 1  every 500 ms  ~120 ms of work  LED blue,  TRACE pin GPIO17 → analyzer D1 "taskB"
```

Each task sets its trace pin HIGH when its job starts and LOW just before it blocks. "Work" is a busy loop (`busyWork`) standing in for real computation.

## How to run it and see the timing diagram

1. `pio run -e esp32`
2. In VS Code, open the Command Palette (**Ctrl+Shift+P**, or F1 while VS Code is focused) → **Wokwi: Start Simulator**. Watch the serial monitor: `[A] tick` lines about 200 ms apart, `[B]` lines about 500 ms apart.
3. Let it run 3-5 seconds, then stop the simulator. Wokwi writes `wokwi.vcd` in the project folder.
4. Open `wokwi.vcd` in **PulseView** (File → Import Value Change Dump). You see two rows, `taskA` and `taskB`.

## What to look for in the diagram

The times below count from when the tasks start, not from 0 on PulseView's ruler. The ESP32 spends roughly the first 0.45-0.5 s booting, so in PulseView the first pulse appears at about +470 ms, and every time below is shifted by that amount. Use the zoom-to-fit button to see a few seconds at once. Both rows look "high" during that boot time: that's just the pins before `setup()` sets them up and drives them LOW. Ignore everything before the first A pulse.

- `taskA` pulses: ~20 ms high, every 200 ms.
- `taskB` pulses every 500 ms, but they come in two shapes.
- **At 0, 1000, 2000 ms** both tasks want to start at the same moment. A has the higher priority, so A runs first (0-20 ms) and B starts ~20 ms late (20-140 ms).
- **At 500, 1500, 2500 ms** B starts on time (500 ms), but A wakes up at 600 ms while B is still working. **A preempts B**: B is paused for ~20 ms while A runs. B's trace pin stays high during that pause (B is still "inside its job", just not on the CPU), so this B pulse is ~140 ms instead of ~120 ms (500-640 ms), with A's pulse sitting inside it.
- That extra time is B's **response time** growing because of a higher-priority task: the key idea of Phase 2.

Limitation: a trace pin shows "inside my job", not "on the CPU right now". The Stage B add-on (Percepio View) shows every context switch.

## Experiment: starvation

1. In `platformio.ini`, add `-DEXP_GREEDY_A` under `build_flags`.
2. Build and run again.
3. Result: task A never calls `vTaskDelayUntil`, so it never blocks. It is always ready and has the higher priority, so **task B never runs again**: no `[B]` lines, blue LED frozen, `taskB` flat in the diagram. That is **starvation**.
4. Remove the flag afterwards.

The lesson: in an RTOS, a high-priority task *must* block (wait, sleep) regularly. In the dispenser, the clock task is top priority precisely because it does very little and sleeps most of the time.

(On core 0 a starved idle task would trigger the watchdog and reset the chip. On core 1 the Arduino core doesn't watch the idle task by default, so here the chip just keeps running with B starved.)

## Questions to check yourself

1. If both tasks had priority 1, what would change in the diagram?
2. Why does `vTaskDelayUntil` keep task A at exactly 200 ms, while `vTaskDelay(200)` would make it ~220 ms?
3. What would happen if task B had priority 3?
