#pragma once
// THE SERVICES OF THE APPS (CONFIG_TFN_APP_GATT): the OS part of tfn/gatt.h (the API of the apps). app_gatt.c puts the
// GATT service of each installed app with "gatt=" in its manifest (and the class "ble.gatt") into the table of the BLE
// stack (a user of ble_core.h), advertises it (ble_adv.h), and gives the writes and the notifications to the open app.
// With the option off, the functions below are empty and nothing of it is in the build.
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"
#include "tfn/gatt.h"

#define GATT_UUIDS 3  // the service, rx and tx

#if CONFIG_TFN_APP_GATT
// The value of "gatt=" of a manifest ("<service>,<rx>,<tx>,<open 1|0>", the UUIDs in their text form): the UUIDs into
// uuid (16 bytes each, NimBLE order). 0 = none or not valid, 1 = an encrypted link, 2 = open.
uint8_t app_gatt_parse(const char *v, uint8_t uuid[GATT_UUIDS][16]);
void app_gatt_apps_changed(void);    // tfn_scan.c (the app task): the list of the installed apps changed
void app_gatt_host_ready(void);      // ble_core.c: the host is ready (the store of the last table)
void app_gatt_left(const char *id);  // tfn_left: the app closes (its callback goes, before its code is freed)
// power.c (the app task, CONFIG_TFN_IOS_REST_ON_BATTERY): true = the services stop; false = they come back
void app_gatt_rest(bool on);
#else
static inline void app_gatt_apps_changed(void)
{
}
static inline void app_gatt_host_ready(void)
{
}
static inline void app_gatt_left(const char *id)
{
    (void)id;
}
static inline void app_gatt_rest(bool on)
{
    (void)on;
}
#endif
