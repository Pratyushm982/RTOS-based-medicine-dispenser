#pragma once
// Motor task (priority 3, on demand). Waits for a MotorCmd, steps the tray
// forward to that slot, then sets EVT_TRAY_READY.
void motorTask(void *);
