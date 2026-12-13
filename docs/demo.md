# Demo: a taken dose and a missed dose (about 2 minutes)

This walks through the whole remind → rotate → verify → alert loop in the Wokwi simulator. The expected serial output below was recorded from a real run; your `t=` numbers may differ by a few milliseconds.

## Before you start

- VS Code with the **PlatformIO IDE** and **Wokwi Simulator** extensions, and a free Wokwi licence (Ctrl+Shift+P → *Wokwi: Request a new License*).
- Make sure Wokwi runs the normal firmware (this undoes any experiment selection):

```powershell
python tools/capture.py reset
```
```powershell
pio run -e esp32
```

Then press Ctrl+Shift+P → **Wokwi: Start Simulator**.

Time runs fast: **1 simulated minute = 1 real second**. The clock starts at Monday 07:57.

## 1. Boot

```
Medicine dispenser prototype. tick = 1000 Hz, 1 sim minute = 1000 ms
Pill sensor reads FULL. Slide LEFT = pills in, RIGHT = taken. Type 'help'.
```

The slide switch must be **LEFT** (pills in the compartment).

## 2. Monday 08:00: the dose fires (about 3.5 s after boot)

```
[t=3508] [clock] DOSE_FIRE slot=0 name=MON_AM at=Mon_08:00 lag_ms=0
[t=3508] [pill] DOSE_OPEN slot=0 name=MON_AM
[t=3578] [motor] TRAY_AT slot=0 name=MON_AM steps=14
[t=3579] [pill] ALARM_ON slot=0 name=MON_AM latency_ms=72
```

**Watch:** the stepper turns 14 steps (one compartment), then the green **Dose now** LED lights and the buzzer beeps.

## 3. Silence the buzzer

Press the yellow **Silence** button.

```
[t=6228] [pill] BUZZER_SILENCED slot=0 (dose still open)
```

The beeping stops. The green LED stays on, because the dose hasn't been taken yet.

## 4. Take the pills

Slide the switch **RIGHT** (compartment empty). After 1 second of "empty":

```
[t=10028] [pill] DOSE_TAKEN slot=0 name=MON_AM after_ms=6450
[t=10108] [clock] FAST_FORWARD to=Mon_19:57 (next dose in 3 sim min)
```

The green LED turns off. Nothing else is due today, so the clock skips ahead to 3 minutes before the evening dose.

**Now slide the switch back LEFT** ("refill the next compartment").

## 5. Monday 20:00: forget the dose

```
[t=12508] [clock] DOSE_FIRE slot=1 name=MON_PM at=Mon_20:00 lag_ms=0
[t=12508] [pill] DOSE_OPEN slot=1 name=MON_PM
[t=12578] [motor] TRAY_AT slot=1 name=MON_PM steps=14
[t=12579] [pill] ALARM_ON slot=1 name=MON_PM latency_ms=72
```

Don't touch anything. After the 30-minute window (30 real seconds):

```
[t=42578] [pill] DOSE_MISSED slot=1 name=MON_PM reason=window_over
[t=42579] [alert] ==============================================
[t=42580] [alert] ALERT: MON_PM dose missed (due Mon_20:00, reason=window_over)
[t=42591] [alert] (Stage B sends this to the family's phone)
[t=42601] [alert] ==============================================
[t=42608] [clock] FAST_FORWARD to=Tue_07:57 (next dose in 3 sim min)
```

The red **Alert** LED blinks six times and then stays on. Three seconds later, Tuesday morning's dose starts on its own.

If you forgot to slide the switch back LEFT in step 4, you'll see `SENSOR_READS_EMPTY hint=slide_switch_LEFT_to_load_pills`. The device noticed the compartment already looked empty.

## Extras

- Type `stack` and press Enter in the serial monitor to see each task's free stack.
- Every 10 s the lowest-priority task prints `ALIVE ...`, which shows it still gets its turn.
- Stop the simulator, then open `wokwi.vcd` in PulseView (File → Import Value Change Dump) to see the timing diagram, or run:

```powershell
python tools/vcd_report.py wokwi.vcd --latency clock:alarm
```

- To re-run the RTOS experiments (priority inversion and others), see [learn/04](learn/04-measuring-and-breaking-things.md).

## Resume bullet suggestions (edit to taste)

- Built a real-time medicine dispenser on **ESP32 + FreeRTOS** with 5 prioritized tasks communicating via **queues, event groups, task notifications and mutexes**. It was simulated end-to-end in Wokwi (stepper tray, pill sensor, buzzer, alerts).
- Did **schedulability analysis** (utilisation, rate-monotonic bound, response-time analysis) and wrote a Python fixed-priority scheduler simulator. **Validated it against logic-analyzer traces**: dose alarm latency 72 ms against a 1 s requirement, clock jitter < 0.1 ms.
- Reproduced and fixed **priority inversion** on purpose, measuring a high-priority task's blocking drop from **208.6 ms to 18.6 ms** with mutex priority inheritance. Also demonstrated starvation from busy-waiting and from mis-assigned priorities with timing diagrams.
