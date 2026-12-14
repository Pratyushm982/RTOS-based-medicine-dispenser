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
| RTC `rtc` (DS1307) | SDA 21, SCL 22 (I²C address 0x68), 5V, GND | **DS3231** real-time clock (the sim has no DS3231; both keep time the same way over I²C) | Keeps counting while the ESP32 reboots. Read once at boot (decision D26). |
| OLED `oled` (SSD1306 128×64) | SDA 21, SCL 22 (I²C address 0x3C), 3V3, GND | the same 0.96" SSD1306 OLED | Shows the time, next dose, an open dose's countdown, the weekly plan and system info. |
| Push button `pageBtn` (blue) + 10 kΩ to GND | 35 (other side to 3V3) | the device's "page" button | Press to flip the screen: Home → Plan → System. GPIO 35 has no internal pull-up, hence the resistor. |
| Logic analyzer `logic1` | D0 16 `clock`, D1 17 `pill`, D2 18 `motor`, D3 19 `alert`, D4 4 `heartbeat`, D5 25 `alarm`, D6 2 `exp` (Phase 4 experiments' extra task), D7 15 `ui` | a real logic analyzer / oscilloscope | Stop the sim → `wokwi.vcd` → open in PulseView. Each `*_TRACE` pin is high while that task is doing work. |

**Pin notes:** GPIO 34 and 35 are input-only with no pull-ups: the slide switch always drives 34 to GND or 3V3, and the page button has an external pull-down. The I²C bus (21/22) is shared by the RTC and the OLED, guarded by the `m_i2c` mutex. Stage B moved the experiment trace from 21 to 2 and put the screen trace on 15. Both are boot-strapping pins, but that only matters while the chip is starting up; they are plain outputs after boot.

**Scripted tests:** Wokwi scripts can't move the slide switch, so the firmware also accepts `sensor empty`, `sensor full` and `sensor auto` on the serial port (decision D28).
