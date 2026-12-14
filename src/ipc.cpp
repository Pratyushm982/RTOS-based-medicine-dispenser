#include "ipc.h"

#include "config.h"

namespace ipc {

QueueHandle_t q_pill = nullptr;
QueueHandle_t q_motor = nullptr;
QueueHandle_t q_alert = nullptr;
QueueHandle_t q_clock_cmd = nullptr;
QueueHandle_t mb_clock = nullptr;
QueueHandle_t mb_dose = nullptr;
QueueHandle_t q_net = nullptr;
QueueHandle_t mb_net = nullptr;
EventGroupHandle_t events = nullptr;
SemaphoreHandle_t m_serial = nullptr;
SemaphoreHandle_t m_i2c = nullptr;
TaskHandle_t h_clock = nullptr, h_pill = nullptr, h_motor = nullptr, h_alert = nullptr,
             h_heartbeat = nullptr, h_ui = nullptr, h_net = nullptr, h_exp = nullptr;

#ifdef EXP_PRIORITY_INVERSION
SemaphoreHandle_t bus_lock = nullptr;
#endif

#ifdef EXP_GLOBAL_FLAG
volatile int g_pendingSlot = -1;
volatile uint32_t g_pendingMinute = 0;
volatile uint64_t g_pendingBoundaryMs = 0;
#endif

void init() {
  q_pill = xQueueCreate(4, sizeof(DoseEvent));
  q_motor = xQueueCreate(2, sizeof(MotorCmd));
  q_alert = xQueueCreate(4, sizeof(AlertMsg));
  q_clock_cmd = xQueueCreate(4, sizeof(core::Command));
  mb_clock = xQueueCreate(1, sizeof(ClockStatus));  // length 1 + xQueueOverwrite = mailbox
  mb_dose = xQueueCreate(1, sizeof(DoseStatus));
  q_net = xQueueCreate(4, sizeof(core::AlertRecord));
  mb_net = xQueueCreate(1, sizeof(NetStatus));
  events = xEventGroupCreate();
  // A mutex (not a plain semaphore): FreeRTOS gives it priority inheritance,
  // so a low task holding Serial is boosted while a high task waits for it.
  m_serial = xSemaphoreCreateMutex();
  m_i2c = xSemaphoreCreateMutex();
  configASSERT(q_pill && q_motor && q_alert && q_clock_cmd && mb_clock && mb_dose && q_net && mb_net && events &&
               m_serial && m_i2c);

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
