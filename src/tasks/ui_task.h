// ui_task.h: OLED screen + page button. Priority 1 (least important), every 200 ms.
// Reads the clock and dose mailboxes (never blocks on them), draws a page in
// RAM, then sends it over I2C while holding the bus lock.
// Trace pin TRACE_UI (logic analyzer D7 "ui").
#pragma once

void uiTask(void *);
