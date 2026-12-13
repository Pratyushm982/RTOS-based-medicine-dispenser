// Phase 1: two FreeRTOS tasks with different priorities.
//
// Task A: higher priority (2), runs every 200 ms, does ~20 ms of "work".
// Task B: lower priority (1), runs every 500 ms, does ~120 ms of "work".
//
// Each task drives a TRACE pin high while it is inside its job and low when it
// goes back to sleep. The pins are wired to the Wokwi logic analyzer, so after
// stopping the simulation, wokwi.vcd shows a timing diagram of both tasks.
//
// Both tasks are pinned to core 1 so they compete for the same CPU (decision D16).
//
// Experiment (see docs/learn/01-tasks-and-the-scheduler.md):
//   build with -DEXP_GREEDY_A to make task A busy-wait instead of sleeping.
//   Task B then never runs again: starvation.

#include <Arduino.h>

// ---- pins ----
static constexpr uint8_t LED_A   = 25;
static constexpr uint8_t LED_B   = 26;
static constexpr uint8_t TRACE_A = 16;  // logic analyzer D0
static constexpr uint8_t TRACE_B = 17;  // logic analyzer D1

// ---- task settings ----
static constexpr UBaseType_t PRIO_A = 2;
static constexpr UBaseType_t PRIO_B = 1;
static constexpr uint32_t PERIOD_A_MS = 200;
static constexpr uint32_t PERIOD_B_MS = 500;
static constexpr uint32_t WORK_A_MS = 20;
static constexpr uint32_t WORK_B_MS = 120;
static constexpr uint32_t STACK_WORDS = 4096;
static constexpr BaseType_t APP_CORE = 1;

// Simulated CPU work: spin until we have had `ms` milliseconds ON THE CPU.
// A higher-priority task can still preempt us (the tick interrupt does that),
// but we never voluntarily block here.
// Time spent preempted shows up as a big jump between two loop iterations; we
// don't count those jumps, so the job really needs `ms` of CPU time and a
// preempted job finishes later (just like real work would).
static void busyWork(uint32_t ms) {
  const int64_t need = int64_t(ms) * 1000;  // microseconds
  int64_t done = 0;
  int64_t last = esp_timer_get_time();
  while (done < need) {
    const int64_t now = esp_timer_get_time();
    const int64_t step = now - last;
    if (step < 200) done += step;  // small step = we were running; big = preempted
    last = now;
  }
}

// One shared start time, so both tasks' periods line up (A and B both "want"
// to run at t = 0, 1000, 2000 ms...). If each task read the tick count itself,
// B would start counting 20 ms later (after A's first job) and drift out of step.
static TickType_t startTick;

static SemaphoreHandle_t serialMutex;

static void logLine(const char *task, uint32_t count) {
  // Only one task may use Serial at a time, otherwise lines get mixed.
  if (xSemaphoreTake(serialMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
    Serial.printf("[t=%lu] [%s] tick #%lu\n",
                  (unsigned long)pdTICKS_TO_MS(xTaskGetTickCount()), task,
                  (unsigned long)count);
    xSemaphoreGive(serialMutex);
  }
}

static void taskA(void *) {
  TickType_t lastWake = startTick;
  uint32_t count = 0;
  for (;;) {
    digitalWrite(TRACE_A, HIGH);
    digitalWrite(LED_A, !digitalRead(LED_A));
    busyWork(WORK_A_MS);
    logLine("A", ++count);
    digitalWrite(TRACE_A, LOW);
#ifdef EXP_GREEDY_A
    // Experiment: never block. Task A keeps the CPU because it has the
    // higher priority, so task B starves.
#else
    // Sleep until exactly PERIOD_A_MS after the last wake-up (no drift).
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_A_MS));
#endif
  }
}

static void taskB(void *) {
  TickType_t lastWake = startTick;
  uint32_t count = 0;
  for (;;) {
    digitalWrite(TRACE_B, HIGH);
    digitalWrite(LED_B, !digitalRead(LED_B));
    busyWork(WORK_B_MS);
    logLine("B", ++count);
    digitalWrite(TRACE_B, LOW);
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(PERIOD_B_MS));
  }
}

void setup() {
  Serial.begin(115200);
  for (uint8_t pin : {LED_A, LED_B, TRACE_A, TRACE_B}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }

  serialMutex = xSemaphoreCreateMutex();
  Serial.printf("Phase 1: two tasks. tick rate = %d Hz\n", configTICK_RATE_HZ);

  startTick = xTaskGetTickCount();  // written once, before the tasks exist
  xTaskCreatePinnedToCore(taskA, "taskA", STACK_WORDS, nullptr, PRIO_A, nullptr, APP_CORE);
  xTaskCreatePinnedToCore(taskB, "taskB", STACK_WORDS, nullptr, PRIO_B, nullptr, APP_CORE);
}

void loop() {
  // Arduino's loop() is itself a FreeRTOS task ("loopTask"). We don't need it,
  // so it deletes itself and frees its stack.
  vTaskDelete(nullptr);
}
