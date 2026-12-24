#pragma once
// THE INTERNET OF THE BOARD: over the WiFi, or over the companion app of the iPhone (BLE NET: about 20 to 30 KB/s).
// An app that loads something asks net_online(), not wifi_state(): the board can be online with no WiFi. The sockets, the
// DNS and HTTPS work the same way over both.
#include <stdbool.h>

bool net_online(void);  // true: there is a way to the internet now (cheap: call it in each frame)
