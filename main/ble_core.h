#pragma once
// THE BLE STACK: one NimBLE host and one GATT table for all the parts of the OS that use Bluetooth LE. Each part is a
// user (a bit of BLE_USER_*). The first user starts the stack, the last one stops it (its internal RAM comes back).
// - The GATT table is made at the start of the host: the GAP and GATT services first (their handles never move: a
//   bonded phone keeps its subscription of Service Changed), then the services of each user with a gatt() hook (the
//   gamepad: the HID, the battery, the device info and BLE-MIDI, bt_pad.c; the services of the apps, app_gatt.c).
//   When such a user comes or goes, or its services change (ble_core_refresh), the stack starts again with the new
//   table (the links drop; a bonded host connects again). BLE NET (ble_net.c, CONFIG_TFN_BLE_NET) is no user: its
//   system service is in each table, right after the GAP and GATT services.
// - sync() of each user runs each time the host is ready (after each start); stop() before the host memory goes.
// - NOTHING IS POLLED. The users react to the events of the stack (the GAP events on the host task), to the calls of
//   the parts of the OS that change what they need (the settings, the app manager: ble_core_app_changed), and to
//   one-shot timers: a ble_timer_t runs on the host task (a NimBLE callout), a ble_later_t on the app task (a start or
//   a stop of the stack: app_task_call).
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
    BLE_USER_SHUTTER =
            16,  // the shutter key for the iPhone (ble_shutter.c; the last bit: the others keep their handles)
};

typedef struct {
    bool (*gatt)(void);  // before the host starts: add the GATT services of this user (NULL: none; true = added)
    void (*sync)(void);  // the host is ready (the host task; or the caller when the stack was ready already)
    void (*stop)(void);  // the host task ended: free what gatt() made (NULL: nothing)
    void (*app)(void);   // the open app changed (the app task, while this is a user; NULL: nothing)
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
// main.c (switch_app, the app task): the open app changed. The app() hook of each user runs.
void ble_core_app_changed(void);
// The first start of a user that runs in the background (the iPhone link, the services of the apps) waits for the
// start of the board (the WiFi needs a large block of internal RAM then); after a wake from a deep sleep it starts at
// once (a phone waits). The ms until such a start can be tried (0: now).
#define BLE_BOOT_MS 10000
int ble_core_boot_wait_ms(void);

#if CONFIG_BT_ENABLED
#include "esp_timer.h"
#include "nimble/nimble_npl.h"
struct ble_gap_event;
// The security events of a link of the board as a peripheral ("just works": the board shows no code and takes none):
// BLE_GAP_EVENT_REPEAT_PAIRING (the central forgot the bond: the old one goes, the pairing runs again) and
// BLE_GAP_EVENT_PASSKEY_ACTION (a number comparison is accepted). The return value of the GAP callback; 0 for the
// other events.
int ble_core_sec_event(struct ble_gap_event *ev);

// A ONE-SHOT TIMER ON THE HOST TASK (a NimBLE callout on the default event queue): fn runs there, in order with the
// GAP events. ble_core makes its callout at the first arm in each start of the stack and deletes it at the stop (the
// callouts of NimBLE live in its memory pools). Declare one with BLE_TIMER(fn) in static memory.
typedef struct ble_timer {
    void (*fn)(void);
    struct ble_npl_callout co;
    struct ble_timer *next;  // (the timers made in this start of the stack)
    bool made;
} ble_timer_t;
#define BLE_TIMER(f) {.fn = (f)}
// fn runs on the host task in ms (0: soon); an armed timer starts again. Any task; nothing while the stack is off.
void ble_timer_arm(ble_timer_t *t, uint32_t ms);
void ble_timer_stop(ble_timer_t *t);

// A ONE-SHOT TIMER ON THE APP TASK (an esp_timer that posts fn with app_task_call): for the starts and the stops of the
// stack, which cannot run on the host task. Declare one with BLE_LATER(fn) in static memory.
typedef struct {
    void (*fn)(void);
    esp_timer_handle_t h;
} ble_later_t;
#define BLE_LATER(f) {.fn = (f)}
void ble_later_arm(ble_later_t *l, uint32_t ms);  // (an armed timer starts again)
void ble_later_stop(ble_later_t *l);
#endif
