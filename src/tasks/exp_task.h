#pragma once
// Extra "hog" task, only built into the Phase 4 experiments:
//  * EXP_BAD_PRIORITIES: a heavy report task placed ABOVE the clock.
//  * EXP_PRIORITY_INVERSION(_FIX): a medium-priority CPU hog.
// Trace pin TRACE_EXP (logic analyzer D6 "exp").
void hogTask(void *);
