#pragma once
// Heartbeat task (priority 1, every 1 s, the least important). Reads serial
// commands (`stack`, `help`) and prints an ALIVE line every 10 s.
void heartbeatTask(void *);
