#pragma once
// Clock / schedule task (priority 5, every 100 ms). The heartbeat of the system:
// keeps the fake clock, fires a DoseEvent at each due slot, fast-forwards quiet hours.
void clockTask(void *);
