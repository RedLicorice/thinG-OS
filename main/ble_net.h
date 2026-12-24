#pragma once
// BLE NET (CONFIG_TFN_BLE_NET): an IPv4 link to the companion app of the bonded iPhone over Bluetooth LE. A system GATT
// service (not the service of an app: it is in the table whenever the BLE stack runs) carries a byte stream each way
// (the wire format: ble_net_wire.h), and a network interface of lwIP takes its IP packets: the board is 10.77.0.2/30,
// the phone 10.77.0.1 (the gateway and the DNS server), MTU 1280. The sockets of the apps, the web server (behind the
// web password, as on the WiFi) and the console use it with no change. Only the bonded iPhone (ios_link.c) may use
// it, on an encrypted link. With the option off, the functions below are empty and nothing of it is in the build.
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#if CONFIG_TFN_BLE_NET
// ble_core.c: the service into the GATT table (before the host starts; after the GAP and GATT services)
bool ble_net_gatt(void);
// ble_core.c: the host is ready (the host task, after each start of the stack)
void ble_net_sync(void);
// ble_core.c: the host task ended (the stop of the stack)
void ble_net_stop(void);
// ble_core.c: the open app changed (the app task): a STATE frame to the phone
void ble_net_app_changed(void);
// ios_link.c: IP frames flow now (the short connection interval of 15 ms; the host task)
bool ble_net_busy(void);
// the default route goes over BLE NET now: the board is online with no WiFi (net.c; any task)
bool ble_net_routed(void);
// console "ble net ...": the state, and an HTTP GET through the routes of the board (a test of the link)
void ble_net_console(const char *a, const char *b);
#define BLE_NET_USAGE " | ble net [get http://host/path]"
#else
#define BLE_NET_USAGE ""
static inline bool ble_net_gatt(void)
{
    return false;
}
static inline void ble_net_sync(void)
{
}
static inline void ble_net_stop(void)
{
}
static inline void ble_net_app_changed(void)
{
}
static inline bool ble_net_busy(void)
{
    return false;
}
static inline bool ble_net_routed(void)
{
    return false;
}
#endif
