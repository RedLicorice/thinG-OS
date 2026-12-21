#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/ble_scan.h.
#include "tfn/ble_scan.h"
#include "tfn/app.h"
// (the scan stops about 2 s after the app that started it closes: the app() hook of ble_core.h)

// tfn_left (the app task): the app a closes; its callback of the raw reports goes (before its code is freed)
void ble_scan_left(const app_t *a);
// The console "ble adv [s]": a passive scan for secs (with the scan of an app, or its own), then one line for each
// tracker heard (trktag.h): its kind, its address, its signal and its packets. It waits in the calling task.
void ble_scan_trackers(int secs);
