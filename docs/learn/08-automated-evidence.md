# 08 · Automated evidence

Code: [sim/scenarios/](../../sim/scenarios/), [tools/run_scenarios.py](../../tools/run_scenarios.py), [tools/stress_report.py](../../tools/stress_report.py). Result: [../timing/stress-report.md](../timing/stress-report.md).

Up to Phase 8, "it works" meant *I clicked around in Wokwi and it looked right*. That is a demo, not evidence. Evidence is a check anyone can rerun with one command that **fails loudly** if something breaks.

## 1. A robot customer

`wokwi-cli` runs the same simulation without a window. A **scenario** file is a script for a robot customer: wait for this line, type that, press the Silence button, wait for that line. If an expected line never shows up, the run fails.

```powershell
python tools/run_scenarios.py      # builds, runs all 6, exit code 0 only if all pass
python tools/stress_report.py      # turns the logs into docs/timing/stress-report.md
```

Six scenarios: dose taken, dose missed + alert, reboot in the middle of a dose, WiFi down during a miss, a schedule change from the phone, and a stress run. Some checks don't fit a script, so the runner does them afterwards: is the alert *really* on ntfy.sh, is the resumed window the right length, did the phone get its reply?

## 2. The stress test

Scenario 06 makes the kitchen as busy as possible: the screen task redraws 50 times a second and burns 15 ms each time (`stress on`), the network task polls 4 times a second, and WiFi is switched off and on between doses. Six doses must still be on time.

| Measured (logic analyzer + serial log) | Result |
|---|---|
| Screen task share of core 1 | **91 %** busy |
| Worst alarm latency (dose minute → buzzer on) | **198 ms** (target ≤ 1000 ms) |
| Clock task period over 300 periods | 99.2-100.1 ms (target 100 ms) |

The screen hogs the CPU, but at the **lowest** priority. The moment the clock (prio 5) or pill (prio 4) task wakes, the manager hands it the cook. That is exactly the claim of note 02, now measured under load.

## 3. What the robot caught that clicking didn't

- A **watchdog reset** from the network task (note 07).
- **HTTPS too slow** in the simulator (note 07).
- The reboot check's numbers looked wrong. They weren't: Wokwi's RTC follows the PC clock (note 06). The check now uses the RTC readings: 13171 ms measured vs 13175 ms expected.
- Two bugs in my own scripts: releasing the button before the firmware saw it, and expecting the clock, motor and pill tasks to restore in a fixed order. They run in parallel, so their order isn't fixed. That is a small RTOS lesson in itself.

**Lesson:** a timing promise ("never more than 1 s late") is only worth something with a measurement behind it, taken under the worst load you can make, by a script that anyone can rerun.
