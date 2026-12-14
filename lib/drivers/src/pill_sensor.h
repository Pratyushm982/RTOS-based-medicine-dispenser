// pill_sensor.h: "is the current compartment empty?"
// Sim: a slide switch (stands in for an IR reflective sensor).
// A test override lets scripted runs (wokwi-cli) play the patient, because
// Wokwi's slide switch cannot be moved from a script (decision D28).
#pragma once
#include <stdint.h>

namespace pill_sensor {

enum class Override : uint8_t { Auto = 0, ForceEmpty = 1, ForceFull = 2 };

void begin(uint8_t pin, int emptyLevel);
bool isEmpty(Override ov);  // reads the pin unless overridden

}  // namespace pill_sensor
