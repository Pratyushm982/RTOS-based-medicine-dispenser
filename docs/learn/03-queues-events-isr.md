# 03 · Queues, event groups and interrupts: how tasks talk

Code: [src/ipc.h](../../src/ipc.h), [src/tasks/](../../src/tasks/), [src/main.cpp](../../src/main.cpp). Circuit: [../wiring.md](../wiring.md). Design: [../design/architecture.md](../design/architecture.md).

## The kitchen, now with five cooks' jobs

There's still **one cook** (CPU core 1) and **one manager** (FreeRTOS). Now there are five jobs, and they need to pass information to each other:

| Job (task) | Importance | In the kitchen | In the dispenser |
|---|---|---|---|
| clock | 5 | the timer on the wall | "is it 08:00? then a dose is due" |
| pill | 4 | the waiter at the table | sounds the alarm, watches if the pills get taken |
| motor | 3 | the person turning the lazy Susan | turns the tray to the right compartment |
| alert | 2 | the one who phones home | prints "ALERT: dose missed", blinks the red LED |
| heartbeat | 1 | the one who says "still open!" every so often | answers the `stack` command, prints ALIVE |

**The big rule: jobs never reach into each other's notebooks.** Nobody reads another task's variables. They pass messages through four kinds of "kitchen equipment" that FreeRTOS provides:

### 1. Queue = the order-ticket rail

The clock writes a ticket ("dose MON_AM is due") and puts it on the rail (`q_pill`). The pill task takes tickets off the rail in order.

- **Nothing gets lost:** if two tickets arrive before anyone looks, both wait on the rail (up to 4 for `q_pill`).
- **The waiting is free:** the pill task says "wake me when a ticket comes" (`xQueueReceive(..., portMAX_DELAY)`). While it waits it uses **0 % CPU**. It isn't checking again and again; the manager simply doesn't give it the cook.
- **A copy is passed:** the message (`DoseEvent`) is copied into the queue, so the sender can't change it afterwards by accident.

We have three rails: `q_pill` (clock → pill), `q_motor` (pill → motor), `q_alert` (pill → alert).

### 2. Event group = a board of signal lights

A set of on/off lights that tasks can switch on and wait for.
- **`EVT_TRAY_READY`:** the motor switches it on when the tray is in place. The pill task waits for that light (`xEventGroupWaitBits`), then starts the alarm. That's why `ALARM_ON` always comes *after* `TRAY_AT`: there's no point calling the patient before the pills are under the opening.
- **`EVT_DOSE_OPEN`:** the clock switches it on when it fires a dose, and the pill task switches it off when the dose closes. The clock looks at it to decide whether it may fast-forward the fake time.

A queue carries **things** (which dose, when). An event group carries **facts** ("the tray is ready").

### 3. Task notification = a doorbell (from an interrupt)

When you press the yellow **Silence** button, the ESP32 hardware interrupts whatever it's doing and runs a tiny function, the **ISR** (interrupt service routine), `onButton()` in `pill_task.cpp`.

The ISR is like someone **tapping the cook on the shoulder**. It must be *very* short: it can't print, it can't wait, and it can't take the Serial mutex. So it only **rings the pill task's doorbell** (`vTaskNotifyGiveFromISR`) and leaves. The pill task notices the doorbell on its next 50 ms check, turns the buzzer off and prints `BUZZER_SILENCED`.

Why keep ISRs short? While an ISR runs, *no task runs*, not even the clock. A slow ISR would make the dose alarm late. That breaks the main promise of the whole project.

A task notification is the lightest way to say "something happened" to one specific task. It's lighter than a queue or an event group.

### 4. Mutex = the one microphone (the Serial port)

Every task prints, but only one can talk at a time, or the lines get mixed up. `logEvent()` grabs the **mutex** `m_serial`, prints a line and gives it back. A FreeRTOS mutex has a safety feature called **priority inheritance**: if the unimportant heartbeat is holding the microphone and the important clock wants it, the heartbeat is temporarily treated as important so it finishes quickly. Phase 4 shows what happens *without* this protection (priority inversion).

## The fake fast clock

Waiting 12 real hours for the next dose would be silly. So:
- **1 simulated minute = 1 real second.** The 30-minute "missed" window becomes 30 real seconds.
- The clock starts at **Mon 07:57**, so the first dose (MON_AM, 08:00) comes 3 seconds after boot.
- **Fast-forward:** when no dose is open and the next one is far away, the clock jumps to 3 minutes before it (`FAST_FORWARD to=Mon_19:57`). This is the "speed up time" trick from the brief.

## Run the demo (about 2 minutes)

1. `pio run -e esp32`, then in VS Code **Ctrl+Shift+P → Wokwi: Start Simulator**.
2. **Dose 1 (MON_AM): take it.** About 3 s after boot:
   - `DOSE_FIRE slot=0 name=MON_AM` (clock)
   - `DOSE_OPEN` (pill) → the tray turns → `TRAY_AT slot=0 steps=14` (motor)
   - `ALARM_ON ... latency_ms=…` (pill). The green LED lights and the buzzer beeps.
   - Press the yellow button → `BUZZER_SILENCED` (the green LED stays on, because the dose is still open).
   - Slide the switch **RIGHT** (empty). After 1 s: `DOSE_TAKEN`, LED off.
3. **Slide the switch back LEFT** ("refill"). The clock prints `FAST_FORWARD to=Mon_19:57`.
4. **Dose 2 (MON_PM): forget it.** 3 s later, MON_PM fires and the tray turns. Don't touch anything. After 30 s: `DOSE_MISSED ... reason=window_over`, then the `ALERT:` block, and the red LED blinks.
5. Type `stack` in the serial monitor and press Enter. You'll see each task's free stack (it should be well above 0).

## Experiments

In [include/config.h](../../include/config.h), uncomment ONE line at the top, rebuild, run, then comment it again.

### A. `EXP_DOUBLE_DOSE`: two tickets at once (the queue keeps both)
The clock fires MON_AM **and** MON_PM in the same instant. Watch:
- both `DOSE_FIRE` lines;
- the pill task opens MON_AM, then on its first check finds a second ticket on the rail → `DOSE_MISSED slot=0 reason=next_dose_due` and an ALERT (that's **rule D9**: the old dose is closed and reported *before* the tray moves on);
- then MON_PM opens and the tray turns to slot 1.

Nothing was lost, because the queue held both tickets.

### B. `EXP_GLOBAL_FLAG`: a shared variable instead of a queue (a dose disappears)
Same two doses, but the clock writes the dose number into **one shared variable**, and the pill task looks at it every 50 ms. The second write simply **overwrites** the first. You see two `DOSE_FIRE` lines, but only **MON_PM** ever opens. **MON_AM vanished without any error message.** For a medicine dispenser, that's a patient who was never reminded and a family that was never told.

This is a **race condition**: the result depends on who gets there first. A queue makes it impossible by design. This is why the project rule is "no shared globals between tasks".

## Self-check

1. Why does `ALARM_ON` wait for `EVT_TRAY_READY` instead of sounding at `DOSE_FIRE`?
2. Why does the button ISR not turn the buzzer off itself?
3. In experiment B, why doesn't any error appear even though a dose was lost?
4. The clock sets `EVT_DOSE_OPEN` *before* putting the ticket on the rail. What could go wrong if it did it after? (Hint: fast-forward.)
5. Why does the pill task, and not the clock, tell the motor to move? (See decision D20 in [../design/architecture.md](../design/architecture.md).)
