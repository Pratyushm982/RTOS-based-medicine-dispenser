# Architecture (Stage A prototype)

Three diagrams describe the dispenser before any of its code exists. They render in GitHub and in the VS Code Markdown preview (Ctrl+Shift+V).

- **Block diagram:** which tasks exist and how they talk to each other.
- **Sequence diagram:** what happens, in order, during one dose.
- **State machine:** the states one dose can be in.

The numbers (priorities, periods) come from [taskset.csv](taskset.csv) and are checked in [analysis.md](analysis.md).

## 1. Block diagram: tasks and how they talk

Boxes are tasks. Cylinders are **queues**, which work like mailboxes: one task drops a message in and another picks it up. The hexagon is an **event group**, a set of on/off flags tasks can wait on. No task reads another task's variables directly; everything goes through these.

```mermaid
flowchart LR
  subgraph core1["ESP32 core 1 (all app tasks)"]
    CLK["clock<br/>prio 5 · every 100 ms"]
    PILL["pill<br/>prio 4 · every 50 ms while a dose is open"]
    MOT["motor<br/>prio 3 · on demand"]
    ALR["alert<br/>prio 2 · on demand"]
    HB["heartbeat<br/>prio 1 · every 1 s"]
  end

  QM[("q_motor")]
  QP[("q_pill")]
  QA[("q_alert")]
  EG{{"event group<br/>EVT_TRAY_READY"}}
  BTN(("button<br/>interrupt"))
  SER["Serial port<br/>(guarded by m_serial mutex)"]

  CLK -- "DoseEvent{slot}" --> QP
  QP --> PILL
  PILL -- "MotorCmd{slot}" --> QM
  QM --> MOT
  MOT -- "tray in place" --> EG
  EG --> PILL
  BTN -- "task notification:<br/>silence buzzer" --> PILL
  PILL -- "AlertMsg{slot, MISSED}" --> QA
  QA --> ALR
  CLK & PILL & MOT & ALR & HB -.-> SER
```

## 2. Sequence diagram: one dose, from alarm to taken or missed

Read it top to bottom; time flows downward.

```mermaid
sequenceDiagram
  autonumber
  participant CLK as clock (5)
  participant MOT as motor (3)
  participant PILL as pill (4)
  participant ALR as alert (2)
  actor P as patient

  CLK->>CLK: new fake minute = Mon 08:00, slot MON_AM due
  CLK->>PILL: DoseEvent{slot 0} via q_pill
  PILL->>MOT: MotorCmd{slot 0} via q_motor
  MOT->>MOT: step tray to slot 0 (sleeps 5 ms between steps)
  MOT-->>PILL: set EVT_TRAY_READY
  PILL->>P: buzzer + green LED on (ALARM_ON)
  loop every 50 ms, up to the 30 s window
    PILL->>PILL: read pill sensor (slide switch)
  end
  alt sensor says compartment empty for 1 s
    P->>PILL: pills taken
    PILL->>PILL: dose TAKEN, buzzer off
  else window ends with pills still there
    PILL->>ALR: AlertMsg{slot 0, MISSED} via q_alert
    ALR->>ALR: print "ALERT: MON_AM dose missed", blink red LED
  end
```

## 3. State machine: life of one dose

```mermaid
stateDiagram-v2
  [*] --> Waiting
  Waiting --> Alarming: clock says the dose is due
  Alarming --> Taken: compartment empty for 1 s
  Alarming --> Missed: 30 s window ends (30 fake minutes)
  Alarming --> Missed: next dose due while still alarming (D9)
  Taken --> [*]
  Missed --> Alerted: alert task prints the alert
  Alerted --> [*]

  note right of Alarming
    The button only silences the buzzer.
    It does NOT mark the dose taken.
  end note
```

**Why the pill task, not the clock, asks the motor to move (decision D20):** this way the pill task can close the old dose (and send its alert) *before* the tray turns. With the clock sending to both, the tray could start moving before the pill task even knew a new dose had arrived.

Rule D9 (from the plan): if the next dose comes due while the previous one is still alarming, the previous one is closed as **missed** and alerted *before* the tray moves. Moving the tray would hide the untaken pills, so the family has to know.
