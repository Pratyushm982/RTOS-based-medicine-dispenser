#pragma once
// Alert task (priority 2, on demand). Waits for an AlertMsg, prints a clear
// ALERT block and blinks the red LED. Stands in for the phone push of Stage B.
void alertTask(void *);
