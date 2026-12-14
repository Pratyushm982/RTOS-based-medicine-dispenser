// net_task.h: WiFi + phone link (ntfy.sh). Pinned to CORE 0, next to the WiFi
// stack, priority 0 (same as idle). It is the only task that may block on the network, and
// the dose tasks on core 1 never wait for it (decision D27).
//   * missed-dose alerts arrive on q_net and wait in an AlertOutbox (lib/core)
//     until they are delivered, retrying with growing gaps when WiFi is down
//   * every few seconds it polls the command topic: "disable TUE_PM", "status"...
#pragma once

void netTask(void *);
