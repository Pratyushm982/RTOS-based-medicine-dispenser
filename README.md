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
  <a href="#how-to-use">How To Use</a> •
  <a href="#simulation-stand-ins">Stand-ins</a> •
  <a href="#project-structure">Project Structure</a> •
  <a href="#documentation">Documentation</a> •
  <a href="#what-i-learned">What I Learned</a> •
  <a href="#license">License</a>
</p>

<p align="center">
  <img src="docs/timing/predicted.png" alt="Predicted schedule from the task set (Gantt chart)" width="49%">
  <img src="docs/timing/measured-dose.png" alt="Measured timing of one dose from the Wokwi logic analyzer" width="49%">
</p>

## Summary

At dose time the dispenser beeps, turns its pill tray to the right compartment and checks that the pills were taken. If they weren't taken within 30 minutes, it raises an alert for the family. It's built for elderly patients and people whose medication depends on exact timing, such as people with Parkinson's, where a late dose matters.

The firmware runs five FreeRTOS tasks on one ESP32 core and is demonstrated entirely in simulation. It's also a learning project: the timing was predicted on paper first, then measured with a logic analyzer and compared.

## Key Features

* **Remind → rotate → verify → alert** — a full dose loop: buzzer and LED, stepper-driven 14-slot tray (7 days × AM/PM), pill-sensor check, missed-dose alert after a 30-minute window.
* **Five prioritized FreeRTOS tasks** — clock, pill check, motor, alert and heartbeat, talking only through queues, an event group, a task notification from a button interrupt, and a mutex. No shared variables.
* **Never-late dose alarm** — the clock has top priority. Measured alarm latency is 72 ms against a 1 s requirement, and clock jitter is under 0.1 ms.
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
  HB["heartbeat<br/>prio 1 · 1 s"]
```

All tasks run on ESP32 core 1. The work times were measured from logic-analyzer traces (the longest job seen):

| Task | Priority | Period | Core | Measured WCET | What it does |
|---|---|---|---|---|---|
| clock | 5 | 100 ms | 1 | 1.06 ms | keeps the fake clock, fires doses, fast-forwards |
| pill | 4 | 50 ms (while a dose is open) | 1 | 11.6 ms | asks for the tray, alarms, reads the sensor, decides taken / missed |
| motor | 3 | on demand | 1 | 1.0 ms CPU per move (70 ms incl. sleeps) | steps the tray forward to the slot |
| alert | 2 | on demand | 1 | 22.7 ms | prints the ALERT block, blinks the red LED |
| heartbeat | 1 | 1 s | 1 | 0.71 ms | `stack` command, ALIVE line |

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

## How To Use

You'll need [Git](https://git-scm.com), [VS Code](https://code.visualstudio.com) with the **PlatformIO IDE** and **Wokwi Simulator** extensions (free Wokwi licence: Ctrl+Shift+P → *Wokwi: Request a new License*), and Python 3 with `matplotlib` for the timing tools. [PulseView](https://sigrok.org/wiki/PulseView) is optional for viewing captures.

```bash
# Clone this repository
git clone https://github.com/Pratyushm982/RTOS-based-medicine-dispenser-.git

# Go into the repository
cd RTOS-based-medicine-dispenser-

# Build the firmware
pio run -e esp32

# Run: open the folder in VS Code, then Ctrl+Shift+P -> "Wokwi: Start Simulator"
```

In the simulator, the slide switch is the pill sensor (**LEFT** = pills in, **RIGHT** = taken), and the yellow button silences the buzzer. The step-by-step taken / missed demo with expected output is in [docs/demo.md](docs/demo.md).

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
| Red LED + ALERT serial block | push notification to a family member's phone |
| Tick-count fake clock | real-time clock module (DS3231) |

## Project Structure

```
RTOS-based-medicine-dispenser-/
├── include/config.h        # pins, priorities, periods, time scale, experiment settings
├── src/
│   ├── main.cpp            # creates the IPC objects and the five tasks
│   ├── ipc.h / ipc.cpp     # queues, event group, mutexes: the only way tasks talk
│   ├── schedule.h / .cpp   # 14-slot dose table and fake-clock maths (no FreeRTOS inside)
│   ├── log.h, trace.h      # serial log format, logic-analyzer trace pins
│   └── tasks/              # clock, pill, motor, alert, heartbeat (+ experiment hog task)
├── tools/
│   ├── gantt.py            # task set → simulated schedule → Gantt PNG + response times
│   ├── vcd_report.py       # Wokwi capture → measured timing table + PNG
│   └── capture.py          # pick which firmware Wokwi runs and where the capture goes
├── docs/
│   ├── design/             # architecture diagrams, task set, schedulability analysis
│   ├── timing/             # predicted and measured charts, comparison
│   ├── learn/              # four plain-language RTOS notes with experiments
│   ├── demo.md             # step-by-step demo
│   └── wiring.md           # simulated parts and pins
├── diagram.json            # Wokwi circuit
├── wokwi.toml              # Wokwi firmware and capture settings
└── platformio.ini          # normal build + one environment per experiment
```

## Documentation

* **[Learn notes](docs/learn/README.md)** — tasks, scheduling theory, queues and interrupts, measuring and breaking things, in plain language
* **[Architecture](docs/design/architecture.md)** — block diagram, dose sequence, dose state machine
* **[Timing analysis](docs/design/analysis.md)** — utilisation, rate-monotonic bound, response-time analysis by hand
* **[Predicted vs measured](docs/timing/comparison.md)** — measurements and the four experiments with charts
* **[Demo](docs/demo.md)** — reproduce a taken and a missed dose

## What I Learned

* **Priority means "how bad is it if this is late"**, not "how often it runs". The clock outranks the pill check even though it runs half as often.
* **Predict, then measure.** The scheduling maths matched the logic analyzer (140 ms predicted and measured in the first demo), and measuring showed two work-time guesses were too small. The cause was serial printing.
* **Never wait by spinning.** Block on a delay, queue or event so lower tasks can run.
* **Shared variables lose data; queues don't.** A deliberate race made a dose vanish without any error.
* **Protect shared resources with a mutex.** Priority inheritance turned a 208.6 ms inversion into an 18.6 ms bounded wait.

## License

MIT — see [LICENSE](LICENSE).
