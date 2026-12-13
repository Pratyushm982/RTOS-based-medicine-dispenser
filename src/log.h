// log.h: one log line format for every task:
//   [t=<ms since boot>] [<task>] <EVENT> key=value ...
// Only one task may print at a time, so Serial is guarded by the m_serial mutex.
#pragma once
#include <Arduino.h>
#include <stdarg.h>

#include "ipc.h"

inline void logEvent(const char *task, const char *fmt, ...) {
  char msg[192];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  if (xSemaphoreTake(ipc::m_serial, pdMS_TO_TICKS(200)) == pdTRUE) {
    Serial.printf("[t=%lu] [%s] %s\r\n", (unsigned long)millis(), task, msg);
    xSemaphoreGive(ipc::m_serial);
  }
}

// Print several lines without another task's line landing in the middle.
inline bool serialLock() { return xSemaphoreTake(ipc::m_serial, pdMS_TO_TICKS(200)) == pdTRUE; }
inline void serialUnlock() { xSemaphoreGive(ipc::m_serial); }
