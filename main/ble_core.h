#pragma once
// THE BLE STACK: one NimBLE host and one GATT table for all the parts of the OS that use Bluetooth LE. Each part is a
// user (a bit of BLE_USER_*). The first user starts the stack, the last one stops it (its internal RAM comes back).
// - The GATT table is made at the start of the host. A user with a gatt() hook adds its services then (the gamepad:
//   the HID, the battery, the device info and BLE-MIDI; bt_pad.c). When such a user comes or goes while the stack
//   runs, the stack starts again with the new table (the links drop; a bonded host connects again).
// - With no user that has services, the table has only the GAP and GATT services (the iPhone link, the scan of an app).
// - sync() of each user runs each time the host is ready (after each start); stop() before the host memory goes.
// Call ble_core_acquire() and ble_core_release() from the app task (they can stop and start the stack).
#include <stdbool.h>
#include <stdint.h>

enum {
    BLE_USER_PAD = 1,   // the gamepad, the keyboard, BLE-MIDI (bt_pad.c)
    BLE_USER_SCAN = 2,  // the scan of an app (ble_scan.c)
    BLE_USER_IOS = 4,   // the iPhone link (ios_link.c)
};

typedef struct {
    bool (*gatt)(void);  // before the host starts: add the GATT services of this user (NULL: none; true = added)
    void (*sync)(void);  // the host is ready (the host task; or the caller when the stack was ready already)
    void (*stop)(void);  // the host task ended: free what gatt() made (NULL: nothing)
} ble_user_ops_t;

// Add a user (false: the stack could not start, for example not enough internal RAM)
bool ble_core_acquire(int user, const ble_user_ops_t *ops);
// Take a user away (false: the stack did not stop; it stays on)
bool ble_core_release(int user);
int ble_core_users(void);   // the users now (BLE_USER_* bits)
bool ble_core_ready(void);  // the host is ready (after sync)
