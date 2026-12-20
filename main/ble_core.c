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
bool ble_core_start_ok(int64_t now_ms)
{
    (void)now_ms;
    return false;
}
#else
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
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

static const char *TAG = "ble";

#define BLE_NEED_FREE 40000  // the internal RAM that the BLE start needs (measured: see stack_start)
#define BLE_NEED_BLOCK                                                                                                 \
    16000   // (a start with a block of 21504 bytes works on ESP-IDF 6.1. After a stop
            // the largest block can be only 17-19 KB, so a limit of 21000 or more refuses
            // the second start. 4 starts with a block of 17408 bytes worked on a 3.49
            // board, with no failed memory request in the log (main.c alloc_failed))
#define N_USERS 4

static const ble_user_ops_t *s_ops[N_USERS];
static volatile int s_users;  // the users now
static int s_run;             // the users of the stack that runs (their stop() runs at its stop)
static int s_gatt;            // the users whose services are in the table of the stack that runs
static bool s_gap_own;        // a user added the GAP and GATT services (esp_hidd): its stop() takes them away
static volatile bool s_up;    // the stack runs
static volatile bool s_ready;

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

static bool stack_stop(void)
{
    const int64_t t0 = esp_timer_get_time();
    const size_t in0 = ifree();
    s_ready = false;
    if (ble_gap_adv_active()) {
        ble_gap_adv_stop();
    }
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
    // 2. the services. (ESP-IDF 6.1 bug: ble_gatts_stop() frees the GATT block of BLE_STATIC_TO_DYNAMIC and sets it
    // to NULL; nimble_port_deinit() calls ble_gatts_stop() again and reads through the NULL pointer: a LoadProhibited
    // panic. ble_gatts_conn_can_alloc() makes a new empty block for that second stop.)
    for (int i = 0; i < N_USERS; i++) {
        if ((s_run & (1 << i)) && s_ops[i] && s_ops[i]->stop) {
            s_ops[i]->stop();  // (esp_hidd_dev_deinit: it stops the GATT server and its services)
        }
    }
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

bool ble_core_start_ok(int64_t now_ms)
{
    static int s_woke = -1;
    if (s_woke < 0) {
        s_woke = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
    }
    return s_woke || now_ms >= BLE_BOOT_MS;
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
#endif  // CONFIG_BT_ENABLED
