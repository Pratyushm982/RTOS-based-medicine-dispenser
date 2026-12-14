# 07 · WiFi without blocking the dose

Code: [src/tasks/net_task.cpp](../../src/tasks/net_task.cpp), [lib/core/src/alert_outbox.cpp](../../lib/core/src/alert_outbox.cpp), [lib/drivers/src/net_ntfy.cpp](../../lib/drivers/src/net_ntfy.cpp).

Phase 8 lets the dispenser reach the family's phone through **ntfy.sh**: a missed dose becomes a push notification, and the family can send back commands such as `disable MON_PM`.

## 1. The slow phone call goes to the other kitchen

Talking to the internet is like phoning a supplier: you might wait on hold for seconds, or the line might drop. If the cook who rings the dose bell had to wait on that phone, the bell would ring late.

The ESP32 has **two cooks** (cores). All the dose jobs live on core 1. The network task lives on **core 0**, next to the WiFi radio's own code. The dose path never waits for it:

- The alert task drops the missed dose into a queue (`q_net`) and goes straight back to sleep. Dropping off a message never waits.
- The network task does the slow work: joins WiFi, opens the connection, sends, and retries.

## 2. The outbox: don't lose a letter when the post office is shut

When WiFi is down, an alert can't go anywhere. The network task keeps it in an **outbox** (8 places, in `lib/core`, tested on the PC): try, fail, wait 1 s, then 2, 4, 8 … up to 30 s, and try again. When WiFi comes back the waiting alerts go out **in order**. If the outbox ever fills, the oldest is dropped and counted, so it is never lost without trace.

Scenario 04 checks this: `wifi off`, miss a dose, `ALERT_QUEUED`, `wifi on`, `NTFY_SENT`, and the message really is on ntfy.sh.

## 3. Two surprises found in the simulator

**The watchdog bit the network task.** The first run rebooted about 6 s after WiFi came up: `task_wdt: IDLE0 (CPU 0)`. Core 0 has a watchdog that expects its *idle* job to run now and then. The secure (HTTPS) handshake is seconds of non-stop maths, and at priority 2 the network task never let the idle job in. Fix: run the network task at **priority 0, the same as idle**. FreeRTOS then shares core 0 between the two every tick, so idle still feeds the watchdog. Nothing urgent lives on core 0, so it costs nothing (decision D30).

**Encryption was too slow for the simulator.** Every HTTPS request ended with mbedTLS error `0x0050` (connection reset) after 12-25 s. Wokwi runs the ESP32 2-3× slower than real time and does the crypto maths slowly, so ntfy.sh saw a handshake dragging on for about a minute and hung up. Plain HTTP worked in **169 ms**. The code now picks HTTP or HTTPS from the server address, and the simulator uses `http://` (decision D31). A real ESP32 does the handshake in about a second, so a real device keeps HTTPS.

## 4. Measured

| Check | Result |
|---|---|
| Missed dose → message on ntfy.sh (scenario 02) | **under 1 s** (target 10 s; ntfy timestamps are whole seconds) |
| WiFi off during the miss, then back on (scenario 04) | queued, then delivered |
| `disable MON_PM` from the phone (scenario 05) | applied, `OK:` reply sent, MON_PM skipped |
| Alarm latency while all this runs | 184-198 ms, the same as with no WiFi at all |

## Experiment

1. Start the sim, type `sensor full`, and let MON_AM time out (30 s).
2. Before it does, type `wifi off`. Watch `ALERT_QUEUED slot=0 queued=1`, and the alarm still fires on time for the next dose.
3. Type `wifi on`. Within a few seconds: `WIFI_UP`, then `NTFY_SENT slot=0 ... attempts=`.

**Lesson:** put slow, unreliable work on its own task (here even its own core), hand work to it through a queue, and give it an outbox and retries. The important jobs never wait on the slow one.
