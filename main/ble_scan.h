#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/ble_scan.h.
#include "tfn/ble_scan.h"

// The main loop, each frame: the scan stops about 2 s after the app that started it closes.
void ble_scan_tick(int64_t now_ms);
