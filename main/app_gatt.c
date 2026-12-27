// The services of the apps (see app_gatt.h; the API of the apps: tfn/gatt.h). All logs have the tag "gatt".
//
// THE TABLE. NimBLE makes its GATT table at the start of the host and cannot add a service while a central is
// connected, so the services of all installed apps with "gatt=" are in the table from the start of the stack (this file
// is a user of ble_core.c with a gatt() hook). An install or a removal changes the list: the stack starts again with
// the new table (ble_core_refresh), and the bonded centrals get Service Changed (at once, or at their next link: NimBLE
// keeps the flag in the store of each bonded peer that subscribed to it).
//
// THE CENTRAL OF AN APP is the last central that subscribed to its tx (or wrote to its rx); the board never asks it
// for a bond (an "open" service needs none; a closed one needs an encrypted link, and the central pairs by itself at
// the ATT error). Its link gets the speed for a stream of sound (MINERVA: 16 kHz s16, 32 KB/s): the 2M PHY, packets
// of 251 bytes (data length extension), an ATT MTU of 247 (CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU) and a connection
// interval of 11.25 ms (not 7.5 ms: see tune(); a central that sends one packet in each event gets ~21 KB/s, one
// that sends two gets the 32 KB/s of the stream).
//
// NOTHING IS POLLED: the table changes at a scan of the installed apps (app_gatt_apps_changed), the advertising at
// the events of the links, at an open or a close of an app (the app() hook of ble_core.h) and at a one-shot timer of
// the host task (the end of the fast advertising, the 2M PHY).
#include "sdkconfig.h"
#if CONFIG_TFN_APP_GATT
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "services/gatt/ble_svc_gatt.h"
#include "os/os_mbuf.h"
#include "app.h"
#include "settings.h"
#include "tfn_app.h"
#include "ble_core.h"
#include "ble_adv.h"
#include "app_gatt.h"

static const char *TAG = "gatt";

#define NAPP        4  // the most apps with a service in the table
#define CONN_NONE   BLE_HS_CONN_HANDLE_NONE
#define RX_MAX      512  // the longest value of a write (the limit of ATT)
#define MSYS_KEEP   8    // the free buffers of NimBLE that a notification leaves for the other links (the iPhone)
#define FAST_MS     30000
#define RETRY_MS    10000
#define MFG_MAX     10
#define PHY_WAIT_MS 1500  // the 2M PHY: the board asks when the central did not ask in this time
#define PHY_TRIES   3
#define COMPANY     0xFFFF    // (the company id for tests and for no company)
#define KEY_HASH    "gatt_h"  // the store: the table of the last start (0 = no services)

typedef struct {
    char id[24];
    uint8_t mode;  // 1 = an encrypted link, 2 = open
    ble_uuid128_t uuid[GATT_UUIDS];
    uint16_t val[2];         // the value handles of rx and tx
    volatile uint16_t conn;  // the central of the app (CONN_NONE: none)
    volatile bool sub;       // it subscribed to tx
    uint16_t tuned;          // the link that got the speed (ble_gap_set_data_len, the PHY, the interval)
    uint8_t phy_tries;       // the requests of the 2M PHY
    volatile bool phy_due;   // ask for the 2M PHY at the timer s_phy_t, when the central did not
    uint8_t mfg[MFG_MAX], mfg_n;
} gapp_t;

// (PSRAM: the internal RAM is for the controller. NimBLE keeps pointers into the table while the stack runs, so the
// table changes only in gatt_add, while the host is stopped.)
static gapp_t s_app[NAPP] EXT_RAM_BSS_ATTR;
static gapp_t s_next[NAPP] EXT_RAM_BSS_ATTR;  // the list that the next start of the stack takes
static struct ble_gatt_chr_def s_chr[NAPP][3] EXT_RAM_BSS_ATTR;
static struct ble_gatt_svc_def s_svc[NAPP + 1] EXT_RAM_BSS_ATTR;
static uint8_t s_rx[RX_MAX] EXT_RAM_BSS_ATTR;
static volatile int s_n;  // the apps in the table of the stack
static int s_next_n;
static uint32_t s_hash, s_next_hash;  // the tables (0: no services)
static uint32_t s_perm;               // the bit of the class "ble.gatt"
static bool s_rest;                   // app_gatt_rest(): no Bluetooth in a STANDBY on the battery
static bool s_acquired;
static volatile bool s_fast;         // the fast advertising (after a start or the end of a link, until s_fast_t)
static SemaphoreHandle_t s_cb_lock;  // (the host task calls the app while it holds it: the close of the app waits)
static void (*volatile s_cb)(const uint8_t *, int);
static volatile int s_cb_app = -1;
static struct ble_gap_event_listener s_listener;
static bool s_listening;

static void adv_update(void);
static void fast_end(void);
static void phy_check(void);
static void table_update(void);
static ble_timer_t s_adv_t = BLE_TIMER(adv_update);  // (armed at 0: the advertising again, on the host task)
static ble_timer_t s_fast_t = BLE_TIMER(fast_end);
static ble_timer_t s_phy_t = BLE_TIMER(phy_check);
static ble_later_t s_start = BLE_LATER(table_update);  // (the app task: the start of the stack after the boot)

// the fast advertising for FAST_MS (a central can come back at once)
static void fast_start(void)
{
    s_fast = true;
    ble_timer_arm(&s_fast_t, FAST_MS);
    ble_timer_arm(&s_adv_t, 0);
}

uint8_t app_gatt_parse(const char *v, uint8_t uuid[GATT_UUIDS][16])
{
    char t[40];
    int k = 0;
    while (k < GATT_UUIDS && v && *v) {
        const char *c = strchr(v, ',');
        const int l = c ? (int)(c - v) : (int)strlen(v);
        ble_uuid_any_t u;
        if (l >= (int)sizeof t) {
            return 0;
        }
        memcpy(t, v, (size_t)l);
        t[l] = 0;
        if (ble_uuid_from_str(&u, t) != 0 || u.u.type != BLE_UUID_TYPE_128) {
            return 0;
        }
        memcpy(uuid[k++], u.u128.value, 16);
        v = c ? c + 1 : NULL;
    }
    if (k < GATT_UUIDS || !v) {
        return 0;
    }
    return *v == '1' ? 2 : 1;
}

// ---------------------------------------------------------------- the list of the apps
static uint32_t hash_of(const gapp_t *list, int n)
{
    uint32_t h = 2166136261u;  // (FNV-1a over the UUIDs and the modes: the shape of the table)
    for (int i = 0; i < n; i++) {
        const uint8_t *p = (const uint8_t *)list[i].uuid;
        for (size_t j = 0; j < sizeof list[i].uuid; j++) {
            h = (h ^ p[j]) * 16777619u;
        }
        h = (h ^ list[i].mode) * 16777619u;
    }
    return n ? h | 1 : 0;
}

// the installed apps that can run, with "gatt=" and the class "ble.gatt", into s_next (two apps with one service UUID:
// the first one)
static void collect(void)
{
    int n = 0;
    for (int i = 0; i < tfn_count() && n < NAPP; i++) {
        const tfn_entry_t *e = tfn_entry(i);
        if (!e->gatt || !(e->perms & s_perm) || !tfn_runs(e)) {
            continue;
        }
        gapp_t *a = &s_next[n];
        memset(a, 0, sizeof *a);
        snprintf(a->id, sizeof a->id, "%s", e->id);
        a->mode = e->gatt;
        a->conn = CONN_NONE;
        a->tuned = CONN_NONE;
        for (int k = 0; k < GATT_UUIDS; k++) {
            a->uuid[k].u.type = BLE_UUID_TYPE_128;
            memcpy(a->uuid[k].value, e->gatt_uuid[k], 16);
        }
        bool same = false;
        for (int j = 0; j < n; j++) {
            same |= !ble_uuid_cmp(&s_next[j].uuid[0].u, &a->uuid[0].u);
        }
        if (same) {
            ESP_LOGW(TAG, "%s: its service UUID is the one of another app: left out", e->id);
            continue;
        }
        n++;
    }
    s_next_n = n;
    s_next_hash = hash_of(s_next, n);
}

// the app of the open menu item (an installed app) in the table: its index, else -1
static int open_app(void)
{
    const tfn_entry_t *e = tfn_entry_of(app_current());
    if (!e || !s_acquired) {
        return -1;
    }
    for (int k = 0; k < s_n; k++) {
        if (!strcmp(s_app[k].id, e->id)) {
            return k;
        }
    }
    return -1;
}

// ---------------------------------------------------------------- the links (the host task)
// the link of the central of an app: the 2M PHY, 251-byte packets, a short interval (the central chooses)
static void tune(gapp_t *a, uint16_t conn)
{
    if (a->tuned == conn) {
        return;
    }
    a->tuned = conn;
    a->phy_tries = 0;
    a->phy_due = true;  // (a central often asks for the 2M PHY itself: two requests collide)
    ble_timer_arm(&s_phy_t, PHY_WAIT_MS);
    const int r1 = ble_gap_set_data_len(conn, 251, 2120);
    // (units: 1.25 ms, 10 ms. 11.25 ms, not 7.5: iOS keeps the iPhone link at a multiple of 15 ms (420 ms), and 7.5
    // divides it, so once the events of the two links overlap they overlap at each event of the iPhone until the
    // clocks drift apart: the iPhone link starves to its supervision timeout. 9 units do not divide 12 k: the overlap
    // moves 3.75 ms at each event of the iPhone. 32 KB/s of 244-byte notifications then need 2 packets in an event.
    // Latency 4: an idle link wakes the board less often)
    const struct ble_gap_upd_params p = {.itvl_min = 9, .itvl_max = 9, .latency = 4, .supervision_timeout = 400};
    const int r2 = ble_gap_update_params(conn, &p);
    struct ble_gap_conn_desc d = {0};
    ble_gap_conn_find(conn, &d);
    ESP_LOGI(TAG, "%s: the central %d (interval %d.%02d ms): asking for 251-byte packets (%d), 11.25 ms (%d)", a->id,
             conn, d.conn_itvl * 5 / 4, d.conn_itvl * 125 % 100, r1, r2);
}

static void take(gapp_t *a, uint16_t conn, bool sub)
{
    if (a->conn != conn) {
        ESP_LOGI(TAG, "%s: the central %d uses the service", a->id, conn);
    }
    a->conn = conn;
    a->sub = sub;
    tune(a, conn);
    ble_timer_arm(&s_adv_t, 0);  // (the open app has its central: the slow advertising)
}

static int access_cb(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr;
    const int k = (int)(intptr_t)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || k < 0 || k >= s_n) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    gapp_t *a = &s_app[k];
    if (a->conn != conn) {
        take(a, conn, false);
    }
    uint16_t n = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, s_rx, sizeof s_rx, &n) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    // (the app is not open, or it has no callback: the write is dropped)
    int rc = BLE_ATT_ERR_UNLIKELY;
    xSemaphoreTakeRecursive(s_cb_lock, portMAX_DELAY);
    void (*cb)(const uint8_t *, int) = s_cb;
    if (cb && s_cb_app == k) {
        cb(s_rx, n);
        rc = 0;
    }
    xSemaphoreGiveRecursive(s_cb_lock);
    return rc;
}

static gapp_t *app_of_conn(uint16_t conn)
{
    for (int k = 0; k < s_n; k++) {
        if (s_app[k].conn == conn) {
            return &s_app[k];
        }
    }
    return NULL;
}

static int gatt_listen(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    gapp_t *a;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        // (the iPhone link logs its decision for each connection; with the link off, each central is an app client)
        if (ev->connect.status == 0 && !(ble_core_users() & BLE_USER_IOS)) {
            ESP_LOGI("ble", "conn %d: app client", ev->connect.conn_handle);
        }
        return 0;
    case BLE_GAP_EVENT_SUBSCRIBE:
        for (int k = 0; k < s_n; k++) {
            a = &s_app[k];
            if (ev->subscribe.attr_handle != a->val[1]) {
                continue;
            }
            ESP_LOGI(TAG, "%s: the central %d %s tx", a->id, ev->subscribe.conn_handle,
                     ev->subscribe.cur_notify ? "subscribed to" : "left");
            if (ev->subscribe.cur_notify) {
                take(a, ev->subscribe.conn_handle, true);
            } else if (a->conn == ev->subscribe.conn_handle) {
                a->sub = false;
            }
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        for (int k = 0; k < s_n; k++) {
            a = &s_app[k];
            if (a->conn == ev->disconnect.conn.conn_handle) {
                ESP_LOGI(TAG, "%s: the central left (reason 0x%x)", a->id, ev->disconnect.reason);
                a->conn = CONN_NONE;
                a->sub = false;
                a->tuned = CONN_NONE;
                a->phy_due = false;
                fast_start();  // (it can come back at once)
            }
        }
        return 0;
    case BLE_GAP_EVENT_MTU:
        if ((a = app_of_conn(ev->mtu.conn_handle))) {
            ESP_LOGI(TAG, "%s: MTU %d", a->id, ev->mtu.value);
        }
        return 0;
    case BLE_GAP_EVENT_PHY_UPDATE_COMPLETE:
        if ((a = app_of_conn(ev->phy_updated.conn_handle))) {
            ESP_LOGI(TAG, "%s: PHY tx %d rx %d (status 0x%x)", a->id, ev->phy_updated.tx_phy, ev->phy_updated.rx_phy,
                     ev->phy_updated.status);
            if (ev->phy_updated.status == BLE_ERR_DIFF_TRANS_COLL) {
                a->phy_due = true;  // (the central asked at the same time: later)
                ble_timer_arm(&s_phy_t, PHY_WAIT_MS);
            }
        }
        return 0;
    case BLE_GAP_EVENT_DATA_LEN_CHG:
        if ((a = app_of_conn(ev->data_len_chg.conn_handle))) {
            ESP_LOGI(TAG, "%s: packets of %d bytes out, %d in", a->id, ev->data_len_chg.max_tx_octets,
                     ev->data_len_chg.max_rx_octets);
        }
        return 0;
    case BLE_GAP_EVENT_CONN_UPDATE: {
        struct ble_gap_conn_desc d;
        if ((a = app_of_conn(ev->conn_update.conn_handle)) && ble_gap_conn_find(ev->conn_update.conn_handle, &d) == 0) {
            ESP_LOGI(TAG, "%s: connection interval %d.%02d ms, latency %d (status %d)", a->id, d.conn_itvl * 5 / 4,
                     d.conn_itvl * 125 % 100, d.conn_latency, ev->conn_update.status);
        }
        return 0;
    }
    default:
        return 0;
    }
}

// ---------------------------------------------------------------- the user of the stack (ble_core.h)
// before the host starts: the table of s_next (the manufacturer data of an app stays)
static bool gatt_add(void)
{
    for (int i = 0; i < s_next_n; i++) {
        for (int j = 0; j < s_n; j++) {
            if (!strcmp(s_app[j].id, s_next[i].id)) {
                memcpy(s_next[i].mfg, s_app[j].mfg, sizeof s_next[i].mfg);
                s_next[i].mfg_n = s_app[j].mfg_n;
            }
        }
    }
    memcpy(s_app, s_next, sizeof s_app);
    s_n = s_next_n;
    s_hash = s_next_hash;
    memset(s_svc, 0, sizeof s_svc);
    memset(s_chr, 0, sizeof s_chr);
    for (int k = 0; k < s_n; k++) {
        gapp_t *a = &s_app[k];
        const bool enc = a->mode != 2;
        s_chr[k][0] = (struct ble_gatt_chr_def){
                .uuid = &a->uuid[1].u,
                .access_cb = access_cb,
                .arg = (void *)(intptr_t)k,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | (enc ? BLE_GATT_CHR_F_WRITE_ENC : 0),
                .val_handle = &a->val[0],
        };
        s_chr[k][1] = (struct ble_gatt_chr_def){
                .uuid = &a->uuid[2].u,
                .access_cb = access_cb,
                .arg = (void *)(intptr_t)k,
                .flags = BLE_GATT_CHR_F_NOTIFY | (enc ? BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC : 0),
                .val_handle = &a->val[1],
        };
        s_svc[k] = (struct ble_gatt_svc_def){
                .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &a->uuid[0].u, .characteristics = s_chr[k]};
    }
    int rc = ble_gatts_count_cfg(s_svc);
    if (rc == 0) {
        rc = ble_gatts_add_svcs(s_svc);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "the services of %d apps: not added (%d)", s_n, rc);
        s_n = 0;
        return false;
    }
    ESP_LOGI(TAG, "the services of %d app%s in the table", s_n, s_n == 1 ? "" : "s");
    return true;
}

static void gatt_sync(void)
{
    if (!s_listening) {
        s_listening = ble_gap_event_listener_register(&s_listener, gatt_listen, NULL) == 0;
    }
    // (the 2M PHY and 251-byte packets for each new link that asks for them)
    ble_gap_set_prefered_default_le_phy(BLE_GAP_LE_PHY_1M_MASK | BLE_GAP_LE_PHY_2M_MASK,
                                        BLE_GAP_LE_PHY_1M_MASK | BLE_GAP_LE_PHY_2M_MASK);
    ble_gap_write_sugg_def_data_len(251, 2120);
    for (int k = 0; k < s_n; k++) {
        ESP_LOGI(TAG, "%s: rx %u, tx %u (%s)", s_app[k].id, s_app[k].val[0], s_app[k].val[1],
                 s_app[k].mode == 2 ? "open" : "an encrypted link");
    }
    if (store_get(KEY_HASH, 0) != s_hash) {
        // a new table: the bonded centrals read it again (now, or at their next link)
        ble_svc_gatt_changed(0x0001, 0xFFFF);
        store_set(KEY_HASH, s_hash);
        ESP_LOGI(TAG, "a new table of services: Service Changed for the bonded centrals");
    }
    fast_start();
}

static void gatt_stop(void)
{
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
    for (int k = 0; k < NAPP; k++) {
        s_app[k].conn = CONN_NONE;
        s_app[k].sub = false;
        s_app[k].tuned = CONN_NONE;
        s_app[k].phy_due = false;
    }
}

// the open app changed (the app task): its service goes into the advertising
static void gatt_app(void)
{
    ble_timer_arm(&s_adv_t, 0);
}

static const ble_user_ops_t GATT_OPS = {.gatt = gatt_add, .sync = gatt_sync, .stop = gatt_stop, .app = gatt_app};

// ---------------------------------------------------------------- the advertising (the host task)
static void adv_update(void)
{
    if (!s_acquired || !s_n || !ble_core_ready() || (ble_core_users() & BLE_USER_PAD)) {
        ble_adv_set(ADV_PART_GATT, NULL);
        return;
    }
    const int open = open_app();
    const gapp_t *a = &s_app[open >= 0 ? open : 0];
    // the packet: the flags and the UUID of one service (of the open app, else of the first app); the scan response:
    // the manufacturer data and the name (cut to the room that is left)
    struct ble_hs_adv_fields f = {0}, r = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = &a->uuid[0];
    f.num_uuids128 = 1;
    f.uuids128_is_complete = s_n == 1;
    uint8_t mfg[2 + MFG_MAX] = {COMPANY & 0xFF, COMPANY >> 8};
    memcpy(mfg + 2, a->mfg, a->mfg_n);
    if (a->mfg_n) {
        r.mfg_data = mfg;
        r.mfg_data_len = 2 + a->mfg_n;
    }
    const char *name = ble_adv_name();
    const int room = 31 - 2 - (a->mfg_n ? 2 + r.mfg_data_len : 0);
    const int nl = (int)strlen(name);
    r.name = (const uint8_t *)name;
    r.name_len = nl < room ? nl : room;
    r.name_is_complete = nl <= room;
    // fast while the open app waits for its central, and after a start or the end of a link; else 318.75 ms
    const bool fast = s_fast || (open >= 0 && a->conn == CONN_NONE);
    ble_adv_part_t p = {
            .itvl_min = fast ? BLE_GAP_ADV_ITVL_MS(30) : 510,
            .itvl_max = fast ? BLE_GAP_ADV_ITVL_MS(50) : 540,
    };
    if (ble_hs_adv_set_fields(&f, p.adv, &p.adv_n, sizeof p.adv) != 0 ||
        ble_hs_adv_set_fields(&r, p.rsp, &p.rsp_n, sizeof p.rsp) != 0) {
        ESP_LOGE(TAG, "the advertising of the services does not fit");
        return;
    }
    ble_adv_set(ADV_PART_GATT, &p);
}

static void fast_end(void)
{
    s_fast = false;
    adv_update();
}

// the 2M PHY for the centrals of the apps that are still on 1M (the host task: the timer of tune())
static void phy_check(void)
{
    for (int k = 0; k < s_n; k++) {
        gapp_t *a = &s_app[k];
        const uint16_t c = a->conn;
        uint8_t tx = 0, rx = 0;
        if (!a->phy_due || c == CONN_NONE) {
            continue;
        }
        a->phy_due = false;
        if (ble_gap_read_le_phy(c, &tx, &rx) == 0 && tx == BLE_GAP_LE_PHY_2M && rx == BLE_GAP_LE_PHY_2M) {
            continue;
        }
        if (a->phy_tries++ < PHY_TRIES) {
            const int rc = ble_gap_set_prefered_le_phy(c, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK,
                                                       BLE_GAP_LE_PHY_CODED_ANY);
            ESP_LOGI(TAG, "%s: the central %d is on PHY %d: asking for 2M (%d)", a->id, c, tx, rc);
        }
    }
}

// ---------------------------------------------------------------- the table (the app task)
// the bonded centrals read the table again: the last app with a service went (now, or at the next start of the host)
void app_gatt_host_ready(void)
{
    if (!s_acquired && !s_rest && store_get(KEY_HASH, 0)) {
        ble_svc_gatt_changed(0x0001, 0xFFFF);
        store_set(KEY_HASH, 0);
    }
}

// the stack: on while an app with a service is installed; a new list of services: a new table
static void table_update(void)
{
    const bool want = s_next_n && !s_rest;
    if (want && !s_acquired) {
        const int wait = ble_core_boot_wait_ms();
        if (wait) {
            ble_later_arm(&s_start, (uint32_t)wait);
            return;
        }
        s_acquired = true;  // (first: the sync of the host task advertises the services)
        if (!ble_core_acquire(BLE_USER_GATT, &GATT_OPS)) {
            // (not enough internal RAM: no event tells when there is more, so a new try after a wait)
            s_acquired = false;
            ble_later_arm(&s_start, RETRY_MS);
            ESP_LOGW(TAG, "the BLE stack did not start: the board tries again in %d s", RETRY_MS / 1000);
            return;
        }
    } else if (!want && s_acquired) {
        ESP_LOGI(TAG, "%s: the services go", s_rest ? "a rest" : "no app with a service");
        s_acquired = false;
        ble_adv_set(ADV_PART_GATT, NULL);
        ble_core_release(BLE_USER_GATT);
        if (ble_core_ready()) {
            app_gatt_host_ready();  // (another user keeps the stack)
        }
    } else if (s_acquired && s_next_hash != s_hash) {
        ESP_LOGI(TAG, "the apps with a service changed: a new table");
        ble_core_refresh(BLE_USER_GATT);
    }
}

void app_gatt_rest(bool on)
{
    if (s_rest != on) {
        s_rest = on;
        table_update();
    }
}

void app_gatt_apps_changed(void)
{
    if (!s_cb_lock) {
        bool unknown;
        s_perm = tfn_perms_parse("ble.gatt", &unknown);
        s_cb_lock = xSemaphoreCreateRecursiveMutex();
    }
    collect();
    table_update();
}

void app_gatt_left(const char *id)
{
    if (!s_cb_lock) {
        return;
    }
    xSemaphoreTakeRecursive(s_cb_lock, portMAX_DELAY);
    if (s_cb_app >= 0 && s_cb_app < s_n && !strcmp(s_app[s_cb_app].id, id)) {
        s_cb = NULL;
        s_cb_app = -1;
    }
    xSemaphoreGiveRecursive(s_cb_lock);
}

// ---------------------------------------------------------------- the API of the apps (tfn/gatt.h)
bool tfn_gatt_on_write(void (*cb)(const uint8_t *d, int n))
{
    const int k = open_app();
    if (k < 0) {
        return false;
    }
    xSemaphoreTakeRecursive(s_cb_lock, portMAX_DELAY);
    s_cb = cb;
    s_cb_app = cb ? k : -1;
    xSemaphoreGiveRecursive(s_cb_lock);
    return true;
}

int tfn_gatt_notify(const uint8_t *d, int n)
{
    const int k = open_app();
    if (k < 0) {
        return TFN_GATT_E_NOAPP;
    }
    const gapp_t *a = &s_app[k];
    const uint16_t c = a->conn;
    const int mtu = c == CONN_NONE ? 0 : ble_att_mtu(c);
    if (!mtu || !a->sub) {
        return TFN_GATT_E_NOCONN;
    }
    if (!d || n <= 0 || n > mtu - 3) {
        return TFN_GATT_E_SIZE;
    }
    if (os_msys_num_free() < MSYS_KEEP) {
        return TFN_GATT_E_BUSY;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(d, (uint16_t)n);
    if (!om) {
        return TFN_GATT_E_BUSY;
    }
    const int rc = ble_gatts_notify_custom(c, a->val[1], om);  // (it takes om, also at an error)
    if (rc == 0) {
        return 0;
    }
    return rc == BLE_HS_ENOTCONN ? TFN_GATT_E_NOCONN : TFN_GATT_E_BUSY;
}

bool tfn_gatt_connected(void)
{
    const int k = open_app();
    return k >= 0 && s_app[k].conn != CONN_NONE && s_app[k].sub;
}

int tfn_gatt_mtu(void)
{
    const int k = open_app();
    return k >= 0 && s_app[k].conn != CONN_NONE ? ble_att_mtu(s_app[k].conn) : 0;
}

int8_t tfn_gatt_rssi(void)
{
    const int k = open_app();
    int8_t r = 127;
    if (k < 0 || s_app[k].conn == CONN_NONE || ble_gap_conn_rssi(s_app[k].conn, &r) != 0) {
        return 127;
    }
    return r;
}

void tfn_gatt_adv_data(const uint8_t *d, int n)
{
    const int k = open_app();
    if (k < 0) {
        return;
    }
    n = !d || n < 0 ? 0 : n > MFG_MAX ? MFG_MAX : n;
    if (n) {
        memcpy(s_app[k].mfg, d, (size_t)n);
    }
    s_app[k].mfg_n = (uint8_t)n;
    ble_timer_arm(&s_adv_t, 0);
}

const char *tfn_gatt_busy(void)
{
    const tfn_entry_t *e = tfn_entry_of(app_current());
    if (!e || !e->gatt || !(e->perms & s_perm)) {
        return "no service";
    }
    const int k = open_app();
    if (k < 0 || !ble_core_ready()) {
        return "bluetooth off";
    }
    if (ble_core_users() & BLE_USER_PAD) {
        return "radio busy";
    }
    if (s_app[k].conn != CONN_NONE) {
        return NULL;
    }
    return ble_adv_full() ? "max connections" : NULL;
}
#endif  // CONFIG_TFN_APP_GATT
