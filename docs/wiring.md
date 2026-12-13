# Wiring (Wokwi simulation)

The circuit is in [../diagram.json](../diagram.json). The pin numbers live in [../include/config.h](../include/config.h). Wokwi doesn't have every real part, so some parts are **stand-ins**. The firmware is written as if the real part were connected.

| Sim part (id) | ESP32 pin | Stands for (real part) | How to use it in the sim |
|---|---|---|---|
| Stepper motor `tray` | A+ 32, A- 33, B+ 27, B- 14 | 28BYJ-48 + ULN2003 driver turning the pill tray | Turns by itself when a dose is due. 200 steps = 1 turn, about 14 steps per compartment. |
| Slide switch `pillSensor` | middle pin → 34 (left pin GND, right pin 3V3) | IR sensor looking into the current compartment | **LEFT = pills still there. RIGHT = compartment empty (pills taken).** Slide it back LEFT before the next dose ("refill"). |
| Push button `silenceBtn` (yellow) | 23 (other side to GND, internal pull-up) | the device's "silence" button | Press it during an alarm to stop the beeping. The dose stays open. |
| Buzzer `buzzer` | + 13, − GND | piezo buzzer | Beeps 300 ms every second while a dose is alarming (PWM tone at 2 kHz). |
| Green LED `ledAlarm` + 220 Ω | 25 | "dose now" light | On while a dose is alarming. Also logic-analyzer D5 `alarm`. |
| Red LED `ledAlert` + 220 Ω | 26 | stand-in for the phone alert (Stage B) | Blinks when a dose is missed, then stays on. |
| Logic analyzer `logic1` | D0 16 `clock`, D1 17 `pill`, D2 18 `motor`, D3 19 `alert`, D4 4 `heartbeat`, D5 25 `alarm`, D6 21 `exp` (Phase 4 experiments' extra task) | a real logic analyzer / oscilloscope | Stop the sim → `wokwi.vcd` → open in PulseView. Each `*_TRACE` pin is high while that task is doing work. |

Not in Stage A: real-time clock (DS3231; DS1307 in the sim), OLED, WiFi. Those come in Stage B.

**Pin notes:** GPIO 34 is input-only and has no pull-up, which is fine here because the slide switch always connects it to GND or 3V3. GPIO 22 is left free, and GPIO 21 is only used by the Phase 4 experiment trace, so both I²C pins (21/22) can go to the RTC and OLED in Stage B. GPIOs 0, 2, 5, 12 and 15 are boot-strapping pins and are avoided.
