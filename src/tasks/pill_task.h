#pragma once
// Pill-check task (priority 4). Sleeps until a dose arrives, asks the motor to
// move the tray, sounds the alarm, then checks the pill sensor every 50 ms
// until the pills are taken or the 30-minute window runs out.
void pillTask(void *);

// Attach the button interrupt. Call after the pill task exists (it needs its handle).
void pillAttachButton();
