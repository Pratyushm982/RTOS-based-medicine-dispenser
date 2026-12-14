// net_config.h: WiFi + ntfy settings. Real topic names live in the gitignored
// include/secrets.h; without it the build uses secrets.example.h and never sends.
#pragma once
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif
