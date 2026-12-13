#include "ipc.h"

#include "config.h"

namespace ipc {

QueueHandle_t q_pill = nullptr;
QueueHandle_t q_motor = nullptr;
QueueHandle_t q_alert = nullptr;
EventGroupHandle_t events = nullptr;
SemaphoreHandle_t m_serial = nullptr;
TaskHandle_t h_clock = nullptr, h_pill = nullptr, h_motor = nullptr, h_alert = nullptr,
             h_heartbeat = nullptr, h_exp = nullptr;

#ifdef EXP_PRIORITY_INVERSION
SemaphoreHandle_t bus_lock = nullptr;
#endif

#ifdef EXP_GLOBAL_FLAG
volatile int g_pendingSlot = -1;
volatile uint32_t g_pendingMinute = 0;
volatile uint32_t g_pendingBoundaryMs = 0;
#endif

void init() {
  q_pill = xQueueCreate(4, sizeof(DoseEvent));
  q_motor = xQueueCreate(2, sizeof(MotorCmd));
  q_alert = xQueueCreate(4, sizeof(AlertMsg));
  events = xEventGroupCreate();
  // A mutex (not a plain semaphore): FreeRTOS gives it priority inheritance,
  // so a low task holding Serial is boosted while a high task waits for it.
  m_serial = xSemaphoreCreateMutex();
  configASSERT(q_pill && q_motor && q_alert && events && m_serial);

#ifdef EXP_PRIORITY_INVERSION
#ifdef EXP_PRIORITY_INVERSION_FIX
  bus_lock = xSemaphoreCreateMutex();   // has priority inheritance
#else
  bus_lock = xSemaphoreCreateBinary();  // NO priority inheritance
  xSemaphoreGive(bus_lock);             // binary semaphores start "taken"
#endif
  configASSERT(bus_lock);
#endif
}

}  // namespace ipc
