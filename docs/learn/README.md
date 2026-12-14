# Learn notes

Each phase of the prototype came with a short note in plain language, plus an experiment you can run. Read them in order: each builds on the one before. The running picture in all of them is **one cook (the CPU), several jobs (tasks) and a kitchen manager (the FreeRTOS scheduler)**.

| Note | What it teaches | Experiment (one line) |
|---|---|---|
| [01 · Tasks and the scheduler](01-tasks-and-the-scheduler.md) | tasks, priorities, ticks, `vTaskDelayUntil`, preemption | Make task A busy-wait (`EXP_GREEDY_A` in [code/01-two-tasks.cpp](code/01-two-tasks.cpp)) and watch task B **starve**. |
| [02 · Scheduling theory](02-scheduling-theory.md) | period, WCET, deadline, utilisation, rate-monotonic, response-time analysis, Gantt charts | Edit [taskset.csv](../design/taskset.csv) and re-run `tools/gantt.py`: overload the CPU, swap priorities, slow the alert down. |
| [03 · Queues, events and interrupts](03-queues-events-isr.md) | queues, event groups, ISR → task notification, mutex, fake fast clock | `exp_double_dose`: the queue keeps both doses (rule D9). `exp_global_flag`: a shared variable **loses a dose**. |
| [04 · Measuring and breaking things](04-measuring-and-breaking-things.md) | latency, jitter, measured WCET, priority inversion and inheritance | `exp_busy_motor` (CPU hog), `exp_bad_priorities` (clock 200 ms late), `exp_inversion` (pill waits 208.6 ms) vs `exp_inversion_fix` (18.6 ms). |
| [05 · Testing the logic without the chip](05-testing-without-the-chip.md) | pure-logic core, `IClock` / `FakeClock`, host unit tests (`pio test -e native`) | Remove the clock's catch-up: 4 of 10 clock tests fail, including "a late tick never skips a dose". |
| [06 · Sharing a bus and surviving reboots](06-sharing-a-bus-and-surviving-reboots.md) | I²C mutex, mailboxes (`xQueueOverwrite`/`xQueuePeek`), NVS persistence, resuming a dose | `reboot` mid-dose: the window keeps its end time (13171 ms left vs 13175 expected). |
| [07 · WiFi without blocking the dose](07-wifi-without-blocking.md) | net task on core 0, queue hand-off, outbox with backoff, task watchdog | `wifi off` during a miss: alert queued, delivered on `wifi on`; alarm stays on time. |
| [08 · Automated evidence](08-automated-evidence.md) | wokwi-cli scenarios, stress test, timing report | 6 scenarios pass; worst alarm latency under 91 % CPU load: 198 ms. |

Run any experiment with `python tools/capture.py <name>`, then Wokwi: Start Simulator, stop, and `python tools/vcd_report.py captures/<name>.vcd`. Go back to normal with `python tools/capture.py reset`.

Results with charts: [../timing/comparison.md](../timing/comparison.md).
