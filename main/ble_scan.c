// The scan of the Bluetooth LE devices nearby (see tfn/ble_scan.h). This file is a user of the NimBLE stack
// (ble_core.c: the stack starts with the first user), scans with the observer role, and keeps a short list of the
// devices that it heard. The scan runs beside the other users (the gamepad, the iPhone link).

#include "sdkconfig.h"
#include <string.h>
#include "ble_scan.h"

#if !CONFIG_BT_ENABLED || !CONFIG_BT_NIMBLE_ROLE_OBSERVER
// ---------------------------------------------------------------- no Bluetooth, or no observer role in this build
bool ble_scan_start(const char *name_prefix)
{
    (void)name_prefix;
    return false;
}
void ble_scan_stop(void)
{
}
bool ble_scan_on(void)
{
    return false;
}
int ble_scan_get(ble_seen_t *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}
#else

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "app.h"       // (app_current: the app that owns the scan)
#include "ble_core.h"  // (the stack)

static const char *TAG = "blescan";

// the scan timing (units of 0.625 ms): a window of 30 ms each 50 ms leaves air time for the WiFi
#define SCAN_ITVL   80
#define SCAN_WINDOW 48

enum {
    SC_OFF,
    SC_ON,
};
static volatile int s_state = SC_OFF;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static ble_seen_t s_seen[BLE_SCAN_MAX];
static int s_n;
static char s_prefix[BLE_SCAN_NAME];
static const app_t *s_owner;  // the app that started the scan (scan_gone stops it after that app)
static void scan_gone(void);
static ble_later_t s_gone_l = BLE_LATER(scan_gone);  // (the app task: 2 s after the owning app closed)

// One packet: the device of this address gets the signal, and the name when the packet has one.
static void heard(const uint8_t addr[6], const char *name, int8_t rssi)
{
    const int64_t now = esp_timer_get_time() / 1000;
    taskENTER_CRITICAL(&s_lock);
    int k = -1;
    for (int i = 0; i < s_n; i++) {
        if (!memcmp(s_seen[i].addr, addr, 6)) {
            k = i;
            break;
        }
    }
    // a new device: only with a name that fits the prefix (a packet with no name only updates a known device)
    const bool fits = name[0] && !strncmp(name, s_prefix, strlen(s_prefix));
    if (k < 0 && (fits || (!s_prefix[0] && !name[0]))) {
        if (s_n < BLE_SCAN_MAX) {
            k = s_n++;
        } else {
            k = 0;  // (the one heard the longest time ago goes)
            for (int i = 1; i < s_n; i++) {
                if (s_seen[i].seen_ms < s_seen[k].seen_ms) {
                    k = i;
                }
            }
        }
        memset(&s_seen[k], 0, sizeof(s_seen[k]));
        memcpy(s_seen[k].addr, addr, 6);
    }
    if (k >= 0) {
        if (name[0]) {
            strlcpy(s_seen[k].name, name, sizeof(s_seen[k].name));
        }
        s_seen[k].rssi = rssi;
        s_seen[k].seen_ms = now;
        s_seen[k].packets++;
    }
    taskEXIT_CRITICAL(&s_lock);
}

static void disc_start(void);

// one advertising packet or scan response
static void report(const uint8_t addr[6], const uint8_t *data, uint8_t len, int8_t rssi)
{
    char name[BLE_SCAN_NAME] = "";
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, data, len) == 0 && f.name && f.name_len) {
        const int n = f.name_len < BLE_SCAN_NAME - 1 ? f.name_len : BLE_SCAN_NAME - 1;
        memcpy(name, f.name, n);
        name[n] = 0;
    }
    heard(addr, name, rssi);
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        report(ev->disc.addr.val, ev->disc.data, ev->disc.length_data, ev->disc.rssi);
#if CONFIG_BT_NIMBLE_EXT_ADV
    } else if (ev->type == BLE_GAP_EVENT_EXT_DISC) {
        // (with extended advertising, ble_gap_disc runs an extended scan: each report comes here)
        report(ev->ext_disc.addr.val, ev->ext_disc.data, ev->ext_disc.length_data, ev->ext_disc.rssi);
#endif
    } else if (ev->type == BLE_GAP_EVENT_DISC_COMPLETE && s_state == SC_ON) {
        disc_start();  // (the controller ended the scan: it goes on)
    }
    return 0;
}

static void disc_start(void)
{
    uint8_t own;
    if (ble_hs_util_ensure_addr(0) != 0 || ble_hs_id_infer_auto(0, &own) != 0) {
        ESP_LOGE(TAG, "no BLE address");
        return;
    }
    // an active scan: the names that a device sends only in its scan response come too
    struct ble_gap_disc_params p = {
            .itvl = SCAN_ITVL,
            .window = SCAN_WINDOW,
            .filter_policy = BLE_HCI_SCAN_FILT_NO_WL,
            .limited = 0,
            .passive = 0,
            .filter_duplicates = 0,  // (each packet: the signal of each one)
    };
    const int rc = ble_gap_disc(own, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "scan start failed: %d", rc);
    }
}

// the host is ready (each start of the stack): the scan starts
static void on_sync(void)
{
    if (s_state == SC_ON) {
        disc_start();
    }
}
// the open app changed (the app task): the scan stops 2 s after the app that started it (a quick switch between apps
// does not stop it)
static void scan_app(void)
{
    if (app_current() == s_owner) {
        ble_later_stop(&s_gone_l);
    } else {
        ble_later_arm(&s_gone_l, 2000);
    }
}
static void scan_gone(void)
{
    if (app_current() != s_owner) {
        ble_scan_stop();
    }
}

static const ble_user_ops_t SCAN_OPS = {.sync = on_sync, .app = scan_app};

bool ble_scan_start(const char *name_prefix)
{
    s_owner = app_current();
    ble_later_stop(&s_gone_l);
    strlcpy(s_prefix, name_prefix ? name_prefix : "", sizeof(s_prefix));
    taskENTER_CRITICAL(&s_lock);
    s_n = 0;
    taskEXIT_CRITICAL(&s_lock);
    if (s_state == SC_ON) {
        return true;
    }
    s_state = SC_ON;  // (first: the sync of the stack starts the scan)
    if (!ble_core_acquire(BLE_USER_SCAN, &SCAN_OPS)) {
        s_state = SC_OFF;
        return false;
    }
    ESP_LOGI(TAG, "scan started (prefix \"%s\")", s_prefix);
    return true;
}

void ble_scan_stop(void)
{
    if (s_state != SC_ON) {
        return;
    }
    s_state = SC_OFF;  // (first: the end of the scan does not start it again)
    if (ble_gap_disc_active()) {
        ble_gap_disc_cancel();
    }
    ble_core_release(BLE_USER_SCAN);
    ESP_LOGI(TAG, "scan stopped");
}

bool ble_scan_on(void)
{
    return s_state == SC_ON;
}

int ble_scan_get(ble_seen_t *out, int max)
{
    taskENTER_CRITICAL(&s_lock);
    const int n = s_n < max ? s_n : max;
    if (out && n > 0) {
        memcpy(out, s_seen, sizeof(ble_seen_t) * (size_t)n);
    }
    taskEXIT_CRITICAL(&s_lock);
    return out ? n : 0;
}
#endif
