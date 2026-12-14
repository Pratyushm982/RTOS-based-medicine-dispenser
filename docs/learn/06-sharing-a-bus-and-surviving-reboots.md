# 06 · Sharing a bus, a screen, and surviving reboots

Code: [lib/drivers/](../../lib/drivers/), [src/tasks/ui_task.cpp](../../src/tasks/ui_task.cpp), [src/tasks/pill_task.cpp](../../src/tasks/pill_task.cpp). Parts: [../wiring.md](../wiring.md).

Phase 7 adds three real-device things: a **real-time clock chip**, a **screen** with a page button, and **memory that survives a reboot**. Each one brings a new RTOS idea.

## 1. One corridor, two users: the I²C bus and its mutex

The clock chip (RTC) and the screen (OLED) hang on the **same two wires** (I²C). Think of a narrow corridor to the storeroom: only one person can walk it at a time, or they collide and both drop what they carry. Here that would mean garbage on the wires.

So the bus gets a **mutex** (`m_i2c`), a key on a hook: take it, use the corridor, hang it back. FreeRTOS mutexes have **priority inheritance** (note 04): if the important clock task ever waits for the key while the unimportant screen task holds it, the screen task is temporarily promoted so it hurries up.

Better still is to *not need the corridor on the important path at all*:

- **The RTC is read once, at boot.** We wait for its seconds to tick over (so we know the exact millisecond), then count from there with the ESP32's own microsecond timer. The clock task never touches I²C again (decision D26).
- **The screen draws in RAM first** (no bus), and only holds the key for the transfer itself. Wokwi's I²C is fast, but on real hardware this ~1 KB transfer at 400 kHz takes about 25 ms. That's 25 ms the bus is busy, not 25 ms the CPU is busy: the transfer waits on hardware.

## 2. Notice boards: mailboxes instead of shared variables

The screen needs to know "what time is it, what's next, is a dose open?". That's owned by the clock and pill tasks. Letting the screen read their variables would be the shared-global mistake from note 03.

Instead each owner pins a note on a **notice board**: a queue of length 1 written with `xQueueOverwrite` (always replaces the old note, never waits) and read with `xQueuePeek` (looks without taking it down). This is the FreeRTOS **mailbox** pattern:

| Writer | Mailbox | What's on the note | Reader |
|---|---|---|---|
| clock (every 100 ms) | `mb_clock` | minute, schedule, next slot | ui |
| pill (every 50 ms while open) | `mb_dose` | open dose, seconds left, silenced, last outcome | ui |

Queues (like `q_pill`) are for **events**: every one counts, none may be lost. Mailboxes are for **state**: only the latest matters.

## 3. The screen is the least important job

The UI task runs at **priority 1**, every 200 ms. If the CPU is busy, the screen updates a little late, and nobody is harmed. A late *dose* would harm someone. That's the whole point of priorities: you choose in advance what gets sacrificed under load.

## 4. Surviving a reboot

Power blips happen. Before Phase 7, a reboot in the middle of a dose forgot the dose entirely. Now three small records live in **flash (NVS)**:

| Record | Saved when | Used at boot for |
|---|---|---|
| clock state (time anchor, last checked minute, schedule) | a dose fires, fast-forward, schedule change | carrying on at the same simulated time |
| dose snapshot (slot, alarm start, silenced, "was full") | dose opens, silenced, ends | resuming the open dose |
| tray position | after every move | knowing where the tray is (no home switch) |

They're saved **only when something changes**, never every second, because flash wears out after ~100,000 writes per cell.

At boot:
1. `setup()` sees an open dose in flash and sets `EVT_DOSE_OPEN` **before** any task runs, so the clock can't fast-forward past it.
2. The pill task logs `DOSE_RESUMED remaining_ms=...`. The window end is the **same** as before the reboot: the 30 minutes don't restart. The alarm resumes (unless it was silenced).
3. If doses fell due while the device was off, the clock fires them late (`late_min=`). If they're older than the 30-min window it sends an alert: `reason=missed_while_off`.

## Experiment

1. Start the sim and let MON_AM fire. Don't take the pills.
2. About 10 s into the alarm, type `reboot` in the serial monitor.
3. Watch for `CLOCK_RESTORED`, `TRAY_RESTORED` and `DOSE_RESUMED slot=0 ... remaining_ms=`: less than 20000, never 30000. The screen comes back showing the same countdown.
4. Try it again after pressing **Silence**: the dose resumes **silent** (`silenced=1`).

### What the automated run found (Phase 9, scenario 03)

The first automated check expected `remaining_ms` ≈ 22 s and got **3-8 s**. Was the window being cut short? No. The two `BOOT` lines showed the RTC had moved **25 s** while only **~12 s** of simulated time had passed. Wokwi's DS1307 follows the **PC's wall clock**, but the simulated ESP32 runs about 2-3× slower than real time. So after the reboot the dispenser trusts the clock chip (correct: on a real device the chip *is* the truth) and more of the window has gone.

The check now works it out from the two RTC readings: expected remaining = 30 s − (RTC time at resume − RTC time at alarm). Result: **13171 ms measured vs 13175 ms expected**, 4 ms apart. On real hardware both clocks run at the same speed, so this gap doesn't exist there.

Also seen: after `ESP.restart()` Wokwi shows a second reset (`TG1WDT_SYS_RESET`) before booting. It costs ~2 s of boot time, and the firmware recovers normally.

**Lesson:** a real-time system isn't only about *when* things run. It also has to keep its promises across power cuts. Save the *decisions* (when the alarm started), not the *counters* (how many 50 ms ticks have passed), and the maths still works after a reboot.
