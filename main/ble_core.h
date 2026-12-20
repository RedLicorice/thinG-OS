#pragma once
// THE BLE STACK: one NimBLE host and one GATT table for all the parts of the OS that use Bluetooth LE. Each part is a
// user (a bit of BLE_USER_*). The first user starts the stack, the last one stops it (its internal RAM comes back).
// - The GATT table is made at the start of the host: the GAP and GATT services first (their handles never move: a
//   bonded phone keeps its subscription of Service Changed), then the services of each user with a gatt() hook (the
//   gamepad: the HID, the battery, the device info and BLE-MIDI, bt_pad.c; the services of the apps, app_gatt.c).
//   When such a user comes or goes, or its services change (ble_core_refresh), the stack starts again with the new
//   table (the links drop; a bonded host connects again).
// - sync() of each user runs each time the host is ready (after each start); stop() before the host memory goes.
// Call ble_core_acquire(), ble_core_release() and ble_core_refresh() from the app task (they can stop and start the
// stack).
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

enum {
    BLE_USER_PAD = 1,   // the gamepad, the keyboard, BLE-MIDI (bt_pad.c)
    BLE_USER_SCAN = 2,  // the scan of an app (ble_scan.c)
    BLE_USER_IOS = 4,   // the iPhone link (ios_link.c)
    BLE_USER_GATT = 8,  // the GATT services of the apps (app_gatt.c)
};

typedef struct {
    bool (*gatt)(void);  // before the host starts: add the GATT services of this user (NULL: none; true = added)
    void (*sync)(void);  // the host is ready (the host task; or the caller when the stack was ready already)
    void (*stop)(void);  // the host task ended: free what gatt() made (NULL: nothing)
    bool gap_own;        // gatt() adds the GAP and GATT services itself (esp_hidd), and stop() takes them away
} ble_user_ops_t;

// Add a user (false: the stack could not start, for example not enough internal RAM)
bool ble_core_acquire(int user, const ble_user_ops_t *ops);
// Take a user away (false: the stack did not stop; it stays on)
bool ble_core_release(int user);
// The services of a user changed: the stack starts again with its new table (false: it did not start)
bool ble_core_refresh(int user);
int ble_core_users(void);   // the users now (BLE_USER_* bits)
bool ble_core_ready(void);  // the host is ready (after sync)
// The first start of a user that runs in the background (the iPhone link, the services of the apps) waits for the
// start of the board (the WiFi needs a large block of internal RAM then); after a wake from a deep sleep it starts at
// once (a phone waits). true = a start can be tried now.
#define BLE_BOOT_MS 10000
bool ble_core_start_ok(int64_t now_ms);

#if CONFIG_BT_ENABLED
struct ble_gap_event;
// The security events of a link of the board as a peripheral ("just works": the board shows no code and takes none):
// BLE_GAP_EVENT_REPEAT_PAIRING (the central forgot the bond: the old one goes, the pairing runs again) and
// BLE_GAP_EVENT_PASSKEY_ACTION (a number comparison is accepted). The return value of the GAP callback; 0 for the
// other events.
int ble_core_sec_event(struct ble_gap_event *ev);
#endif
