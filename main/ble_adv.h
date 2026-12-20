#pragma once
// THE ADVERTISING OF THE BACKGROUND USERS of the BLE stack (ble_core.h): the iPhone link (ios_link.c) and the services
// of the apps (app_gatt.c). They share one legacy advertising set, connectable, with the public address of the board
// (NimBLE has no other set while CONFIG_BT_NIMBLE_EXT_ADV is off, and the apps call the legacy advertising API).
// - Each user gives its part: the bytes of its packet and of its scan response, and its interval. One part
//   advertises alone. Two parts take turns of ADV_TURN_MS (the solicitation of ANCS, a 128-bit UUID of an app and the
//   name do not fit in the 31 + 31 bytes together).
// - After a connection the set starts again while a connection is free (CONFIG_BT_NIMBLE_MAX_CONNECTIONS).
// - Another advertiser (the gamepad of bt_pad.c, an app with the "ble" class) goes first: the set waits for its end.
// - The links that the set makes get the security events here (ble_core_sec_event); the users get the other GAP
//   events with a listener (ble_gap_event_listener_register).
// The calls run on the app task (ble_adv_tick: main.c, each pass).
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#define ADV_TURN_MS 1000

enum {
    ADV_PART_IOS,   // the iPhone link: the solicitation of ANCS (a new pairing), the name
    ADV_PART_GATT,  // the services of the apps: the UUID of a service, the manufacturer data, the name
    ADV_PARTS
};

typedef struct {
    uint8_t adv[31], rsp[31];  // the packet and the scan response (ble_hs_adv_set_fields)
    uint8_t adv_n, rsp_n;
    uint16_t itvl_min, itvl_max;  // units of 0.625 ms
} ble_adv_part_t;

#if CONFIG_TFN_IOS_LINK || CONFIG_TFN_APP_GATT
// The part of a user (NULL: none). The set starts again only when the part changed.
void ble_adv_set(int part, const ble_adv_part_t *p);
void ble_adv_tick(int64_t now_ms);
// all the connections of the stack are in use (no central can connect now)
bool ble_adv_full(void);
// the name of the board in the advertising and in the GAP service: the name of FRIENDS, else "TFN"
const char *ble_adv_name(void);
#else
static inline void ble_adv_tick(int64_t now_ms)
{
    (void)now_ms;
}
#endif
