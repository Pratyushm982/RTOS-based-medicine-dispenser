// net_ntfy.h: talk to ntfy.sh (free push notifications, no account).
//   publish: POST https://ntfy.sh/<topic>         -> shows on every phone subscribed to <topic>
//   poll:    GET  https://ntfy.sh/<topic>/json?poll=1&since=<id or unix time>
// Both BLOCK for up to timeoutMs (TLS handshake + request). That's why only the
// network task, on core 0, ever calls them (decision D27).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ntfy {

struct Message {
  char id[16];
  uint32_t time;     // unix seconds
  char text[64];
};

// HTTP status (200 = ok), or < 0 for a network error.
int publish(const char *server, const char *topic, const char *title, const char *text,
            const char *tags, uint32_t timeoutMs);

// Calls onMessage for each new message; `since` = last id seen, or a unix
// time as text. Returns the number of messages, or < 0 on error. lastId is
// updated to the newest id.
typedef void (*MessageFn)(const Message &m, void *ctx);
int poll(const char *server, const char *topic, char *lastId, size_t lastIdLen,
         MessageFn onMessage, void *ctx, uint32_t timeoutMs);

}  // namespace ntfy
