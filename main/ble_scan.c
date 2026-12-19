// The scan of the Bluetooth LE devices nearby (see tfn/ble_scan.h). This file starts the NimBLE stack with no GATT
// service and no advertising, scans with the observer role, and keeps a short list of the devices that it heard.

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
void ble_scan_tick(int64_t now_ms)
{
    (void)now_ms;
}
#else

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_bt.h"
#include "esp_heap_caps.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "app.h"     // (app_current: the app that owns the scan)
#include "bt_pad.h"  // (bt_pad_state: the gamepad has the radio)

static const char *TAG = "blescan";

// the internal RAM that the BLE start needs (the same limits as bt_pad.c, where they are measured)
#define SCAN_NEED_FREE  40000
#define SCAN_NEED_BLOCK 16000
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
static const app_t *s_owner;
static int64_t s_gone_at;
static void (*s_old_sync)(void);  // (the sync callback of the stack before the scan: it comes back at the stop)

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

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        char name[BLE_SCAN_NAME] = "";
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) == 0 && f.name && f.name_len) {
            const int n = f.name_len < BLE_SCAN_NAME - 1 ? f.name_len : BLE_SCAN_NAME - 1;
            memcpy(name, f.name, n);
            name[n] = 0;
        }
        heard(ev->disc.addr.val, name, ev->disc.rssi);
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

static void on_sync(void)
{
    disc_start();
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

bool ble_scan_start(const char *name_prefix)
{
    s_owner = app_current();
    s_gone_at = 0;
    strlcpy(s_prefix, name_prefix ? name_prefix : "", sizeof(s_prefix));
    taskENTER_CRITICAL(&s_lock);
    s_n = 0;
    taskEXIT_CRITICAL(&s_lock);
    if (s_state == SC_ON) {
        return true;
    }
    if (bt_pad_state() != PAD_OFF && bt_pad_state() != PAD_FAILED) {
        ESP_LOGW(TAG, "the radio is busy: the BLE gamepad runs");
        return false;
    }
    const size_t ifree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t iblock = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (ifree < SCAN_NEED_FREE || iblock < SCAN_NEED_BLOCK) {
        ESP_LOGE(TAG, "no start: internal RAM %u free, %u in the largest block", (unsigned)ifree, (unsigned)iblock);
        return false;
    }
    esp_err_t err = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
    esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        err = esp_bt_controller_init(&cfg);
    }
    if (err == ESP_OK) {
        err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    }
    if (err == ESP_OK) {
        err = esp_nimble_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "BLE start failed: %s", esp_err_to_name(err));
        return false;
    }
    s_old_sync = ble_hs_cfg.sync_cb;
    ble_hs_cfg.sync_cb = on_sync;
    s_state = SC_ON;
    nimble_port_freertos_init(host_task);
    ESP_LOGI(TAG, "scan started (prefix \"%s\"): internal RAM %u free", s_prefix,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return true;
}

void ble_scan_stop(void)
{
    if (s_state != SC_ON) {
        return;
    }
    s_state = SC_OFF;  // (first: the end of the scan does not start it again)
    ble_gap_disc_cancel();
    const int e1 = nimble_port_stop();
    const esp_err_t e2 = e1 == 0 ? nimble_port_deinit() : ESP_FAIL;
    ble_hs_cfg.sync_cb = s_old_sync;
    if (e1 != 0 || e2 != ESP_OK) {
        ESP_LOGE(TAG, "BLE stop failed: host %d, deinit %d", e1, (int)e2);
        return;
    }
    ESP_LOGI(TAG, "scan stopped: internal RAM %u free",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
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

void ble_scan_tick(int64_t now_ms)
{
    if (s_state != SC_ON) {
        return;
    }
    if (app_current() == s_owner) {
        s_gone_at = 0;
        return;
    }
    // (2 s: a quick switch between apps does not stop the scan)
    if (!s_gone_at) {
        s_gone_at = now_ms;
    } else if (now_ms - s_gone_at >= 2000) {
        s_gone_at = 0;
        ble_scan_stop();
    }
}
#endif
