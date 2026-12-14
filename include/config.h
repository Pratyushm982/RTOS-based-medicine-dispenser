// config.h: every pin, priority, period and timing constant in one place.
// Priorities and periods match docs/design/taskset.csv (keep them in sync).
#pragma once
#include <stdint.h>

// ---------------------------------------------------------------------------
// Experiments. Each one has its own PlatformIO environment in platformio.ini
// (pio run -e exp_busy_motor, ...), so normally you don't edit anything here.
// You can also uncomment ONE line below to force it into the normal build.
// ---------------------------------------------------------------------------
// Learn note 03:
// #define EXP_DOUBLE_DOSE   // clock fires two doses in the same instant (shows queue + rule D9)
// #define EXP_GLOBAL_FLAG   // same, but clock -> pill uses a shared variable: one dose is LOST
// Learn note 04:
// #define EXP_BUSY_MOTOR              // motor busy-waits between steps instead of sleeping
// #define EXP_BAD_PRIORITIES          // a heavy "report" task runs ABOVE the clock
// #define EXP_PRIORITY_INVERSION      // pill + heartbeat share a bus via a plain semaphore
// #define EXP_PRIORITY_INVERSION_FIX  // same, but with a mutex (priority inheritance)

#if defined(EXP_GLOBAL_FLAG) && !defined(EXP_DOUBLE_DOSE)
#define EXP_DOUBLE_DOSE      // the race only shows when two doses come at once
#endif
#if defined(EXP_PRIORITY_INVERSION_FIX) && !defined(EXP_PRIORITY_INVERSION)
#define EXP_PRIORITY_INVERSION
#endif
#if defined(EXP_BAD_PRIORITIES) || defined(EXP_PRIORITY_INVERSION)
#define EXP_HAS_HOG_TASK     // these experiments add one extra "hog" task
#endif

// Experiment numbers (only used when the matching EXP_ is on)
constexpr uint32_t EXP_BUSY_STEP_MS = 40;       // busy motor: 40 ms of spinning per step (14 steps = 560 ms)
constexpr uint32_t EXP_REPORT_PRIO = 6;         // bad priorities: ABOVE the clock (5)
constexpr uint32_t EXP_REPORT_FIRST_MS = 2600;  // ...first report starts 2.6 s after boot of the task
constexpr uint32_t EXP_REPORT_PERIOD_MS = 1000; // ...then every second
constexpr uint32_t EXP_REPORT_BUSY_MS = 600;    // ...and hogs the CPU for 600 ms
constexpr uint32_t EXP_HOG_PRIO = 2;            // inversion: "medium" task, between heartbeat (1) and pill (4)
constexpr uint32_t EXP_HOG_OFFSET_MS = 10;      // ...wakes 10 ms after the heartbeat
constexpr uint32_t EXP_HOG_PERIOD_MS = 1000;
constexpr uint32_t EXP_HOG_BUSY_MS = 200;       // ...and runs 200 ms
constexpr uint32_t EXP_BUS_HOLD_MS = 30;        // inversion: heartbeat holds the shared bus for 30 ms

// ---------------------------------------------------------------------------
// Pins (see docs/wiring.md for what each simulated part stands for)
// ---------------------------------------------------------------------------
namespace pins {
// outputs
constexpr uint8_t LED_ALARM = 25;  // green: "take your dose now" (also logic analyzer D5)
constexpr uint8_t LED_ALERT = 26;  // red: "dose missed, family alerted"
constexpr uint8_t BUZZER    = 13;  // piezo buzzer, driven with a PWM tone
// stepper coils (stand-in for 28BYJ-48 + ULN2003): A+, A-, B+, B-
constexpr uint8_t COIL[4]   = {32, 33, 27, 14};
// inputs
constexpr uint8_t PILL_SENSOR = 34;  // slide switch (stand-in for the IR sensor)
constexpr uint8_t BUTTON      = 23;  // push button to GND, internal pull-up
constexpr uint8_t PAGE_BUTTON = 35;  // OLED page button to 3V3, 10k pull-down (35 is input-only)
// I2C bus shared by the RTC (DS1307, 0x68) and the OLED (SSD1306, 0x3C)
constexpr uint8_t I2C_SDA = 21;
constexpr uint8_t I2C_SCL = 22;
// trace pins -> Wokwi logic analyzer (one per task)
constexpr uint8_t TRACE_CLOCK     = 16;  // D0
constexpr uint8_t TRACE_PILL      = 17;  // D1
constexpr uint8_t TRACE_MOTOR     = 18;  // D2
constexpr uint8_t TRACE_ALERT     = 19;  // D3
constexpr uint8_t TRACE_HEARTBEAT = 4;   // D4
// (D5 = LED_ALARM, wired straight to the analyzer)
constexpr uint8_t TRACE_EXP       = 2;   // D6: the experiments' extra "hog" task (moved off 21 for I2C)
constexpr uint8_t TRACE_UI        = 15;  // D7: the screen task (Stage B)
}  // namespace pins

// Slide switch LEFT = pin to GND = LOW = pills still in the compartment.
// Slide switch RIGHT = pin to 3V3 = HIGH = compartment empty (pills taken).
constexpr int SENSOR_EMPTY_LEVEL = 1;  // HIGH

// ---------------------------------------------------------------------------
// Tasks: priority (higher = more important), period, stack. All on core 1.
// ---------------------------------------------------------------------------
constexpr int APP_CORE = 1;
constexpr uint32_t STACK_BYTES = 4096;

constexpr uint32_t PRIO_CLOCK     = 5;
constexpr uint32_t PRIO_PILL      = 4;
constexpr uint32_t PRIO_MOTOR     = 3;
constexpr uint32_t PRIO_ALERT     = 2;
constexpr uint32_t PRIO_HEARTBEAT = 1;
constexpr uint32_t PRIO_UI        = 1;  // screen + page button: least important, shares prio 1
// The network task lives on the OTHER core (0), next to the WiFi stack (D27).
constexpr int      NET_CORE        = 0;
// Priority 0 = the same as core 0's idle task. A TLS handshake is seconds of
// non-stop maths; at any higher priority it starves IDLE0 and the task
// watchdog resets the chip (found in Phase 8). At 0, FreeRTOS time-slices
// net and idle every tick, so idle still feeds the watchdog.
constexpr uint32_t PRIO_NET        = 0;
constexpr uint32_t NET_STACK_BYTES = 12288;  // TLS needs a big stack

constexpr uint32_t PERIOD_CLOCK_MS     = 100;
constexpr uint32_t PERIOD_PILL_MS      = 50;   // only while a dose is open
constexpr uint32_t PERIOD_HEARTBEAT_MS = 1000;
constexpr uint32_t PERIOD_UI_MS        = 200;
// `stress on` (Phase 9): the screen redraws every 20 ms and burns 15 ms of CPU
// each time (~75 % of core 1 at the LOWEST priority); the net task polls every 250 ms.
constexpr uint32_t STRESS_UI_PERIOD_MS = 20;
constexpr uint32_t STRESS_UI_BUSY_MS   = 15;
constexpr uint32_t STRESS_POLL_MS      = 250;

// ---------------------------------------------------------------------------
// Fake fast clock (decision D17): 1 simulated minute = 1 real second.
// ---------------------------------------------------------------------------
constexpr uint32_t MS_PER_SIM_MINUTE = 1000;
constexpr uint32_t START_MINUTE      = 7 * 60 + 57;  // Monday 07:57, 3 s before the first dose
// When no dose is open and the next one is far away, the clock jumps ahead
// to this many simulated minutes before it, so the demo never waits 12 hours.
constexpr uint32_t FAST_FORWARD_LEAD_MIN = 3;

// ---------------------------------------------------------------------------
// Dose rules
// ---------------------------------------------------------------------------
constexpr uint32_t DOSE_WINDOW_SIM_MIN = 30;   // missed after 30 simulated minutes (= 30 s)
constexpr uint32_t TAKEN_STABLE_MS     = 1000; // compartment must read empty for 1 s
constexpr uint32_t BEEP_ON_MS          = 300;  // buzzer pattern: 300 ms on ...
constexpr uint32_t BEEP_CYCLE_MS       = 1000; // ... every 1 s
constexpr uint32_t BUZZER_HZ           = 2000;
constexpr uint32_t TRAY_TIMEOUT_MS     = 2000;

// ---------------------------------------------------------------------------
// Tray / stepper
// ---------------------------------------------------------------------------
constexpr uint8_t  NUM_SLOTS     = 14;   // 7 days x AM/PM (decision D3)
constexpr uint32_t STEPS_PER_REV = 200;  // Wokwi stepper: 1.8 degrees per step
constexpr uint32_t STEP_DELAY_MS = 5;    // pause between steps (motor sleeps, CPU is free)
constexpr uint8_t  TRAY_START_SLOT = 13; // tray starts at Sunday PM, so Monday AM is one move away

// ---------------------------------------------------------------------------
// Alert
// ---------------------------------------------------------------------------
constexpr uint32_t ALERT_BLINKS   = 6;
constexpr uint32_t ALERT_BLINK_MS = 200;
