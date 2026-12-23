// The one owner of the NimBLE stack (see ble_core.h): the controller, the host task, the GATT table and the bonds.
// The gamepad (bt_pad.c), the scan of the apps (ble_scan.c), the iPhone link (ios_link.c) and the services of the
// apps (app_gatt.c) are its users.

#include "sdkconfig.h"
#include "ble_core.h"
#if !CONFIG_BT_ENABLED
// ---------------------------------------------------------------- no Bluetooth (the Tab5: the ESP32-P4 has no radio)
bool ble_core_acquire(int user, const ble_user_ops_t *ops)
{
    (void)user;
    (void)ops;
    return false;
}
bool ble_core_release(int user)
{
    (void)user;
    return true;
}
bool ble_core_refresh(int user)
{
    (void)user;
    return false;
}
int ble_core_users(void)
{
    return 0;
}
bool ble_core_ready(void)
{
    return false;
}
int ble_core_boot_wait_ms(void)
{
    return 0;
}
void ble_core_app_changed(void)
{
}
#else
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_sleep.h"
#include "esp_bt.h"
#include "esp_heap_caps.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "app.h"  // (app_task_call: ble_later_t)
#include "ble_adv.h"
#include "app_gatt.h"
#include "ble_shutter.h"
#include "ble_net.h"

static const char *TAG = "ble";

#define BLE_NEED_FREE 40000  // the internal RAM that the BLE start needs (measured: see stack_start)
#define BLE_NEED_BLOCK                                                                                                 \
    16000                      // (a start with a block of 21504 bytes works on ESP-IDF 6.1. After a stop
                               // the largest block can be only 17-19 KB, so a limit of 21000 or more refuses
                               // the second start. 4 starts with a block of 17408 bytes worked on a 3.49
                               // board, with no failed memory request in the log (main.c alloc_failed))
#define BLE_SYNC_WAIT_MS 2500  // more than the 2 s that NimBLE waits for an answer of the controller
#define N_USERS          5

static const ble_user_ops_t *s_ops[N_USERS];
static volatile int s_users;  // the users now
static int s_run;             // the users of the stack that runs (their stop() runs at its stop)
static int s_gatt;            // the users whose services are in the table of the stack that runs
static bool s_gap_own;        // a user added the GAP and GATT services (esp_hidd): its stop() takes them away
static volatile bool s_up;    // the stack runs
static volatile bool s_ready;
static SemaphoreHandle_t s_tmx;  // the list of the timers (ble_timer_t)
static StaticSemaphore_t s_tmx_buf;
static ble_timer_t *s_timers;  // the timers made in this start of the stack
static bool s_tok;             // the default event queue of the host exists: a timer can be made

void ble_store_config_init(void);
int ble_gatts_conn_can_alloc(void);  // (NimBLE, not in a public header: see stack_stop)

static int slot(int user)
{
    return __builtin_ctz((unsigned)user);
}

static void on_sync(void)
{
    s_ready = true;
    ESP_LOGI(TAG, "host ready: users 0x%x", s_users);
    for (int i = 0; i < N_USERS; i++) {
        if ((s_run & (1 << i)) && s_ops[i] && s_ops[i]->sync) {
            s_ops[i]->sync();
        }
    }
#if CONFIG_TFN_IOS_LINK || CONFIG_TFN_APP_GATT
    ble_adv_host_sync();  // (the advertising of the parts that the users set)
#endif
    app_gatt_host_ready();  // (the bonded centrals learn that the last services of the apps went)
    ble_shutter_host_ready();
    ble_net_sync();
}

static void on_reset(int reason)
{
    s_ready = false;
    ESP_LOGW(TAG, "host reset: %d", reason);
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

static size_t ifree(void)
{
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
static size_t iblock(void)
{
    return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

// The GATT table: the GAP and GATT services first (a user that adds them itself goes first), then the services of the
// other users (the order of their bits)
static void add_services(void)
{
    s_gatt = 0;
    s_gap_own = false;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < N_USERS; i++) {
            const ble_user_ops_t *o = s_ops[i];
            if (!(s_run & (1 << i)) || !o || !o->gatt || o->gap_own != (pass == 0)) {
                continue;
            }
            if (o->gatt()) {
                s_gatt |= 1 << i;
                s_gap_own |= o->gap_own;
            }
        }
        if (pass == 0 && !s_gap_own) {
            ble_svc_gap_init();
            ble_svc_gatt_init();
        }
        if (pass == 0) {
            ble_net_gatt();  // (BLE NET: a system service, in each table; its handles do not move with the apps)
        }
    }
}

static bool stack_start(void)
{
    // The BLE controller needs internal RAM (blocks up to 30 KB). With too little, its start ends in an assert and
    // the board restarts (seen with the WiFi, the VPN and the web server on): then no start.
    ESP_LOGI(TAG, "BLE start (users 0x%x): internal RAM %u free (%u min), %u in the largest block", s_users,
             (unsigned)ifree(), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)iblock());
    if (ifree() < BLE_NEED_FREE || iblock() < BLE_NEED_BLOCK) {
        ESP_LOGE(TAG, "BLE start stopped: not enough internal RAM (need %u free and a block of %u)", BLE_NEED_FREE,
                 BLE_NEED_BLOCK);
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
    if (!s_tmx) {
        s_tmx = xSemaphoreCreateMutexStatic(&s_tmx_buf);
    }
    s_tok = true;  // (the default event queue exists now: the timers of the users can be made)
    // "just works" pairing with a bond: the board shows no code and takes none
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ID | BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ID | BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sync_cb = on_sync;  // (a gatt() hook can chain its own: esp_hidd does)
    ble_hs_cfg.reset_cb = on_reset;
    s_run = s_users;
    add_services();
    ble_store_config_init();
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    s_up = true;
    nimble_port_freertos_init(host_task);
    ESP_LOGI(TAG, "BLE started: internal RAM %u free, %u in the largest block", (unsigned)ifree(), (unsigned)iblock());
    return true;
}

// ---------------------------------------------------------------- the timers of the users (ble_core.h)
static void timer_fire(struct ble_npl_event *ev)
{
    const ble_timer_t *t = ble_npl_event_get_arg(ev);
    t->fn();
}

void ble_timer_arm(ble_timer_t *t, uint32_t ms)
{
    if (!s_tmx) {
        return;  // (the stack never started)
    }
    xSemaphoreTake(s_tmx, portMAX_DELAY);
    if (s_tok && !t->made) {
        ble_npl_callout_init(&t->co, nimble_port_get_dflt_eventq(), timer_fire, t);
        t->made = true;
        t->next = s_timers;
        s_timers = t;
    }
    if (t->made) {
        ble_npl_callout_reset(&t->co, ble_npl_time_ms_to_ticks32(ms));
    }
    xSemaphoreGive(s_tmx);
}

void ble_timer_stop(ble_timer_t *t)
{
    if (!s_tmx) {
        return;
    }
    xSemaphoreTake(s_tmx, portMAX_DELAY);
    if (t->made) {
        ble_npl_callout_stop(&t->co);
    }
    xSemaphoreGive(s_tmx);
}

// the stop of the stack (after the host task ended): the callouts go back to the pools of NimBLE
static void timers_drop(void)
{
    xSemaphoreTake(s_tmx, portMAX_DELAY);
    s_tok = false;
    for (ble_timer_t *t = s_timers; t; t = t->next) {
        ble_npl_callout_stop(&t->co);
    }
    for (ble_timer_t *t = s_timers; t; t = t->next) {
        ble_npl_callout_deinit(&t->co);
        t->made = false;
    }
    s_timers = NULL;
    xSemaphoreGive(s_tmx);
}

static void later_fire(void *arg)
{
    const ble_later_t *l = arg;
    app_task_call(l->fn);
}

void ble_later_arm(ble_later_t *l, uint32_t ms)
{
    if (!l->h) {
        const esp_timer_create_args_t a = {.callback = later_fire, .arg = l, .name = "blelater"};
        if (esp_timer_create(&a, &l->h) != ESP_OK) {
            ESP_LOGE(TAG, "no timer for a delayed action");
            return;
        }
    }
    esp_timer_stop(l->h);
    esp_timer_start_once(l->h, (uint64_t)ms * 1000);
}

void ble_later_stop(ble_later_t *l)
{
    if (l->h) {
        esp_timer_stop(l->h);
    }
}

// all the advertising of the board (each instance)
static void adv_stop_all(void)
{
#if CONFIG_BT_NIMBLE_EXT_ADV
    for (int i = 0; i < BLE_ADV_INSTANCES; i++) {
        if (ble_gap_ext_adv_active(i)) {
            ble_gap_ext_adv_stop(i);
        }
    }
#else
    if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
#endif
}

static bool stack_stop(void)
{
    const int64_t t0 = esp_timer_get_time();
    const size_t in0 = ifree();
    // A stop in the start of the host (a second user with services came 2 ms after the first one) frees the timer of
    // NimBLE that the start uses next: a LoadProhibited panic in ble_hs_timer_sched(). The start takes about 25 ms.
    while (!s_ready) {
        if (esp_timer_get_time() - t0 > BLE_SYNC_WAIT_MS * 1000) {
            ESP_LOGE(TAG, "BLE stop failed: the host is not ready (the stack stays on)");
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    s_ready = false;
    adv_stop_all();
    if (ble_gap_disc_active()) {
        ble_gap_disc_cancel();
    }
    // 1. the host: it ends the links and its task (the GATT data is still good for the events of the links)
    const int e1 = nimble_port_stop();
    if (e1 != 0) {
        ESP_LOGE(TAG, "BLE stop failed: host %d (the stack stays on)", e1);
        s_ready = true;
        return false;
    }
    timers_drop();  // (the host task ended: no callout runs any more)
#if CONFIG_TFN_IOS_LINK || CONFIG_TFN_APP_GATT
    ble_adv_host_stop();
#endif
    // 2. the services. (ESP-IDF 6.1 bug: ble_gatts_stop() frees the GATT block of BLE_STATIC_TO_DYNAMIC and sets it
    // to NULL; nimble_port_deinit() calls ble_gatts_stop() again and reads through the NULL pointer: a LoadProhibited
    // panic. ble_gatts_conn_can_alloc() makes a new empty block for that second stop.)
    for (int i = 0; i < N_USERS; i++) {
        if ((s_run & (1 << i)) && s_ops[i] && s_ops[i]->stop) {
            s_ops[i]->stop();  // (esp_hidd_dev_deinit: it stops the GATT server and its services)
        }
    }
    ble_net_stop();
    if (!s_gap_own) {
        ble_gatts_stop();
        ble_svc_gatt_deinit();
        ble_svc_gap_deinit();
    }
    ble_gatts_conn_can_alloc();
    // 3. the host memory and the controller
    const esp_err_t e2 = nimble_port_deinit();
    s_run = s_gatt = 0;
    s_gap_own = false;
    if (e2 != ESP_OK) {
        ESP_LOGE(TAG, "BLE stop failed: deinit %d", (int)e2);
        return false;
    }
    s_up = false;
    ESP_LOGI(TAG, "BLE stopped in %d ms: internal RAM %u -> %u free, %u in the largest block",
             (int)((esp_timer_get_time() - t0) / 1000), (unsigned)in0, (unsigned)ifree(), (unsigned)iblock());
    return true;
}

// the stack starts again with the table of the users now (a user with services came or went)
static bool restart(void)
{
    ESP_LOGI(TAG, "the GATT table changes (users 0x%x): the stack starts again", s_users);
    if (!stack_stop()) {
        return false;
    }
    return stack_start();
}

bool ble_core_acquire(int user, const ble_user_ops_t *ops)
{
    const int i = slot(user);
    s_ops[i] = ops;
    if (s_users & user) {
        return s_up;
    }
    s_users |= user;
    if (!s_up) {
        if (!stack_start()) {
            s_users &= ~user;
            return false;
        }
        return true;
    }
    if (ops && ops->gatt) {
        if (!restart()) {
            s_users &= ~user;
            if (!s_up && s_users) {
                stack_start();  // (the others go on with their table)
            }
            return false;
        }
        return true;
    }
    s_run |= user;
    if (s_ready && ops && ops->sync) {
        ops->sync();
    }
    return true;
}

bool ble_core_release(int user)
{
    if (!(s_users & user)) {
        return true;
    }
    s_users &= ~user;
    if (!s_up) {
        return true;
    }
    if (!s_users) {
        return stack_stop();
    }
    if (s_gatt & user) {
        return restart();
    }
    s_run &= ~user;
    return true;
}

bool ble_core_refresh(int user)
{
    if (!s_up || !(s_users & user)) {
        return false;
    }
    return restart();
}

int ble_core_users(void)
{
    return s_users;
}

bool ble_core_ready(void)
{
    return s_ready;
}

int ble_core_boot_wait_ms(void)
{
    static int s_woke = -1;
    if (s_woke < 0) {
        s_woke = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
    }
    const int64_t up = esp_timer_get_time() / 1000;
    return s_woke || up >= BLE_BOOT_MS ? 0 : (int)(BLE_BOOT_MS - up);
}

void ble_core_app_changed(void)
{
    ble_net_app_changed();
    for (int i = 0; i < N_USERS; i++) {
        if ((s_users & (1 << i)) && s_ops[i] && s_ops[i]->app) {
            s_ops[i]->app();
        }
    }
}

int ble_core_sec_event(struct ble_gap_event *ev)
{
    struct ble_gap_conn_desc d;
    switch (ev->type) {
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // the central forgot the old bond and pairs again: the old bond goes
        ESP_LOGI(TAG, "a central pairs again: its old bond goes");
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &d) == 0) {
            ble_store_util_delete_peer(&d.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        // "just works": a number comparison that the central asks for is accepted
        if (ev->passkey.params.action == BLE_SM_IOACT_NUMCMP) {
            struct ble_sm_io io = {.action = BLE_SM_IOACT_NUMCMP, .numcmp_accept = 1};
            ble_sm_inject_io(ev->passkey.conn_handle, &io);
        }
        return 0;
    default:
        return 0;
    }
}
#if CONFIG_BT_NIMBLE_EXT_ADV
// ---------------------------------------------------------------- the legacy advertising API on the instance 0
// With CONFIG_BT_NIMBLE_EXT_ADV the legacy advertising functions of NimBLE only return BLE_HS_ENOTSUP. The gamepad,
// BLE-MIDI (bt_pad.c) and the apps with the class "ble" (the ABI table) call them: main/CMakeLists.txt links those
// calls here (--wrap), and these functions run them on the advertising instance 0 with legacy PDUs (ble_adv.c has the
// instances 1 and 2). The data waits here until the start (an instance takes its data only after its configuration).
int __wrap_ble_gap_adv_set_data(const uint8_t *data, int n);
int __wrap_ble_gap_adv_rsp_set_data(const uint8_t *data, int n);
int __wrap_ble_gap_adv_set_fields(const struct ble_hs_adv_fields *f);
int __wrap_ble_gap_adv_rsp_set_fields(const struct ble_hs_adv_fields *f);
int __wrap_ble_gap_adv_start(uint8_t own, const ble_addr_t *direct, int32_t duration_ms,
                             const struct ble_gap_adv_params *ap, ble_gap_event_fn *cb, void *arg);
int __wrap_ble_gap_adv_stop(void);
int __wrap_ble_gap_adv_active(void);

static uint8_t s_ld[2][BLE_HS_ADV_MAX_SZ];  // the packet and the scan response
static uint8_t s_ld_n[2];

static int legacy_push(int k)
{
    struct os_mbuf *om = ble_hs_mbuf_from_flat(s_ld[k], s_ld_n[k]);
    if (!om) {
        return BLE_HS_ENOMEM;
    }
    return k ? ble_gap_ext_adv_rsp_set_data(0, om) : ble_gap_ext_adv_set_data(0, om);  // (they take om)
}

static int legacy_data(int k, const uint8_t *data, int n)
{
    if (n < 0 || n > BLE_HS_ADV_MAX_SZ || (!data && n)) {
        return BLE_HS_EINVAL;
    }
    if (n) {
        memcpy(s_ld[k], data, (size_t)n);
    }
    s_ld_n[k] = (uint8_t)n;
    return ble_gap_ext_adv_active(0) ? legacy_push(k) : 0;
}

static int legacy_fields(int k, const struct ble_hs_adv_fields *f)
{
    uint8_t b[BLE_HS_ADV_MAX_SZ];
    uint8_t n = 0;
    const int rc = ble_hs_adv_set_fields(f, b, &n, sizeof b);
    return rc ? rc : legacy_data(k, b, n);
}

int __wrap_ble_gap_adv_set_data(const uint8_t *data, int n)
{
    return legacy_data(0, data, n);
}
int __wrap_ble_gap_adv_rsp_set_data(const uint8_t *data, int n)
{
    return legacy_data(1, data, n);
}
int __wrap_ble_gap_adv_set_fields(const struct ble_hs_adv_fields *f)
{
    return legacy_fields(0, f);
}
int __wrap_ble_gap_adv_rsp_set_fields(const struct ble_hs_adv_fields *f)
{
    return legacy_fields(1, f);
}

int __wrap_ble_gap_adv_start(uint8_t own, const ble_addr_t *direct, int32_t duration_ms,
                             const struct ble_gap_adv_params *ap, ble_gap_event_fn *cb, void *arg)
{
    if (!ap) {
        return BLE_HS_EINVAL;
    }
    if (ble_gap_ext_adv_active(0)) {
        return BLE_HS_EALREADY;
    }
    // (the legacy PDUs: ADV_IND, ADV_DIRECT_IND, ADV_SCAN_IND with a scan response, else ADV_NONCONN_IND)
    const bool dir = ap->conn_mode == BLE_GAP_CONN_MODE_DIR;
    struct ble_gap_ext_adv_params p = {
            .legacy_pdu = 1,
            .connectable = ap->conn_mode != BLE_GAP_CONN_MODE_NON,
            .scannable = !dir && (ap->conn_mode == BLE_GAP_CONN_MODE_UND || s_ld_n[1]),
            .directed = dir,
            .high_duty_directed = dir && ap->high_duty_cycle,
            .itvl_min = ap->itvl_min,
            .itvl_max = ap->itvl_max,
            .channel_map = ap->channel_map,
            .filter_policy = ap->filter_policy,
            .own_addr_type = own,
            .primary_phy = BLE_HCI_LE_PHY_1M,
            .secondary_phy = BLE_HCI_LE_PHY_1M,
            .tx_power = 127,  // (no preference: the default power of the controller, as the legacy advertising)
    };
    if (dir && direct) {
        p.peer = *direct;
    }
    int rc = ble_gap_ext_adv_configure(0, &p, NULL, cb, arg);
    if (rc == 0 && !dir) {
        rc = legacy_push(0);
    }
    if (rc == 0 && p.scannable) {
        rc = legacy_push(1);
    }
    if (rc == 0) {
        const int32_t d = duration_ms == BLE_HS_FOREVER ? 0 : (duration_ms + 9) / 10;  // (units of 10 ms)
        rc = ble_gap_ext_adv_start(0, d > 0xFFFF ? 0xFFFF : (int)d, 0);
    }
    return rc;
}

int __wrap_ble_gap_adv_stop(void)
{
    return ble_gap_ext_adv_active(0) ? ble_gap_ext_adv_stop(0) : BLE_HS_EALREADY;
}

int __wrap_ble_gap_adv_active(void)
{
    return ble_gap_ext_adv_active(0);
}
#endif  // CONFIG_BT_NIMBLE_EXT_ADV
#endif  // CONFIG_BT_ENABLED
