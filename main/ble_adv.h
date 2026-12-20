#pragma once
// THE ADVERTISING OF THE BACKGROUND USERS of the BLE stack (ble_core.h): the iPhone link (ios_link.c) and the services
// of the apps (app_gatt.c). Each user has its part: the bytes of its packet and of its scan response, and its interval.
// The solicitation of ANCS, a 128-bit UUID of an app and the name do not fit in the 31 + 31 bytes together, so each
// part has its own advertising set (NimBLE extended advertising, CONFIG_BT_NIMBLE_EXT_ADV: the instance 1 for the
// iPhone link, 2 for the apps; the instance 0 is the legacy API of the gamepad and the apps, ble_core.c). The sets use
// legacy PDUs (connectable, scannable, the public address of the board): each scanner sees them as before. They run at
// the same time.
// - A set (re)starts when its part is set or changes (ble_adv_set), at each start of the host, and after the end of
//   the set (a connection that it made, a disconnection that frees a connection), on the host task.
// - No set runs while all the connections are in use (CONFIG_BT_NIMBLE_MAX_CONNECTIONS), or while the gamepad has the
//   radio (it advertises on the instance 0).
// - The links that a set makes get the security events here (ble_core_sec_event); the users get the other GAP
//   events with a listener (ble_gap_event_listener_register).
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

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
// The part of a user (NULL: none): its set starts again when the part changed (any task).
void ble_adv_set(int part, const ble_adv_part_t *p);
// all the connections of the stack are in use (no central can connect now)
bool ble_adv_full(void);
// the name of the board in the advertising and in the GAP service: the name of FRIENDS, else "TFN"
const char *ble_adv_name(void);
// ble_core.c: the host is ready (the sets start) / the host task ended
void ble_adv_host_sync(void);
void ble_adv_host_stop(void);
#endif
