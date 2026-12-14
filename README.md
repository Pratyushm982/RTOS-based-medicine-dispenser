<h1 align="center">RTOS Medicine Dispenser</h1>

<h4 align="center">A <a href="https://www.freertos.org">FreeRTOS</a> medicine dispenser on the ESP32, simulated in <a href="https://wokwi.com">Wokwi</a>, with predicted vs measured timing.</h4>

<p align="center">
  <img src="https://img.shields.io/badge/C%2B%2B-17-blue.svg" alt="C++17">
  <img src="https://img.shields.io/badge/RTOS-FreeRTOS-blue.svg" alt="FreeRTOS">
  <img src="https://img.shields.io/badge/board-ESP32-blue.svg" alt="ESP32">
  <img src="https://img.shields.io/badge/simulator-Wokwi-blue.svg" alt="Wokwi">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green.svg" alt="License"></a>
</p>

<p align="center">
  <a href="#summary">Summary</a> •
  <a href="#key-features">Key Features</a> •
  <a href="#how-it-works">How It Works</a> •
  <a href="#timing-results">Timing Results</a> •
  <a href="#automated-tests">Automated Tests</a> •
  <a href="#how-to-use">How To Use</a> •
  <a href="#simulation-stand-ins">Stand-ins</a> •
  <a href="#project-structure">Project Structure</a> •
  <a href="#documentation">Documentation</a> •
  <a href="#license">License</a>
</p>

<p align="center">
  <img src="docs/timing/predicted.png" alt="Predicted schedule from the task set (Gantt chart)" width="49%">
  <img src="docs/timing/measured-dose.png" alt="Measured timing of one dose from the Wokwi logic analyzer" width="49%">
</p>

## Summary

At dose time the dispenser beeps, turns its pill tray to the right compartment and checks that the pills were taken. If they weren't taken within 30 minutes, it raises an alert for the family. It's built for elderly patients and people whose medication depends on exact timing, such as people with Parkinson's, where a late dose matters.

The firmware runs seven FreeRTOS tasks across both ESP32 cores and is demonstrated entirely in simulation. It keeps real time with a clock chip, shows the next dose on an OLED screen, resumes an open dose after a power cut, and sends missed-dose alerts to a phone through [ntfy.sh](https://ntfy.sh). The timing was predicted on paper first, then measured with a logic analyzer, and finally checked by automated scenarios under stress.

## Key Features

* **Remind → rotate → verify → alert** — a full dose loop: buzzer and LED, stepper-driven 14-slot tray (7 days × AM/PM), pill-sensor check, missed-dose alert after a 30-minute window.
* **Seven prioritized FreeRTOS tasks on two cores** — the dose path on core 1, WiFi on core 0. Tasks talk only through queues, mailboxes, an event group, a task notification from a button interrupt, and mutexes. No shared variables.
* **Never-late dose alarm** — the clock has top priority. Worst alarm latency is 198 ms against a 1 s requirement, even with the CPU 91 % busy and WiFi dropping.
* **Phone alerts and commands** — missed doses go to the family's phone via ntfy.sh within about 1 s. An outbox with retry and backoff holds them while WiFi is down. The family can change the schedule from the phone.
* **Survives a power cut** — the clock chip, flash storage (NVS) and a resume path bring back an open dose with the same deadline. Doses due while the device was off are fired late or reported.
* **Real clock and screen** — DS1307 clock chip and SSD1306 OLED (next dose, countdown, system page) sharing one I²C bus behind a mutex.
* **Tested without the chip** — scheduling, dose, alert and command logic live in a pure C++ library with 38 unit tests that run on the PC with a fake clock.
* **Fake fast clock** — 1 simulated minute = 1 real second, with fast-forward through quiet hours, so a whole day's demo takes about a minute.
* **Predicted vs measured timing** — a Python fixed-priority scheduler simulator with response-time analysis, checked against Wokwi logic-analyzer captures.
* **RTOS bugs on demand** — one-command builds that cause busy-wait starvation, a mis-prioritized task and priority inversion, plus the mutex fix, each with its timing chart.

## How It Works

```mermaid
flowchart LR
  CLK["clock<br/>prio 5 · 100 ms"] -- "DoseEvent" --> QP[("q_pill")]
  QP --> PILL["pill<br/>prio 4 · 50 ms"]
  PILL -- "MotorCmd" --> QM[("q_motor")]
  QM --> MOT["motor<br/>prio 3"]
  MOT -- "tray ready" --> EG(["event group"])
  EG --> PILL
  BTN(("button<br/>interrupt")) -- "notification" --> PILL
  PILL -- "AlertMsg" --> QA[("q_alert")]
  QA --> ALR["alert<br/>prio 2"]
  ALR -- "AlertRecord" --> QN[("q_net")]
  QN --> NET["net (core 0)<br/>prio 0 · outbox + ntfy"]
  NET -- "phone command" --> QC[("q_clock_cmd")]
  QC --> CLK
  CLK -. "status mailbox" .-> UI["ui / OLED<br/>prio 1 · 200 ms"]
  PILL -. "status mailbox" .-> UI
  HB["heartbeat<br/>prio 1 · 1 s"]
```

The dose tasks run on ESP32 core 1, and the network task on core 0 next to the WiFi stack. The work times of the Stage A tasks were measured from logic-analyzer traces (the longest job seen):

| Task | Priority | Period | Core | Measured WCET | What it does |
|---|---|---|---|---|---|
| clock | 5 | 100 ms | 1 | 1.06 ms | keeps the fake clock, fires doses, fast-forwards |
| pill | 4 | 50 ms (while a dose is open) | 1 | 11.6 ms | asks for the tray, alarms, reads the sensor, decides taken / missed |
| motor | 3 | on demand | 1 | 1.0 ms CPU per move (70 ms incl. sleeps) | steps the tray forward to the slot |
| alert | 2 | on demand | 1 | 22.7 ms | prints the ALERT block, blinks the red LED |
| heartbeat | 1 | 1 s | 1 | 0.71 ms | serial commands, `stack`, ALIVE line |
| ui | 1 | 200 ms | 1 | not measured | draws the OLED pages, holds the I²C mutex only for the transfer |
| net | 0 (same as idle) | 5 s poll | 0 | not measured | WiFi, alert outbox, ntfy publish and command poll |

More diagrams (dose sequence, dose state machine): [docs/design/architecture.md](docs/design/architecture.md).

## Timing Results

| Measurement | Result |
|---|---|
| Dose minute → alarm on | **71.7 ms** (target ≤ 1 s) |
| Clock period over 514 runs | **100.0 ms**, jitter < 0.1 ms |
| Worst response time predicted with measured WCETs | all tasks meet their deadlines; CPU utilisation 28.6 % worst case |

| Experiment | What breaks | Measured |
|---|---|---|
| `exp_busy_motor` | motor spins instead of sleeping | CPU 100 % busy for 560 ms; clock unaffected |
| `exp_bad_priorities` | a 600 ms report task above the clock | clock silent 700 ms, dose fired ≈ 200 ms late |
| `exp_inversion` | shared bus behind a plain semaphore | high-priority pill task blocked **208.6 ms** (deadline 50 ms) |
| `exp_inversion_fix` | same bus behind a mutex | blocked **18.6 ms** (priority inheritance) |

Charts and the full comparison: [docs/timing/comparison.md](docs/timing/comparison.md).

## Automated Tests

```powershell
pio test -e native                  # 38 unit tests on the PC (needs a host GCC)
python tools/run_scenarios.py       # 6 Wokwi scenarios with wokwi-cli (needs WOKWI_CLI_TOKEN)
python tools/stress_report.py       # turns the logs into docs/timing/stress-report.md
```

| Scenario | Checked |
|---|---|
| Dose taken | alarm, silence button, taken, fast-forward to the next dose |
| Dose missed | alert reaches ntfy.sh within 10 s (measured about 1 s) |
| Reboot mid-window | same deadline after the reboot (13171 ms left vs 13175 expected), still silenced |
| WiFi down during a miss | alert queued, delivered when WiFi returns |
| Phone command | `disable MON_PM` applied, acknowledgement sent |
| Stress | six doses with the CPU 91 % busy and WiFi flapping: worst latency 198 ms, clock period 99.2-100.1 ms |

Full report: [docs/timing/stress-report.md](docs/timing/stress-report.md).

## How To Use

You'll need [Git](https://git-scm.com), [VS Code](https://code.visualstudio.com) with the **PlatformIO IDE** and **Wokwi Simulator** extensions (free Wokwi licence: Ctrl+Shift+P → *Wokwi: Request a new License*), and Python 3 with `matplotlib` for the timing tools. [PulseView](https://sigrok.org/wiki/PulseView) is optional for viewing captures.

```bash
# Clone this repository
git clone https://github.com/Pratyushm982/RTOS-based-medicine-dispenser.git

# Go into the repository
cd RTOS-based-medicine-dispenser

# Optional, for phone alerts: copy the template and pick your own topic names
cp include/secrets.example.h include/secrets.h

# Build the firmware
pio run -e esp32

# Run: open the folder in VS Code, then Ctrl+Shift+P -> "Wokwi: Start Simulator"
```

In the simulator, the slide switch is the pill sensor (**LEFT** = pills in, **RIGHT** = taken), the yellow button silences the buzzer, and the blue button flips the OLED page. Type `help` in the serial monitor for commands (`status`, `stack`, `reboot`, `enable`/`disable <slot>`, `wifi on|off`, `stress on|off`). Subscribe to your alert topic in the ntfy app to get the alerts on a phone. The step-by-step taken / missed demo with expected output is in [docs/demo.md](docs/demo.md).

Timing tools:

```bash
# Predicted schedule (Gantt chart + response times)
python tools/gantt.py docs/design/taskset.csv -o docs/timing/predicted.png --show 200

# Run an experiment in Wokwi, then measure its capture
python tools/capture.py exp_inversion
python tools/vcd_report.py captures/exp_inversion.vcd

# Back to the normal firmware
python tools/capture.py reset
```

## Simulation Stand-ins

Wokwi lacks some of the target parts, so the firmware drives the closest equivalents. Full pin table: [docs/wiring.md](docs/wiring.md).

| In the simulation | Stands for |
|---|---|
| Generic 4-wire stepper (200 steps/rev) | 28BYJ-48 + ULN2003 driving the pill tray |
| Slide switch | IR sensor looking into the current compartment |
| DS1307 clock chip | DS3231 real-time clock module |
| `http://ntfy.sh` | HTTPS on a real device (TLS is too slow inside the simulator) |

## Project Structure

```
RTOS-based-medicine-dispenser-/
├── include/
│   ├── config.h            # pins, priorities, periods, time scale, experiment settings
│   └── secrets.example.h   # template for WiFi and ntfy topics (secrets.h is gitignored)
├── lib/
│   ├── core/               # pure C++ logic: schedule, dose clock, dose tracker, alert outbox, commands
│   └── drivers/            # RTC, OLED, stepper, pill sensor, NVS storage, ntfy client
├── src/
│   ├── main.cpp            # creates the IPC objects and the seven tasks
│   ├── ipc.h / ipc.cpp     # queues, mailboxes, event group, mutexes: the only way tasks talk
│   ├── log.h, trace.h      # serial log format, logic-analyzer trace pins
│   └── tasks/              # clock, pill, motor, alert, heartbeat, ui, net (+ experiment hog task)
├── test/                   # host unit tests (Unity), one folder per core module
├── sim/scenarios/          # wokwi-cli scenario scripts
├── tools/
│   ├── gantt.py            # task set → simulated schedule → Gantt PNG + response times
│   ├── vcd_report.py       # Wokwi capture → measured timing table + PNG
│   ├── capture.py          # pick which firmware Wokwi runs and where the capture goes
│   ├── run_scenarios.py    # run every scenario with wokwi-cli and check the results
│   └── stress_report.py    # scenario logs → timing report
├── docs/
│   ├── design/             # architecture diagrams, task set, schedulability analysis
│   ├── timing/             # predicted and measured charts, comparison, stress report
│   ├── learn/              # eight plain-language RTOS notes with experiments
│   ├── demo.md             # step-by-step demo
│   └── wiring.md           # simulated parts and pins
├── diagram.json            # Wokwi circuit
├── wokwi.toml              # Wokwi firmware and capture settings
└── platformio.ini          # normal build + one environment per experiment
```

## Documentation

* **[Learn notes](docs/learn/README.md)** — tasks, scheduling theory, queues and interrupts, measuring and breaking things, host testing, shared buses and reboots, WiFi without blocking, automated evidence
* **[Architecture](docs/design/architecture.md)** — block diagram, dose sequence, dose state machine
* **[Timing analysis](docs/design/analysis.md)** — utilisation, rate-monotonic bound, response-time analysis by hand
* **[Predicted vs measured](docs/timing/comparison.md)** — measurements and the four experiments with charts
* **[Stress report](docs/timing/stress-report.md)** — every dose from the automated scenarios, latency under load
* **[Demo](docs/demo.md)** — reproduce a taken and a missed dose

## License

MIT — see [LICENSE](LICENSE).
