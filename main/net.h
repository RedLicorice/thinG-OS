#pragma once
// The internet of the board (main/tfn/net.h) for the firmware: the event of a change.
#include "tfn/net.h"

// fn(online) runs in the app task after each change (register it once, before the WiFi starts; at most 4)
void net_on_change(void (*fn)(bool online));
// wifi.c and ble_net.c: the state of the WiFi or of the route can be another one now (any task)
void net_changed(void);
