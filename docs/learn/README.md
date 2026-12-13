# Learn notes

Each phase of the prototype came with a short note in plain language, plus an experiment you can run. Read them in order: each builds on the one before. The running picture in all of them is **one cook (the CPU), several jobs (tasks) and a kitchen manager (the FreeRTOS scheduler)**.

| Note | What it teaches | Experiment (one line) |
|---|---|---|
| [01 · Tasks and the scheduler](01-tasks-and-the-scheduler.md) | tasks, priorities, ticks, `vTaskDelayUntil`, preemption | Make task A busy-wait (`EXP_GREEDY_A` in [code/01-two-tasks.cpp](code/01-two-tasks.cpp)) and watch task B **starve**. |
| [02 · Scheduling theory](02-scheduling-theory.md) | period, WCET, deadline, utilisation, rate-monotonic, response-time analysis, Gantt charts | Edit [taskset.csv](../design/taskset.csv) and re-run `tools/gantt.py`: overload the CPU, swap priorities, slow the alert down. |
| [03 · Queues, events and interrupts](03-queues-events-isr.md) | queues, event groups, ISR → task notification, mutex, fake fast clock | `exp_double_dose`: the queue keeps both doses (rule D9). `exp_global_flag`: a shared variable **loses a dose**. |
| [04 · Measuring and breaking things](04-measuring-and-breaking-things.md) | latency, jitter, measured WCET, priority inversion and inheritance | `exp_busy_motor` (CPU hog), `exp_bad_priorities` (clock 200 ms late), `exp_inversion` (pill waits 208.6 ms) vs `exp_inversion_fix` (18.6 ms). |

Run any experiment with `python tools/capture.py <name>`, then Wokwi: Start Simulator, stop, and `python tools/vcd_report.py captures/<name>.vcd`. Go back to normal with `python tools/capture.py reset`.

Results with charts: [../timing/comparison.md](../timing/comparison.md).
