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
bool ble_scan_on_adv(void (*cb)(const ble_adv_t *a))
{
    (void)cb;
    return false;
}
void ble_scan_left(const app_t *a)
{
    (void)a;
}
void ble_scan_trackers(int secs)
{
    (void)secs;
}
#else

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "esp_heap_caps.h"
#include "app.h"       // (app_current: the app that owns the scan)
#include "ble_core.h"  // (the stack)
#include "trktag/trktag.h"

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

// THE RAW REPORTS (tfn/ble_scan.h): the host task puts each report into a ring in PSRAM; the first report into an
// empty ring posts one drain to the app task (app_task_call), which gives all reports to the callback of the app.
// Nothing is polled: no report, no call. The console "ble adv" has its own tap: the host task sorts each report into
// a small table of the trackers heard (trktag.h), and the console task prints it at the end.
#define ADV_Q       128  // the reports in the ring (56 bytes each)
#define TAP_N       24   // the trackers of the table of the console

typedef struct {
    uint8_t addr[6];
    uint8_t kind, near, away;
    int8_t rssi, lo, hi;
    uint32_t n;
} tap_t;

typedef struct {
    ble_adv_t q[ADV_Q];
    tap_t tap[TAP_N];
} adv_mem_t;

static adv_mem_t *s_mem;  // (PSRAM, made at the first use; it stays)
static int s_head, s_count, s_tap_n;
static uint32_t s_drops;
static bool s_posted;  // a drain waits in the inbox of the app task
static void (*s_cb)(const ble_adv_t *a);
static const app_t *s_cb_owner;
static volatile bool s_tap_on;
static const app_t *s_con_owner;  // the scan that the console started (its owner), else NULL
static void adv_drain(void);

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

// the table of the console: one more report of a tracker (the host task, s_lock held)
static void tap_add(const ble_adv_t *a)
{
    const trk_tag_t t = trk_classify(a->data, a->len);
    if (!t.kind) {
        return;
    }
    tap_t *e = NULL;
    for (int i = 0; i < s_tap_n && !e; i++) {
        e = memcmp(s_mem->tap[i].addr, a->addr, 6) ? NULL : &s_mem->tap[i];
    }
    if (!e) {
        if (s_tap_n == TAP_N) {
            return;
        }
        e = &s_mem->tap[s_tap_n++];
        memset(e, 0, sizeof *e);
        memcpy(e->addr, a->addr, 6);
        e->lo = e->hi = a->rssi;
    }
    e->kind = t.kind;
    e->near = t.near;
    e->away = t.away;
    e->rssi = a->rssi;
    e->lo = a->rssi < e->lo ? a->rssi : e->lo;
    e->hi = a->rssi > e->hi ? a->rssi : e->hi;
    e->n++;
}

// a raw report into the ring (the host task); the first one into an empty ring posts the drain
static void adv_push(const ble_addr_t *addr, const uint8_t *data, uint8_t len, int8_t rssi, bool rsp)
{
    if (!s_mem || (!s_cb && !s_tap_on)) {
        return;
    }
    ble_adv_t a = {.addr_type = addr->type, .rssi = rssi, .scan_rsp = rsp, .t_ms = esp_timer_get_time() / 1000};
    memcpy(a.addr, addr->val, 6);
    a.len = len < BLE_ADV_DATA ? len : BLE_ADV_DATA;  // (a longer extended packet: its first 31 bytes)
    memcpy(a.data, data, a.len);
    bool post = false;
    taskENTER_CRITICAL(&s_lock);
    if (s_tap_on) {
        tap_add(&a);
    }
    if (s_cb) {
        if (s_count == ADV_Q) {  // (full: the oldest report goes)
            s_head = (s_head + 1) % ADV_Q;
            s_count--;
            s_drops++;
        }
        s_mem->q[(s_head + s_count) % ADV_Q] = a;
        s_count++;
        post = !s_posted;
        s_posted = true;
    }
    taskEXIT_CRITICAL(&s_lock);
    if (post && !app_task_call(adv_drain)) {
        taskENTER_CRITICAL(&s_lock);
        s_posted = false;  // (the inbox was full: the next report posts again)
        taskEXIT_CRITICAL(&s_lock);
    }
}

// the app task: each report of the ring to the callback of the open app (at most one ring now; more: one more pass)
static void adv_drain(void)
{
    for (int i = 0; i < ADV_Q; i++) {
        ble_adv_t a;
        taskENTER_CRITICAL(&s_lock);
        if (!s_count) {
            s_posted = false;
            taskEXIT_CRITICAL(&s_lock);
            return;
        }
        a = s_mem->q[s_head];
        s_head = (s_head + 1) % ADV_Q;
        s_count--;
        taskEXIT_CRITICAL(&s_lock);
        if (s_cb && s_cb_owner == app_current()) {
            s_cb(&a);
        }
    }
    if (!app_task_call(adv_drain)) {
        taskENTER_CRITICAL(&s_lock);
        s_posted = false;
        taskEXIT_CRITICAL(&s_lock);
    }
}

// one advertising packet or scan response
static void report(const ble_addr_t *addr, const uint8_t *data, uint8_t len, int8_t rssi, bool rsp)
{
    adv_push(addr, data, len, rssi, rsp);
    char name[BLE_SCAN_NAME] = "";
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, data, len) == 0 && f.name && f.name_len) {
        const int n = f.name_len < BLE_SCAN_NAME - 1 ? f.name_len : BLE_SCAN_NAME - 1;
        memcpy(name, f.name, n);
        name[n] = 0;
    }
    heard(addr->val, name, rssi);
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    if (ev->type == BLE_GAP_EVENT_DISC) {
        report(&ev->disc.addr, ev->disc.data, ev->disc.length_data, ev->disc.rssi,
               ev->disc.event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP);
#if CONFIG_BT_NIMBLE_EXT_ADV
    } else if (ev->type == BLE_GAP_EVENT_EXT_DISC) {
        // (with extended advertising, ble_gap_disc runs an extended scan: each report comes here)
        report(&ev->ext_disc.addr, ev->ext_disc.data, ev->ext_disc.length_data, ev->ext_disc.rssi,
               (ev->ext_disc.props & BLE_HCI_ADV_SCAN_RSP_MASK) != 0);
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
    // an active scan: the names that a device sends only in its scan response come too. Passive while the raw reports
    // go to an app or the console: no scan request (less air time, beside the links of the iPhone and the apps)
    struct ble_gap_disc_params p = {
            .itvl = SCAN_ITVL,
            .window = SCAN_WINDOW,
            .filter_policy = BLE_HCI_SCAN_FILT_NO_WL,
            .limited = 0,
            .passive = s_cb || s_tap_on,
            .filter_duplicates = 0,  // (each packet: the signal of each one)
    };
    const int rc = ble_gap_disc(own, BLE_HS_FOREVER, &p, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "scan start failed: %d", rc);
    }
}

// the scan starts again with the mode of now (passive or active), when it runs
static void disc_again(void)
{
    if (s_state == SC_ON && ble_core_ready()) {
        if (ble_gap_disc_active()) {
            ble_gap_disc_cancel();
        }
        disc_start();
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

// the PSRAM of the ring and of the table of the console (the first use)
static bool adv_mem(void)
{
    if (!s_mem) {
        s_mem = heap_caps_calloc(1, sizeof(adv_mem_t), MALLOC_CAP_SPIRAM);
    }
    return s_mem != NULL;
}

bool ble_scan_on_adv(void (*cb)(const ble_adv_t *a))
{
    if (cb && !adv_mem()) {
        return false;
    }
    const bool was = s_cb != NULL;
    taskENTER_CRITICAL(&s_lock);
    s_cb = cb;
    s_cb_owner = cb ? app_current() : NULL;
    s_head = s_count = 0;  // (the reports of before are not for this callback)
    taskEXIT_CRITICAL(&s_lock);
    if (was != (cb != NULL)) {
        disc_again();
    }
    return true;
}

void ble_scan_left(const app_t *a)
{
    if (s_cb && s_cb_owner == a) {
        ble_scan_on_adv(NULL);
    }
}

// the console: the scan for secs, from the app task (ble_core_acquire runs there)
static void con_start(void)
{
    if (s_state == SC_ON) {
        disc_again();  // (the scan of an app: passive now)
    } else if (ble_scan_start("")) {
        s_con_owner = s_owner;
    }
}
static void con_end(void)
{
    if (s_con_owner && s_owner == s_con_owner) {
        ble_scan_stop();  // (the console started it, and no app took it since)
    } else {
        disc_again();  // (the scan of an app: its mode again)
    }
    s_con_owner = NULL;
}

void ble_scan_trackers(int secs)
{
    if (!adv_mem()) {
        ESP_LOGW(TAG, "ble adv: no PSRAM");
        return;
    }
    taskENTER_CRITICAL(&s_lock);
    s_tap_n = 0;
    taskEXIT_CRITICAL(&s_lock);
    s_tap_on = true;
    const uint32_t drops = s_drops;
    if (!app_task_call(con_start)) {
        s_tap_on = false;
        return;
    }
    ESP_LOGI(TAG, "ble adv: listening for %d s", secs);
    vTaskDelay(pdMS_TO_TICKS(secs * 1000));  // (a console command that waits: the reports come by themselves)
    s_tap_on = false;
    app_task_call(con_end);
    tap_t t[TAP_N];
    taskENTER_CRITICAL(&s_lock);
    const int n = s_tap_n;
    memcpy(t, s_mem->tap, sizeof(tap_t) * (size_t)n);
    taskEXIT_CRITICAL(&s_lock);
    ESP_LOGI(TAG, "ble adv: %d tracker%s in %d s (the app ring dropped %u reports)", n, n == 1 ? "" : "s", secs,
             (unsigned)(s_drops - drops));
    for (int i = 0; i < n; i++) {
        const uint8_t *a = t[i].addr;
        ESP_LOGI(TAG, "TRK %-8s %02X:%02X:%02X:%02X:%02X:%02X rssi %d (%d..%d) packets %u%s", trk_name(t[i].kind), a[5],
                 a[4], a[3], a[2], a[1], a[0], t[i].rssi, t[i].lo, t[i].hi, (unsigned)t[i].n,
                 t[i].near   ? " near owner"
                 : t[i].away ? " AWAY FROM OWNER"
                             : "");
    }
}
#endif
