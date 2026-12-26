// The iPhone link (see ios_link.h): a user of the BLE stack (ble_core.c) and a GATT client of the services of the
// phone. The packets are in ios_proto.c; this file runs the link and puts its data into the notices, the clock and
// NOW PLAYING of the drawer (media_hub.c). All logs have the tag "ios".
//
// THE PAIRING WITH NO APP ON THE PHONE. iOS lists a Bluetooth LE accessory in Settings > Bluetooth (OTHER DEVICES)
// only when its advertising asks for a service that the phone has. So the board advertises the 128-bit UUID of ANCS as
// a service solicitation (AD type 0x15), with its name in the scan response (ble_adv.c: an advertising set of its
// own, beside the set of the services of the apps, app_gatt.c). The user taps the name; the phone connects.
// THE CENTRALS. Up to 3 centrals can be connected (the iPhone, the phone of an app, one more). The board never asks
// another central for a bond and never reads its services: a phone that only uses the service of an app (app_gatt.c)
// sees no pairing and no GATT request from the board. Each connection is one of two (the log "ble: conn N: ..."):
// - the iPhone link: the bonded iPhone (its identity address at the connection, or after the encryption with its
//   bond); with no iPhone bonded yet, an unknown central only inside the PAIRING WINDOW (2 minutes after a tap on PAIR
//   in SETUP > IPHONE, or after IPHONE goes ON), or a central that pairs by itself (iOS from Settings). The board sends a
//   Security Request (SMP: bonding, Secure Connections, "just works": the board has no keys for a code); iOS asks
//   "Pair?" and keeps the bond. The setup (the services, the subscriptions) runs only on the encrypted link; a central
//   with no ANCS, AMS or Apple Continuity service then goes back to the apps.
// - an app client: all other centrals.
// A pairing that fails (13 = BLE_HS_ETIMEOUT: nobody tapped "Pair?" within the 30 s of SMP) waits for the pairing of
// the iPhone itself, then asks once more; then the link ends (a new link can pair again). "Pairing not supported" (a
// central that is no iPhone): it goes back to the apps.
// The other ways were not good: a HID keyboard is listed too, but a paired keyboard hides the keyboard of the screen of
// the iPhone; so the HID service is never in the GATT table while the iPhone link runs alone (only while an app holds
// the radio as a gamepad: then the iPhone waits, and its connections are refused, see ios_listen).
// After a disconnection the board advertises fast (20-30 ms) for 30 s, then slow (about 420 ms): the bonded phone
// connects again by itself.
//
// THE POWER. Once the services are read, the board asks for a long connection interval (90-105 ms, peripheral latency 3,
// supervision timeout 12 s: inside the rules of the Apple Accessory Design Guidelines: interval min >= 15 ms, min +
// 15 ms <= max, max x (latency + 1) <= 6 s, timeout 6-18 s and > 3 x max x (latency + 1)); a short one (30-45 ms) only
// while NOW PLAYING shows (its keys). The board can skip 3 events and listens each 0.4 s, but it can send at each one.
// Not a higher latency: in a noisy place the iPhone changes the channel map each 2.7 s, each change waits for a moment
// that is further away the more events the board skips, and until then the iPhone refuses a new interval (0x22a).
// Measured in the same place, 12 changes of the interval each: 140 refusals with latency 15 (up to 60 s at 1 KB/s),
// 5 with latency 3. The timeout is 12 s because with 6 s and latency 15, three lost packets ended the link (0x208).
// The controller sleeps between the events (BT modem sleep, the main crystal as its clock: this board has no 32 kHz
// crystal), so the light sleep of the STANDBY (power.c) stays on.
// A power off or a deep sleep drops the link: the time of the last link is kept (store "ios_seen"), and at the next
// connection the notices that were on the phone before it (ANCS: pre-existing, with their date) are not added again;
// the newer ones go into the list with no banner. After a wake from a deep sleep the link starts at once.
//
// NOTHING IS POLLED. SETUP > IPHONE calls this file (ios_link_set_enabled, ios_link_pair, ios_link_forget), and the
// drawer when NOW PLAYING opens and closes (ios_link_fast); the waits (the encryption, an answer of ANCS, a new read of the
// services, the end of the fast advertising, the save of the time of the link) are one-shot timers of the host task,
// and the start after the boot (or after a start that failed) and the end of the pairing window are one-shot timers of
// the app task (ble_core.h).

#include "sdkconfig.h"
#if CONFIG_TFN_IOS_LINK
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_store.h"
#include "services/gap/ble_svc_gap.h"
#include "os/os_mbuf.h"
#include "ios_link.h"
#include "ble_core.h"
#include "ble_adv.h"
#include "notify.h"
#include "settings.h"
#include "alarm.h"
#include "tz.h"
#include "friends.h"
#include "tfn_util.h"
#include "app.h"
#include "ble_net.h"

static const char *TAG = "ios";

#define APP_NAME    "IPHONE"  // the app of the notices (no app has this name: notify_round.c shows them)
#define APPEARANCE  0x00C0    // a generic watch (the icon in the list of the iPhone)
#define FAST_MS     30000     // the fast advertising after a start or a disconnection
#define LINK_LOST   1200      // the supervision timeout: 12 s (units of 10 ms; see THE POWER above)
#define AGAIN_MS    400       // the pause before a connection interval that did not come is asked for again
#define AGAIN_N     100       // so many times in a row (about 50 s)
#define WAIT_MS     6000      // a request of ANCS with no answer (the long interval: the board listens each 0.4 s)
#define DS_MISS     2         // requests in a row with no answer: the subscriptions are made again
#define ENC_WAIT_MS 30000     // a pairing that timed out: the wait for the pairing of the iPhone itself
#define ENC_RETRY   2000      // another failed encryption: the wait before the next Security Request
#define ENC_TRIES   2         // the Security Requests of one link
#define REDISC_MS   5000      // ANCS missing: the services are read again (iOS can add it late)
#define WINDOW_MS   120000    // the pairing window after SETUP > IPHONE goes ON
#define SEEN_MS     300000    // while connected, the time of the last link is saved this often
#define SEEN_MARGIN 60        // s: a pre-existing notice this much older than the last link is on the board already
#define CONN_NONE   BLE_HS_CONN_HANDLE_NONE
#define NJOB        32
#define NMAP        NT_MAX
#define NAPPS       16
#define NWAIT       4                                       // the centrals that wait to be looked at
#define APPLE_UUID  "d0611e78-bbb4-4591-a5f8-487910ae4366"  // the Apple Continuity service: each iPhone has it

// the services and the characteristics that the board looks for
enum {
    SV_ANCS,
    SV_AMS,
    SV_CTS,
    SV_N
};
enum {
    C_NS,
    C_CP,
    C_DS,
    C_RC,
    C_EU,
    C_CT,
    C_LTI,
    C_N
};
static const struct {
    int svc;
    const char *uuid;  // 128 bits ("" = the 16-bit uuid16)
    uint16_t uuid16;
    bool sub;  // the board subscribes to it
    const char *name;
} CHR[C_N] = {
        {SV_ANCS, ANCS_NS_UUID, 0, true, "ANCS notification source"},
        {SV_ANCS, ANCS_CP_UUID, 0, false, "ANCS control point"},
        {SV_ANCS, ANCS_DS_UUID, 0, true, "ANCS data source"},
        {SV_AMS, AMS_RC_UUID, 0, true, "AMS remote command"},
        {SV_AMS, AMS_EU_UUID, 0, true, "AMS entity update"},
        {SV_CTS, "", 0x2A2B, true, "CTS current time"},
        {SV_CTS, "", 0x2A0F, false, "CTS local time information"},
};
static const char *const SV_NAME[SV_N] = {"ANCS", "AMS", "CTS"};
// the order of the subscriptions (Apple: the data source of ANCS before its notification source)
static const uint8_t SUB_ORDER[] = {C_DS, C_NS, C_EU, C_RC, C_CT};

// the steps after the bond (setup_run): one GATT request at a time
enum {
    P_IDLE,
    P_SVCS,
    P_CHRS,
    P_DSCS,
    P_SUBS,
    P_AMS_REG,
    P_LTI,
    P_CT,
    P_NAME,
    P_READY
};

// the requests after the setup (pump)
enum {
    J_NOTIF,   // the attributes of a notice (uid; arg = the event)
    J_APP,     // the name of the app of the notice that waits (s_pend)
    J_ACTION,  // an action on a notice (arg = ANCS_ACT_*)
    J_MEDIA,   // a key of the music (arg = MEDIA_*)
};
typedef struct {
    uint8_t kind, arg, flags, cat;
    uint32_t uid;
} job_t;

static ble_uuid_any_t s_svc_uuid[SV_N], s_chr_uuid[C_N], s_apple_uuid;
static bool s_uuids;
static char s_name[30];
static ble_adv_part_t s_adv[2];  // the advertising: slow, fast

static volatile int s_state = IOS_OFF;
static bool s_acquired;
static int s_redisc_n;
static bool s_redisc_due;  // a new read of the services waits for the end of the request that runs
static volatile uint16_t s_conn = CONN_NONE;
static char s_peer[32];
static bool s_has[SV_N];
static uint32_t s_count;
static struct ble_gap_event_listener s_listener;
static bool s_listening;
static volatile bool s_apple;   // the central of the link is an iPhone (the bonded one; ANCS, AMS or Continuity)
static bool s_apple_svc;        // its GATT table has the Apple Continuity service
static int s_enc_tries;         // the Security Requests of this link
static int s_ds_miss;           // ANCS requests in a row with no answer
static uint16_t s_wait[NWAIT];  // the centrals that connected while the link looked at another one
static int s_nwait;
static volatile bool s_fast_adv;   // the fast advertising (after a start or a disconnection, until s_fast_t)
static volatile bool s_window;     // the pairing window: a new iPhone can pair (until s_window_l)
static volatile bool s_want_fast;  // NOW PLAYING shows: a short connection interval
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static uint16_t s_sv_start[SV_N], s_sv_end[SV_N];
static uint16_t s_val[C_N], s_end[C_N], s_cccd[C_N];
static volatile int s_phase = P_IDLE;
static int s_step, s_prev_chr = -1;
static bool s_tz_known;
static int s_tz_off;
static uint32_t s_seen_ref;  // the time of the last link before this connection (UTC s; 0 = not known)
static uint8_t s_again_n;    // the intervals in a row that did not come
static volatile int s_fast =
        -1;  // the connection interval that the board asked for: 1 short, 0 long, -1 none (2: BLE NET)

static job_t s_jobs[NJOB];
static int s_jn;
static volatile bool s_busy;
static job_t s_cur;
static ancs_ds_t s_ds;
static ancs_notif_t s_pend;  // a notice that waits for the name of its app
static job_t s_pend_job;
static bool s_pend_on;
static media_now_t s_media;
static struct {
    uint32_t uid, nid;
} s_map[NMAP];  // the ANCS uid of each notice of the board
static int s_map_at;
static struct {
    char id[ANCS_APP_ID], name[24];
} s_apps[NAPPS];  // the names of the apps of the phone (Get App Attributes)
static int s_apps_at;

static void setup_run(void);
static void pump(void);

// the timers (ble_core.h): the host task
static void enc_wait(void);
static void busy_wait(void);
static void redisc(void);
static void seen_tick(void);
static void fast_end(void);
static void waiting_next(void);
static void app_check(void);
static ble_timer_t s_enc_t = BLE_TIMER(enc_wait);    // no encryption yet: a new Security Request, or the end
static ble_timer_t s_busy_t = BLE_TIMER(busy_wait);  // a request of ANCS with no answer
static ble_timer_t s_redisc_t = BLE_TIMER(redisc);   // ANCS missing: the services are read again
static ble_timer_t s_seen_t = BLE_TIMER(seen_tick);  // the save of the time of the link
static ble_timer_t s_fast_t = BLE_TIMER(fast_end);
static ble_timer_t s_next_t = BLE_TIMER(waiting_next);  // a central that waits: its turn
static ble_timer_t s_app_t = BLE_TIMER(app_check);      // the open app changed: the connection interval
// the app task: the start of the link (after the boot, or after a start that failed), the end of the pairing window
static void link_try(void);
static void window_end(void);
static ble_later_t s_on_l = BLE_LATER(link_try);
static ble_later_t s_window_l = BLE_LATER(window_end);

// ---------------------------------------------------------------- the bonded iPhone (store "ios_a0", "ios_a1")
static bool peer_saved(ble_addr_t *a)
{
    const uint32_t lo = store_get("ios_a0", 0), hi = store_get("ios_a1", 0);
    if (!(hi >> 24)) {
        return false;
    }
    a->type = (uint8_t)(hi >> 16);
    for (int i = 0; i < 4; i++) {
        a->val[i] = (uint8_t)(lo >> (8 * i));
    }
    a->val[4] = (uint8_t)hi;
    a->val[5] = (uint8_t)(hi >> 8);
    return true;
}
static void peer_save(const ble_addr_t *a)
{
    ble_addr_t old;
    if (peer_saved(&old) && !ble_addr_cmp(&old, a)) {
        return;
    }
    store_set("ios_a0", (uint32_t)a->val[0] | a->val[1] << 8 | a->val[2] << 16 | (uint32_t)a->val[3] << 24);
    store_set("ios_a1", (uint32_t)a->val[4] | a->val[5] << 8 | (uint32_t)a->type << 16 | 1u << 24);
    ESP_LOGI(TAG, "the bonded iPhone is %02x:%02x:%02x:%02x:%02x:%02x", a->val[5], a->val[4], a->val[3], a->val[2],
             a->val[1], a->val[0]);
}
static bool is_iphone(uint16_t conn)
{
    struct ble_gap_conn_desc d;
    ble_addr_t a;
    return peer_saved(&a) && ble_gap_conn_find(conn, &d) == 0 && !ble_addr_cmp(&d.peer_id_addr, &a);
}
bool ios_link_is_peer(const uint8_t val[6])
{
    ble_addr_t a;
    return peer_saved(&a) && !memcmp(a.val, val, sizeof(a.val));
}
// FORGET IPHONE: the bond goes now (the stack runs), else at the next start ("ios_fg")
static void forget_now(void)
{
    ble_addr_t a;
    if (peer_saved(&a)) {
        const int rc = ble_gap_unpair(&a);
        ESP_LOGI(TAG, "forget the iPhone: %s (%d)", rc == 0 || rc == BLE_HS_ENOENT ? "the bond is gone" : "failed", rc);
    }
    store_set("ios_a0", 0);
    store_set("ios_a1", 0);
    store_set("ios_fg", 0);
}

// ---------------------------------------------------------------- the advertising
static void make_uuids(void)
{
    if (s_uuids) {
        return;
    }
    ble_uuid_from_str(&s_svc_uuid[SV_ANCS], ANCS_SVC_UUID);
    ble_uuid_from_str(&s_svc_uuid[SV_AMS], AMS_SVC_UUID);
    ble_uuid_from_str(&s_apple_uuid, APPLE_UUID);
    s_svc_uuid[SV_CTS].u16 = (ble_uuid16_t)BLE_UUID16_INIT(0x1805);
    for (int i = 0; i < C_N; i++) {
        if (CHR[i].uuid[0]) {
            ble_uuid_from_str(&s_chr_uuid[i], CHR[i].uuid);
        } else {
            s_chr_uuid[i].u16 = (ble_uuid16_t)BLE_UUID16_INIT(CHR[i].uuid16);
        }
    }
    s_uuids = true;
}

// the part of the link in the advertising (ble_adv.h): flags (3 bytes), the solicitation of ANCS (18), the
// appearance (4); the name in the scan response. Slow: about 420 ms (an interval of Apple); fast: 20-30 ms.
static void adv_make(void)
{
    struct ble_hs_adv_fields f = {0}, r = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.sol_uuids128 = &s_svc_uuid[SV_ANCS].u128;
    f.sol_num_uuids128 = 1;
    f.appearance = APPEARANCE;
    f.appearance_is_present = 1;
    r.name = (uint8_t *)s_name;
    r.name_len = strlen(s_name);
    r.name_is_complete = 1;
    for (int i = 0; i < 2; i++) {
        ble_adv_part_t *p = &s_adv[i];
        memset(p, 0, sizeof *p);
        ble_hs_adv_set_fields(&f, p->adv, &p->adv_n, sizeof p->adv);
        ble_hs_adv_set_fields(&r, p->rsp, &p->rsp_n, sizeof p->rsp);
        p->itvl_min = i ? BLE_GAP_ADV_ITVL_MS(20) : 668;  // (668 x 0.625 ms = 417.5 ms)
        p->itvl_max = i ? BLE_GAP_ADV_ITVL_MS(30) : 700;
    }
}

// the board advertises for the iPhone while no iPhone is linked (each change of s_state, of s_fast_adv)
static void adv_update(void)
{
    ble_adv_set(ADV_PART_IOS, s_state == IOS_WAITING ? &s_adv[s_fast_adv] : NULL);
}

// the fast advertising for FAST_MS (the bonded phone connects again by itself)
static void fast_start(void)
{
    s_fast_adv = true;
    ble_timer_arm(&s_fast_t, FAST_MS);
    adv_update();
}
static void fast_end(void)
{
    s_fast_adv = false;
    adv_update();
}

// ---------------------------------------------------------------- the state of a link
static void link_reset(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_jn = 0;
    s_busy = false;
    s_pend_on = false;
    taskEXIT_CRITICAL(&s_lock);
    s_conn = CONN_NONE;
    s_phase = P_IDLE;
    s_redisc_due = false;
    s_redisc_n = 0;
    ble_timer_stop(&s_enc_t);
    ble_timer_stop(&s_busy_t);
    ble_timer_stop(&s_redisc_t);
    ble_timer_stop(&s_seen_t);
    s_tz_known = false;
    memset(s_has, 0, sizeof s_has);
    memset(s_sv_start, 0, sizeof s_sv_start);
    memset(s_val, 0, sizeof s_val);
    memset(s_cccd, 0, sizeof s_cccd);
    s_ds.cmd = -1;
    taskENTER_CRITICAL(&s_lock);
    ams_reset(&s_media);
    taskEXIT_CRITICAL(&s_lock);
}

static void services_seen(void);
static void discovery_start(void)
{
    memset(s_sv_start, 0, sizeof s_sv_start);
    memset(s_val, 0, sizeof s_val);
    memset(s_cccd, 0, sizeof s_cccd);
    memset(s_has, 0, sizeof s_has);
    s_apple_svc = false;
    s_phase = P_SVCS;
    s_step = 0;
    setup_run();
}

static bool encrypted(void)
{
    struct ble_gap_conn_desc d;
    return s_conn != CONN_NONE && ble_gap_conn_find(s_conn, &d) == 0 && d.sec_state.encrypted;
}

// a Security Request to the iPhone: a new bond, or the encryption with the bond that the board has
static void sec_request(void)
{
    s_enc_tries++;
    ble_timer_stop(&s_enc_t);
    const int rc = ble_gap_security_initiate(s_conn);
    ESP_LOGI(TAG, "asking the iPhone for the bond (%d of %d): %d", s_enc_tries, ENC_TRIES, rc);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ble_timer_arm(&s_enc_t, ENC_RETRY);  // (EALREADY: the iPhone pairs already)
    }
}

// the centrals that wait while the link looks at another one (the host task)
static void wait_drop(uint16_t c);
static void wait_put(uint16_t c, bool first)
{
    wait_drop(c);  // (once in the list)
    taskENTER_CRITICAL(&s_lock);
    if (s_nwait < NWAIT) {  // (NWAIT >= the connections)
        if (first) {
            memmove(&s_wait[1], &s_wait[0], (size_t)s_nwait * sizeof s_wait[0]);
            s_wait[0] = c;
        } else {
            s_wait[s_nwait] = c;
        }
        s_nwait++;
    }
    taskEXIT_CRITICAL(&s_lock);
}
static void wait_drop(uint16_t c)
{
    taskENTER_CRITICAL(&s_lock);
    int k = 0;
    for (int i = 0; i < s_nwait; i++) {
        if (s_wait[i] != c) {
            s_wait[k++] = s_wait[i];
        }
    }
    s_nwait = k;
    taskEXIT_CRITICAL(&s_lock);
}
// the first central that waits (CONN_NONE: none)
static uint16_t wait_pop(void)
{
    taskENTER_CRITICAL(&s_lock);
    const uint16_t c = s_nwait ? s_wait[0] : CONN_NONE;
    if (s_nwait) {
        s_nwait--;
        memmove(&s_wait[0], &s_wait[1], (size_t)s_nwait * sizeof s_wait[0]);
    }
    taskEXIT_CRITICAL(&s_lock);
    return c;
}

// a central for the iPhone link (THE CENTRALS above): a Security Request at once; with the encryption, the setup
static void link_take(uint16_t c)
{
    link_reset();
    s_conn = c;
    s_seen_ref = store_get("ios_seen", 0);
    s_fast = -1;
    s_again_n = 0;
    s_state = IOS_LINKING;
    s_peer[0] = 0;
    s_apple = is_iphone(c);
    s_enc_tries = 0;
    s_ds_miss = 0;
    adv_update();
    if (!encrypted()) {
        sec_request();
        return;
    }
    discovery_start();
}

// the central of the link goes back to the apps (it stays connected): the link waits for the iPhone again
static void link_leave(const char *why)
{
    ESP_LOGI("ble", "conn %d: app client (%s)", s_conn, why);
    link_reset();
    s_state = IOS_WAITING;
    adv_update();
    ble_timer_arm(&s_next_t, 0);  // (after this event: the setup of this central may still be on the stack)
}

// a central that connected while the link looked at another one: its turn (the host task)
static void waiting_next(void)
{
    if (s_state != IOS_WAITING || s_conn != CONN_NONE) {
        return;
    }
    const uint16_t c = wait_pop();
    if (c != CONN_NONE) {
        link_take(c);
    }
}

// the decision for a new connection (the host task): the iPhone link, or an app client
static void on_connect(const struct ble_gap_event *ev)
{
    const uint16_t c = ev->connect.conn_handle;
    ble_addr_t a;
    if (ev->connect.status != 0 || c == s_conn) {
        return;  // (ble_adv.c advertises again; or its encryption came first: on_enc_other took it)
    }
    const bool bonded = is_iphone(c);
    if (!bonded && (peer_saved(&a) || !s_window)) {
        ESP_LOGI("ble", "conn %d: app client", c);
        return;
    }
    ESP_LOGI("ble", "conn %d: iPhone link (%s)", c, bonded ? "the bonded iPhone" : "the pairing window");
    if (s_conn == CONN_NONE && s_state == IOS_WAITING) {
        link_take(c);
    } else {
        wait_put(c, bonded);  // (the link has another central now; the bonded iPhone goes first)
    }
}

// a central that is not the link got its encryption: the bonded iPhone (its address was not known at the connection),
// or, with no iPhone bonded, a central that paired by itself (iOS from Settings)
static void on_enc_other(const struct ble_gap_event *ev)
{
    const uint16_t c = ev->enc_change.conn_handle;
    struct ble_gap_conn_desc d;
    ble_addr_t a;
    if (ev->enc_change.status != 0 || s_conn != CONN_NONE || s_state != IOS_WAITING || ble_gap_conn_find(c, &d) != 0 ||
        !d.sec_state.bonded) {
        return;
    }
    const bool bonded = is_iphone(c);
    if (bonded || !peer_saved(&a)) {
        ESP_LOGI("ble", "conn %d: iPhone link (%s)", c, bonded ? "the bonded iPhone" : "it paired by itself");
        wait_drop(c);
        link_take(c);
    }
}

// the services of the central are known (on the encrypted link): an iPhone goes on, another central goes back to the
// apps (waiting_next looks at the next one that waits)
static void services_seen(void)
{
    if (!s_apple && !s_sv_start[SV_ANCS] && !s_sv_start[SV_AMS] && !s_apple_svc) {
        link_leave("no ANCS, AMS or Continuity");
        return;
    }
    s_apple = true;
    if (!encrypted()) {
        s_phase = P_IDLE;
        sec_request();
    }
}

// ---------------------------------------------------------------- the time (CTS)
// a local time of the phone (seconds of cts_epoch) in UTC: the zone of the phone (CTS), else the home zone of the
// board (CLOCK)
static int64_t phone_utc(int64_t local)
{
    if (s_tz_known) {
        return local - s_tz_off;
    }
    char tzs[64];
    tz_rule_t z;
    alarm_tz_get(tzs, sizeof tzs);
    if (!tz_parse(tzs, &z)) {
        return local;
    }
    return local - tz_offset(&z, local - tz_offset(&z, local, NULL), NULL);
}

// "ios_seen": the time of the link now (only with a valid clock)
static void seen_save(void)
{
    if (clock_time_ok()) {
        store_set("ios_seen", (uint32_t)time(NULL));
    }
}

// while the link is ready, the time of the link is saved each SEEN_MS (a power off keeps the last one)
static void seen_tick(void)
{
    if (s_state == IOS_READY && s_conn != CONN_NONE) {
        seen_save();
        ble_timer_arm(&s_seen_t, SEEN_MS);
    }
}

static void time_from_phone(const uint8_t *d, int n)
{
    cts_time_t t;
    if (!cts_parse(d, n, &t)) {
        ESP_LOGW(TAG, "CTS: a time that is not valid");
        return;
    }
    const int64_t utc = phone_utc(cts_epoch(&t));
    const int64_t diff = utc - (int64_t)time(NULL);
    // the time of the phone: when the board has no time of the network, or it is more than 2 s away
    if (clock_source() != 2 || diff > 2 || diff < -2) {
        clock_set_time(utc);
        ESP_LOGI(TAG, "CTS: the clock is set from the iPhone: %04d-%02d-%02d %02d:%02d:%02d local (%+lld s)", t.y, t.mo,
                 t.d, t.h, t.mi, t.s, (long long)diff);
    } else {
        ESP_LOGI(TAG, "CTS: the clock is right (%+lld s from the iPhone)", (long long)diff);
    }
}

// ---------------------------------------------------------------- the notices (ANCS)
static void map_put(uint32_t uid, uint32_t nid)
{
    s_map[s_map_at].uid = uid;
    s_map[s_map_at].nid = nid;
    s_map_at = (s_map_at + 1) % NMAP;
}
static uint32_t map_take(uint32_t uid)
{
    for (int i = 0; i < NMAP; i++) {
        if (s_map[i].nid && s_map[i].uid == uid) {
            const uint32_t nid = s_map[i].nid;
            s_map[i].nid = 0;
            return nid;
        }
    }
    return 0;
}

static const char *app_name(const char *id)
{
    for (int i = 0; i < NAPPS; i++) {
        if (s_apps[i].id[0] && !strcmp(s_apps[i].id, id)) {
            return s_apps[i].name;
        }
    }
    return NULL;
}
static void app_name_put(const char *id, const char *name)
{
    snprintf(s_apps[s_apps_at].id, sizeof s_apps[0].id, "%s", id);
    snprintf(s_apps[s_apps_at].name, sizeof s_apps[0].name, "%s", name);
    s_apps_at = (s_apps_at + 1) % NAPPS;
}
// no name from the phone: the last part of the bundle id ("com.apple.MobileSMS" -> "MobileSMS")
static const char *app_short(const char *id)
{
    const char *dot = strrchr(id, '.');
    return dot && dot[1] ? dot + 1 : id[0] ? id : "iPhone";
}

// name: the name of the app from the phone (NULL = not known: the end of the bundle id)
static void post_notice(const ancs_notif_t *nt, const char *name, const job_t *j)
{
    const char *app = name ? name : app_short(nt->app_id);
#if CONFIG_TFN_NOTIFY_FILTER
    // the filter of the app (SETUP is on the phone: /api/notify/apps); a notice with no bundle id is ON
    const int f = nt->app_id[0] ? notify_app_seen(nt->app_id, name, j->arg == ANCS_EV_ADDED) : NF_ON;
    if (f == NF_OFF) {
        const uint32_t gone = map_take(nt->uid);
        if (gone) {
            notify_remove(gone);  // (a changed notice of an app that is off now)
        }
        ESP_LOGI(TAG, "ANCS: notice %lu of %s: the app is OFF", (unsigned long)nt->uid, nt->app_id);
        return;
    }
#endif
    char title[ANCS_TITLE + 32], cb[NT_LINK] = "";
    if (nt->title[0] && strcmp(nt->title, app)) {
        snprintf(title, sizeof title, "%.24s: %s", app, nt->title);
    } else {
        snprintf(title, sizeof title, "%s", app);
    }
    int tl = (int)strlen(title);
    if (tl > NT_TITLE - 1) {
        tl = NT_TITLE - 1;
        while (tl > 0 && ((uint8_t)title[tl] & 0xC0) == 0x80) {
            tl--;  // (the cut of notify.c is at a whole UTF-8 character)
        }
        title[tl] = 0;
    }
    // the buttons: the positive action first, then the negative one (ios_link_answer reads the order from the cb)
    const char *act[NT_NACT] = {NULL, NULL, NULL};
    int k = 0;
    const bool pos = (j->flags & ANCS_F_POSITIVE) && nt->pos[0];
    if (pos) {
        act[k++] = nt->pos;
    }
    if ((j->flags & ANCS_F_NEGATIVE) && nt->neg[0]) {
        act[k++] = nt->neg;
    }
    if (k) {
        snprintf(cb, sizeof cb, "ios:%lu:%d", (unsigned long)nt->uid, pos ? 1 : 0);
    }
    const uint32_t old = map_take(nt->uid);
    if (old) {
        notify_remove(old);  // (a notice that changed on the phone: the new text, no new banner)
    }
#if CONFIG_TFN_NOTIFY_FILTER
    const bool quiet = nf_decide(f, old || (j->flags & (ANCS_F_PRE_EXISTING | ANCS_F_SILENT))) == NF_LIST;
#else
    const bool quiet = old || (j->flags & (ANCS_F_PRE_EXISTING | ANCS_F_SILENT));
#endif
    const uint32_t nid =
            notify_post_opt(APP_NAME, title, nt->message, "", act, cb, NT_OPT_NO_RATE | (quiet ? NT_OPT_QUIET : 0));
    if (nid) {
        map_put(nt->uid, nid);
    }
    s_count++;
    ESP_LOGI(TAG, "ANCS: notice %lu%s%s: \"%s\" (%d button%s)", (unsigned long)nt->uid,
             j->flags & ANCS_F_PRE_EXISTING ? " (on the phone before)" : "", old ? " (changed)" : "", title, k,
             k == 1 ? "" : "s");
}

// a request into the queue (front = it goes first)
static void job_add(const job_t *j, bool front)
{
    taskENTER_CRITICAL(&s_lock);
    if (s_jn == NJOB) {
        // (full: the oldest request for a notice goes; a flood of old notices at the connection)
        int i = 0;
        while (i < s_jn && s_jobs[i].kind != J_NOTIF) {
            i++;
        }
        if (i == s_jn) {
            i = 0;
        }
        memmove(&s_jobs[i], &s_jobs[i + 1], (size_t)(s_jn - i - 1) * sizeof s_jobs[0]);
        s_jn--;
    }
    if (front) {
        memmove(&s_jobs[1], &s_jobs[0], (size_t)s_jn * sizeof s_jobs[0]);
        s_jobs[0] = *j;
    } else {
        s_jobs[s_jn] = *j;
    }
    s_jn++;
    taskEXIT_CRITICAL(&s_lock);
}
static void job_drop_uid(uint32_t uid)
{
    taskENTER_CRITICAL(&s_lock);
    int k = 0;
    for (int i = 0; i < s_jn; i++) {
        if (!(s_jobs[i].kind == J_NOTIF && s_jobs[i].uid == uid)) {
            s_jobs[k++] = s_jobs[i];
        }
    }
    s_jn = k;
    taskEXIT_CRITICAL(&s_lock);
}
static void job_end(void)
{
    taskENTER_CRITICAL(&s_lock);
    s_busy = false;
    taskEXIT_CRITICAL(&s_lock);
    ble_timer_stop(&s_busy_t);
    if (s_redisc_due && s_phase == P_READY && s_conn != CONN_NONE) {
        s_redisc_due = false;
        ESP_LOGI(TAG, "reading the services again (ANCS was missing)");
        discovery_start();  // (the requests that wait go on after the new setup: ready() pumps)
        return;
    }
    pump();
}

// the notice that waited for the name of its app
static void pend_post(const char *name)
{
    if (s_pend_on) {
        s_pend_on = false;
        post_notice(&s_pend, name, &s_pend_job);
    }
}

// a notice that was on the phone before the last link: the board has it already (its list is kept in a file)
static bool seen_before(const ancs_notif_t *nt, const job_t *j)
{
    cts_time_t t;
    if (!(j->flags & ANCS_F_PRE_EXISTING) || !s_seen_ref || !ancs_date_parse(nt->date, &t)) {
        return false;
    }
    return phone_utc(cts_epoch(&t)) < (int64_t)s_seen_ref - SEEN_MARGIN;
}

// a complete answer of the data source
static void ds_done(void)
{
    ancs_notif_t nt;
    char id[ANCS_APP_ID], name[24] = "";
    const bool notif = s_cur.kind == J_NOTIF && ancs_ds_notif(&s_ds, &nt);
    const bool app = s_cur.kind == J_APP && ancs_ds_app(&s_ds, id, sizeof id, name, sizeof name) && name[0];
    s_ds.cmd = -1;
    s_ds_miss = 0;
    if (notif && seen_before(&nt, &s_cur)) {
        ESP_LOGI(TAG, "ANCS: notice %lu (%s) is older than the last link: on the board already", (unsigned long)nt.uid,
                 nt.date);
    } else if (notif) {
        const char *known = app_name(nt.app_id);
#if CONFIG_TFN_NOTIFY_FILTER
        if (!known && nt.app_id[0] && notify_app_name(nt.app_id, name, sizeof name)) {
            app_name_put(nt.app_id, name);  // (the name of the list of the apps: no request to the phone)
            known = app_name(nt.app_id);
        }
#endif
        if (known || !nt.app_id[0]) {
            post_notice(&nt, known, &s_cur);
        } else {
            s_pend = nt;
            s_pend_job = s_cur;
            s_pend_on = true;
            const job_t j = {.kind = J_APP};
            job_add(&j, true);
        }
    } else if (app) {
        ESP_LOGI(TAG, "ANCS: the app %s is \"%s\"", id, name);
        app_name_put(id, name);
        pend_post(name);
    } else if (s_cur.kind == J_APP) {
        pend_post(NULL);
    }
    job_end();
}

static void on_ds(const uint8_t *d, int n)
{
    if (!s_busy || s_ds.cmd < 0) {
        return;
    }
    const int r = ancs_ds_feed(&s_ds, d, n);
    if (r == 1) {
        ds_done();
    } else if (r < 0) {
        ESP_LOGW(TAG, "ANCS: a bad answer of the data source");
        if (s_cur.kind == J_APP) {
            pend_post(NULL);
        }
        job_end();
    }
}

static void on_ns(const uint8_t *d, int n)
{
    ancs_ns_t ns;
    if (!ancs_ns_parse(d, n, &ns)) {
        ESP_LOGW(TAG, "ANCS: a bad notification source packet (%d bytes)", n);
        return;
    }
    static const char *const EV[] = {"added", "changed", "removed"};
    ESP_LOGI(TAG, "ANCS: %s %lu (category %d, flags 0x%02x)", EV[ns.event], (unsigned long)ns.uid, ns.category,
             ns.flags);
    if (ns.event == ANCS_EV_REMOVED) {
        job_drop_uid(ns.uid);
        const uint32_t nid = map_take(ns.uid);
        if (nid) {
            notify_remove(nid);  // (gone on the phone: gone on the board)
        }
        return;
    }
    const job_t j = {.kind = J_NOTIF, .arg = ns.event, .flags = ns.flags, .cat = ns.category, .uid = ns.uid};
    job_add(&j, false);
    pump();
}

// ---------------------------------------------------------------- the requests after the setup
// the answer of a write of a request (the control point of ANCS, the remote command of AMS)
static int job_written(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg)
{
    (void)conn;
    (void)attr;
    (void)arg;
    if (err->status != 0) {
        // (ANCS: 0xA2 = the notice is gone, 0xA3 = the action failed)
        ESP_LOGW(TAG, "%s %lu: the phone said 0x%x", s_cur.kind == J_MEDIA ? "AMS command" : "ANCS request",
                 (unsigned long)s_cur.uid, err->status & 0xFF);
        if (s_cur.kind == J_APP) {
            pend_post(NULL);
        }
        job_end();
        return 0;
    }
    if (s_cur.kind == J_ACTION || s_cur.kind == J_MEDIA) {
        job_end();  // (no answer of the data source)
    }
    return 0;
}

static int job_issue(const job_t *j)
{
    uint8_t b[ANCS_REQ_MAX];
    int n = 0;
    uint16_t h = s_val[C_CP];
    switch (j->kind) {
    case J_NOTIF:
        n = ancs_req_notif(b, sizeof b, j->uid);
        ancs_ds_begin(&s_ds, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
        break;
    case J_APP:
        if (!s_pend_on) {
            return -1;
        }
        n = ancs_req_app(b, sizeof b, s_pend.app_id);
        ancs_ds_begin(&s_ds, ANCS_CMD_APP_ATTRS, 1);
        break;
    case J_ACTION:
        n = ancs_req_action(b, sizeof b, j->uid, j->arg);
        s_ds.cmd = -1;
        ESP_LOGI(TAG, "ANCS: %s action on the notice %lu",
                 j->arg == ANCS_ACT_POSITIVE ? "the positive" : "the negative", (unsigned long)j->uid);
        break;
    default:
        b[0] = j->arg;
        n = 1;
        h = s_val[C_RC];
        s_ds.cmd = -1;
        break;
    }
    if (!n || !h || s_conn == CONN_NONE) {
        return -1;
    }
    return ble_gattc_write_flat(s_conn, h, b, (uint16_t)n, job_written, NULL);
}

// the next request, when none runs (any task)
static void pump(void)
{
    for (;;) {
        if (s_phase != P_READY || s_conn == CONN_NONE) {
            return;
        }
        job_t j;
        taskENTER_CRITICAL(&s_lock);
        const bool go = !s_busy && s_jn > 0;
        if (go) {
            j = s_jobs[0];
            memmove(&s_jobs[0], &s_jobs[1], (size_t)(s_jn - 1) * sizeof s_jobs[0]);
            s_jn--;
            s_busy = true;
            s_cur = j;
        }
        taskEXIT_CRITICAL(&s_lock);
        if (!go) {
            return;
        }
        ble_timer_arm(&s_busy_t, WAIT_MS);
        const int rc = job_issue(&j);
        if (rc == 0) {
            return;
        }
        if (j.kind == J_APP) {
            pend_post(NULL);
        }
        ESP_LOGW(TAG, "a request to the phone failed: %d", rc);
        taskENTER_CRITICAL(&s_lock);
        s_busy = false;
        taskEXIT_CRITICAL(&s_lock);
    }
}

// ---------------------------------------------------------------- the setup after the bond (the host task)
static int phase_len(int p)
{
    switch (p) {
    case P_CHRS:
        return SV_N;
    case P_DSCS:
        return C_N;
    case P_SUBS:
        return (int)sizeof SUB_ORDER;
    case P_AMS_REG:
        return 2;
    default:
        return 1;
    }
}

static void step_done(void)
{
    if (++s_step < phase_len(s_phase)) {
        return;
    }
    s_phase++;
    s_step = 0;
    if (s_phase == P_CHRS) {
        services_seen();  // (an iPhone? With no encryption yet the setup waits for it)
        return;
    }
    if (s_phase == P_DSCS) {
        for (int i = 0; i < SV_N; i++) {
            s_has[i] = s_sv_start[i] != 0;
            ESP_LOGI(TAG, "service %s: %s", SV_NAME[i], s_has[i] ? "found" : "missing");
        }
    }
}

static void done_cb(void)
{
    step_done();
    setup_run();
}

static int svc_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_svc *svc, void *arg)
{
    (void)conn;
    (void)arg;
    if (err->status == 0) {
        for (int i = 0; i < SV_N; i++) {
            if (!ble_uuid_cmp(&svc->uuid.u, &s_svc_uuid[i].u)) {
                s_sv_start[i] = svc->start_handle;
                s_sv_end[i] = svc->end_handle;
            }
        }
        s_apple_svc |= !ble_uuid_cmp(&svc->uuid.u, &s_apple_uuid.u);
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        ESP_LOGW(TAG, "the service discovery failed: %d", err->status);
    }
    done_cb();
    return 0;
}

static int chr_cb(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr, void *arg)
{
    (void)conn;
    (void)arg;
    if (err->status == 0) {
        if (s_prev_chr >= 0) {
            s_end[s_prev_chr] = chr->def_handle - 1;  // (a characteristic ends before the next one)
        }
        s_prev_chr = -1;
        for (int i = 0; i < C_N; i++) {
            if (CHR[i].svc == s_step && !ble_uuid_cmp(&chr->uuid.u, &s_chr_uuid[i].u)) {
                s_val[i] = chr->val_handle;
                s_prev_chr = i;
            }
        }
        return 0;
    }
    if (s_prev_chr >= 0) {
        s_end[s_prev_chr] = s_sv_end[s_step];
    }
    s_prev_chr = -1;
    done_cb();
    return 0;
}

static int dsc_cb(uint16_t conn, const struct ble_gatt_error *err, uint16_t chr, const struct ble_gatt_dsc *dsc,
                  void *arg)
{
    (void)conn;
    (void)chr;
    (void)arg;
    if (err->status == 0) {
        if (!s_cccd[s_step] && !ble_uuid_cmp(&dsc->uuid.u, BLE_UUID16_DECLARE(BLE_GATT_DSC_CLT_CFG_UUID16))) {
            s_cccd[s_step] = dsc->handle;
        }
        return 0;
    }
    if (!s_cccd[s_step]) {
        s_cccd[s_step] = s_val[s_step] + 1;  // (no descriptor found: the usual place)
        ESP_LOGW(TAG, "%s: no CCCD found, handle %u used", CHR[s_step].name, s_cccd[s_step]);
    }
    done_cb();
    return 0;
}

static int written_cb(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg)
{
    (void)conn;
    (void)attr;
    const char *what = arg;
    if (err->status == 0) {
        ESP_LOGI(TAG, "%s: on", what);
    } else {
        ESP_LOGW(TAG, "%s: failed (0x%x)", what, err->status);
    }
    done_cb();
    return 0;
}

// a read of the setup: the zone and the time of CTS, the name of the phone
static int read_cb(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg)
{
    (void)conn;
    (void)arg;
    if (err->status == 0 && attr) {
        uint8_t b[40];
        uint16_t n = 0;
        ble_hs_mbuf_to_flat(attr->om, b, sizeof b, &n);
        if (s_phase == P_LTI) {
            s_tz_known = cts_lti_parse(b, n, &s_tz_off);
            ESP_LOGI(TAG, "CTS: the zone of the iPhone: %s %+d min", s_tz_known ? "UTC" : "not known", s_tz_off / 60);
        } else if (s_phase == P_CT) {
            time_from_phone(b, n);
        } else if (s_phase == P_NAME) {
            const int k = n < sizeof s_peer - 1 ? n : (int)sizeof s_peer - 1;
            memcpy(s_peer, b, (size_t)k);
            s_peer[k] = 0;
            ESP_LOGI(TAG, "the name of the phone: \"%s\"", s_peer);
            return 0;  // (read by uuid: BLE_HS_EDONE comes after)
        }
        if (s_phase != P_NAME) {
            done_cb();
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        ESP_LOGW(TAG, "a read failed: 0x%x", err->status);
    }
    done_cb();
    return 0;
}

// the connection interval: short while NOW PLAYING shows (its keys), else long (the battery; see THE POWER above)
// ask for the interval of p. No request now (2 = BLE_HS_EALREADY: one still runs): s_fast stays "not asked", and the end
// of the one that runs asks again (BLE_GAP_EVENT_CONN_UPDATE)
static int interval_ask(const struct ble_gap_upd_params *p, int speed)
{
    const int rc = ble_gap_update_params(s_conn, p);
    s_fast = rc ? -1 : speed;
    return rc;
}
static void conn_params(bool fast)
{
    // (units: 1.25 ms for the interval, 10 ms for the timeout)
    struct ble_gap_upd_params p = {
            .itvl_min = fast ? 24 : 72,  // 30 ms : 90 ms
            .itvl_max = fast ? 36 : 84,  // 45 ms : 105 ms
            .latency = fast ? 0 : 3,
            .supervision_timeout = LINK_LOST,
    };
    const int rc = interval_ask(&p, fast);
    ESP_LOGI(TAG, "asking for the %s connection interval (%d-%d ms, latency %d): %d", fast ? "short" : "long",
             p.itvl_min * 5 / 4, p.itvl_max * 5 / 4, p.latency, rc);
}

#if CONFIG_TFN_BLE_NET
// BLE NET (ble_net.c) carries IP frames: 15 ms (min = max: the one interval that the Apple guidelines allow with no
// 15 ms between min and max), over the choice of s_want_fast
#define SPEED_NET 2
static int want_speed(void)
{
    return ble_net_busy() ? SPEED_NET : s_want_fast;
}
static void speed_set(int speed)
{
    if (speed != SPEED_NET) {
        conn_params(speed);
        return;
    }
    const struct ble_gap_upd_params p = {
            .itvl_min = 12, .itvl_max = 12, .latency = 0, .supervision_timeout = LINK_LOST};
    const int rc = interval_ask(&p, SPEED_NET);
    ESP_LOGI(TAG, "asking for the connection interval of BLE NET (15 ms): %d", rc);
}

bool ios_link_speed_update(uint16_t conn)
{
    if (conn == CONN_NONE || conn != s_conn) {
        return false;
    }
    s_again_n = 0;
    if (s_state == IOS_READY && want_speed() != s_fast) {
        speed_set(want_speed());  // (before READY: ready() asks for it)
    }
    return true;
}
#else
#define want_speed() s_want_fast
#define speed_set(s) conn_params(s)
#endif

static void ready(void)
{
    s_phase = P_READY;
    s_state = IOS_READY;
    seen_save();
    ble_timer_arm(&s_seen_t, SEEN_MS);
    if (want_speed() != s_fast) {
        speed_set(want_speed());  // (not again after a new read of the services)
    }
    struct ble_gap_conn_desc d;
    if ((s_has[SV_ANCS] || s_has[SV_AMS]) && ble_gap_conn_find(s_conn, &d) == 0 && d.sec_state.bonded) {
        peer_save(&d.peer_id_addr);
    }
    ESP_LOGI(TAG, "ready: ANCS %s, AMS %s, CTS %s; internal RAM %u free (%u min)", s_has[SV_ANCS] ? "yes" : "no",
             s_has[SV_AMS] ? "yes" : "no", s_has[SV_CTS] ? "yes" : "no",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!s_has[SV_ANCS]) {
        ESP_LOGW(TAG, "ANCS missing (not an iPhone, or iOS adds it later): the link stays");
        if (s_redisc_n++ < 2) {
            ble_timer_arm(&s_redisc_t, REDISC_MS);
        }
    }
    pump();
}

// one request of the setup: 0 = sent (its callback goes on), else nothing to do in this step
static int setup_issue(void)
{
    static const uint8_t ON[2] = {1, 0};
    const uint16_t c = s_conn;
    switch (s_phase) {
    case P_SVCS:
        return ble_gattc_disc_all_svcs(c, svc_cb, NULL);
    case P_CHRS:
        s_prev_chr = -1;
        return s_sv_start[s_step] ? ble_gattc_disc_all_chrs(c, s_sv_start[s_step], s_sv_end[s_step], chr_cb, NULL) : 1;
    case P_DSCS:
        return CHR[s_step].sub && s_val[s_step] ? ble_gattc_disc_all_dscs(c, s_val[s_step], s_end[s_step], dsc_cb, NULL)
                                                : 1;
    case P_SUBS: {
        const int k = SUB_ORDER[s_step];
        return s_cccd[k] ? ble_gattc_write_flat(c, s_cccd[k], ON, 2, written_cb, (void *)CHR[k].name) : 1;
    }
    case P_AMS_REG:
        return s_val[C_EU] ? ble_gattc_write_flat(c, s_val[C_EU], s_step ? AMS_REG_TRACK : AMS_REG_PLAYER,
                                                  s_step ? AMS_REG_TRACK_N : AMS_REG_PLAYER_N, written_cb,
                                                  s_step ? "AMS track" : "AMS player")
                           : 1;
    case P_LTI:
        return s_val[C_LTI] ? ble_gattc_read(c, s_val[C_LTI], read_cb, NULL) : 1;
    case P_CT:
        return s_val[C_CT] ? ble_gattc_read(c, s_val[C_CT], read_cb, NULL) : 1;
    case P_NAME:
        return ble_gattc_read_by_uuid(c, 1, 0xFFFF, BLE_UUID16_DECLARE(BLE_SVC_GAP_CHR_UUID16_DEVICE_NAME), read_cb,
                                      NULL);
    case P_READY:
        ready();
        return 0;
    default:
        return 0;
    }
}

static void setup_run(void)
{
    while (s_conn != CONN_NONE && s_phase != P_IDLE) {
        const int rc = setup_issue();
        if (rc == 0) {
            return;
        }
        if (rc < 0 || rc > 1) {
            ESP_LOGW(TAG, "a setup step (%d.%d) failed: %d", s_phase, s_step, rc);
        }
        step_done();
    }
}

// ---------------------------------------------------------------- the GAP events
static void on_notify(uint16_t attr, struct os_mbuf *om)
{
    uint8_t b[256];
    uint16_t n = 0;
    ble_hs_mbuf_to_flat(om, b, sizeof b, &n);
    if (attr == s_val[C_NS]) {
        on_ns(b, n);
    } else if (attr == s_val[C_DS]) {
        on_ds(b, n);
    } else if (attr == s_val[C_EU]) {
        taskENTER_CRITICAL(&s_lock);
        media_now_t m = s_media;
        taskEXIT_CRITICAL(&s_lock);
        if (ams_apply(&m, b, n)) {
            if (n > 1 && b[0] == 0 && b[1] == 1) {  // (PlaybackInfo: the place in the track is the one of now)
                m.at = tfn_now_ms();
            }
            taskENTER_CRITICAL(&s_lock);
            s_media = m;
            taskEXIT_CRITICAL(&s_lock);
            ESP_LOGI(TAG, "AMS: %s, \"%s\" - \"%s\", state %d, volume %d", m.player, m.artist, m.title, m.state,
                     m.volume);
        }
    } else if (attr == s_val[C_CT]) {
        time_from_phone(b, n);
    }
}

static void on_enc(const struct ble_gap_event *ev)
{
    struct ble_gap_conn_desc d;
    const int st = ev->enc_change.status;
    const bool found = ble_gap_conn_find(ev->enc_change.conn_handle, &d) == 0;
    if (st != 0 || !found) {
        ESP_LOGW(TAG, "encryption failed: %d (0x%x: %s)", st, st, ble_enc_error_text(st));
        if (st == BLE_HS_SM_PEER_ERR(BLE_SM_ERR_PAIR_NOT_SUPP)) {
            link_leave("it does not pair");  // (no iPhone: a central in the pairing window)
            return;
        }
        int64_t wait = ENC_RETRY;
        if (st == BLE_HS_ETIMEOUT) {
            wait = ENC_WAIT_MS;  // (the iPhone can still pair by itself: a tap on "Pair?" after the 30 s)
        } else if (st == BLE_HS_HCI_ERR(BLE_ERR_PINKEY_MISSING) && found) {
            ble_store_util_delete_peer(&d.peer_id_addr);  // (the iPhone forgot the bond: a new pairing)
        }
        ble_timer_arm(&s_enc_t, (uint32_t)wait);
        return;
    }
    ble_timer_stop(&s_enc_t);
    ESP_LOGI(TAG, "encrypted: %s, %s", d.sec_state.bonded ? "bonded" : "NOT bonded",
             d.sec_state.authenticated ? "authenticated" : "just works");
    if (s_phase == P_IDLE) {
        discovery_start();  // (the setup waited for the encryption: services_seen)
    }
}

// all GAP events of all links (ble_adv.c owns the advertising and the security events): the link uses the ones of
// its central
static int ios_listen(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    struct ble_gap_conn_desc d;
    uint16_t c = CONN_NONE;
    if (s_state == IOS_PAUSED) {
        // while an app has the radio as a gamepad, a connection of the bonded iPhone goes at once (else iOS would find
        // the HID service and take the board as a keyboard)
        if (ev->type == BLE_GAP_EVENT_CONNECT && ev->connect.status == 0) {
            c = ev->connect.conn_handle;
        } else if (ev->type == BLE_GAP_EVENT_ENC_CHANGE) {
            c = ev->enc_change.conn_handle;
        }
        if (c != CONN_NONE && is_iphone(c)) {
            ESP_LOGI(TAG, "the iPhone connected while an app has the radio: refused");
            ble_gap_terminate(c, BLE_ERR_REM_USER_CONN_TERM);
        }
        return 0;
    }
    if (s_state == IOS_OFF || s_state == IOS_FAILED) {
        return 0;
    }
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        on_connect(ev);
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        wait_drop(ev->disconnect.conn.conn_handle);
        if (ev->disconnect.conn.conn_handle != s_conn) {
            return 0;
        }
        ESP_LOGI(TAG, "disconnected (reason 0x%x)", ev->disconnect.reason);
        if (s_phase == P_READY) {
            seen_save();
        }
        link_reset();
        s_state = IOS_WAITING;
        fast_start();
        ble_timer_arm(&s_next_t, 0);
        return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (ev->enc_change.conn_handle == s_conn) {
            on_enc(ev);
        } else {
            on_enc_other(ev);
        }
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX:
        if (ev->notify_rx.conn_handle == s_conn) {
            on_notify(ev->notify_rx.attr_handle, ev->notify_rx.om);
        }
        return 0;
    case BLE_GAP_EVENT_MTU:
        if (ev->mtu.conn_handle == s_conn) {
            ESP_LOGI(TAG, "MTU %d", ev->mtu.value);
        }
        return 0;
    case BLE_GAP_EVENT_CONN_UPDATE:
        if (ev->conn_update.conn_handle == s_conn && ble_gap_conn_find(s_conn, &d) == 0) {
            ESP_LOGI(TAG, "connection interval %d ms, latency %d, timeout %d ms (status %d)", d.conn_itvl * 5 / 4,
                     d.conn_latency, d.supervision_timeout * 10, ev->conn_update.status);
            // 0x2a: a change of the link by the phone (the channel map, the 2M PHY) still waits for its moment, and no
            // event tells the board when it is over (see THE POWER above). The link would stay slow (105 ms), so each
            // refusal asks again after a pause.
            if (!ev->conn_update.status) {
                s_again_n = 0;
                if (s_fast < 0) {
                    ble_timer_arm(&s_app_t, 0);  // (a request that came while this one ran: interval_ask)
                }
            } else if (ev->conn_update.status == BLE_HS_HCI_ERR(BLE_ERR_DIFF_TRANS_COLL) && s_again_n < AGAIN_N) {
                s_again_n++;
                s_fast = -1;
                ble_timer_arm(&s_app_t, AGAIN_MS);
            }
        }
        return 0;
    default:
        return 0;
    }
}

// ---------------------------------------------------------------- the user of the stack (ble_core.h)
static void ios_sync(void)
{
    make_uuids();
    if (!s_listening) {
        s_listening = ble_gap_event_listener_register(&s_listener, ios_listen, NULL) == 0;
    }
    if (store_get("ios_fg", 0)) {
        forget_now();
    }
    if (ble_core_users() & BLE_USER_PAD) {
        s_state = IOS_PAUSED;
        adv_update();
        ESP_LOGI(TAG, "paused: an app has the radio (GAMEPAD, BT KEYS, MIDI)");
        return;
    }
    ble_svc_gap_device_appearance_set(APPEARANCE);
    adv_make();
    s_state = IOS_WAITING;
    fast_start();
    ESP_LOGI(TAG, "waiting for the iPhone as \"%s\"", s_name);
}

static void ios_stop(void)
{
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
    link_reset();
    s_nwait = 0;
}

static void app_check(void)
{
    if (s_state == IOS_READY && s_conn != CONN_NONE && want_speed() != s_fast) {
        speed_set(want_speed());
    }
}

static const ble_user_ops_t IOS_OPS = {.sync = ios_sync, .stop = ios_stop};

static void link_on(void)
{
    snprintf(s_name, sizeof s_name, "%s", ble_adv_name());
    const size_t in0 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!ble_core_acquire(BLE_USER_IOS, &IOS_OPS)) {
        // (not enough internal RAM: no event tells when there is more, so a new try after a wait)
        s_state = IOS_FAILED;
        ble_later_arm(&s_on_l, 10000);
        ESP_LOGW(TAG, "the BLE stack did not start: the board tries again in 10 s");
        return;
    }
    s_acquired = true;
    ESP_LOGI(TAG, "on: internal RAM %u -> %u free (%u min)", (unsigned)in0,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

static void link_off(void)
{
    s_state = IOS_OFF;  // (first: the end of the link does not advertise again)
    ble_adv_set(ADV_PART_IOS, NULL);
    ble_timer_stop(&s_fast_t);
    ble_timer_stop(&s_next_t);
    ble_timer_stop(&s_app_t);
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
    if (s_conn != CONN_NONE) {
        if (s_phase == P_READY) {
            seen_save();
        }
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);  // (only the iPhone: the app clients stay)
    }
    s_nwait = 0;
    ble_core_release(BLE_USER_IOS);
    s_acquired = false;
    link_reset();
    ESP_LOGI(TAG, "off");
}

// ---------------------------------------------------------------- the waits of a link (the timers of the host task)
// no encryption yet: one more Security Request, then the end of the link (SMP: no new pairing after a timeout on the
// same link; at the next link the iPhone can pair again)
static void enc_wait(void)
{
    if (s_conn == CONN_NONE || encrypted()) {
        return;  // (it came meanwhile)
    }
    if (s_enc_tries < ENC_TRIES) {
        sec_request();
    } else {
        ESP_LOGW(TAG, "no bond after %d requests: the link ends (the iPhone can pair again)", s_enc_tries);
        ble_gap_terminate(s_conn, BLE_ERR_AUTH_FAIL);
    }
}

// a request of ANCS with no answer in WAIT_MS
static void busy_wait(void)
{
    if (!s_busy || s_conn == CONN_NONE) {
        return;
    }
    ESP_LOGW(TAG, "ANCS: no answer for the notice %lu", (unsigned long)s_cur.uid);
    if (s_cur.kind == J_APP) {
        pend_post(NULL);
    }
    job_end();
    // (the data source does not answer: its subscription is made again, before the one of the notices)
    if (++s_ds_miss >= DS_MISS && s_phase == P_READY && !s_busy) {
        ESP_LOGW(TAG, "ANCS: %d requests with no answer: the subscriptions are made again", s_ds_miss);
        s_ds_miss = 0;
        discovery_start();
    }
}

// ANCS was missing (iOS can add it late): the services are read again, after the request that runs
static void redisc(void)
{
    if (s_phase != P_READY || s_conn == CONN_NONE) {
        return;
    }
    if (s_busy) {
        s_redisc_due = true;  // (job_end)
        return;
    }
    ESP_LOGI(TAG, "reading the services again (ANCS was missing)");
    discovery_start();
}

// ---------------------------------------------------------------- the API (ios_link.h): the app task
static bool s_rest;  // ios_link_rest(): the Bluetooth is off for the time of a STANDBY on the battery
static void link_try(void)
{
    if (!ios_link_enabled() || s_acquired || s_rest) {
        return;
    }
    const int wait = ble_core_boot_wait_ms();
    if (wait) {
        ble_later_arm(&s_on_l, (uint32_t)wait);
        return;
    }
    link_on();
}

static void window_end(void)
{
    s_window = false;
}

void ios_link_init(void)
{
    link_try();
}

bool ios_link_enabled(void)
{
#if CONFIG_TFN_IOS_LINK_DEFAULT
    return store_get("ios_on", 1) != 0;
#else
    return store_get("ios_on", 0) != 0;
#endif
}

void ios_link_pair(void)
{
    s_window = true;  // (THE CENTRALS above)
    ble_later_arm(&s_window_l, WINDOW_MS);
}

void ios_link_rest(bool on)
{
    if (s_rest == on) {
        return;
    }
    s_rest = on;
    if (!on) {
        link_try();
        return;
    }
    ble_later_stop(&s_on_l);
    if (s_acquired) {
        link_off();
    }
}

void ios_link_fast(bool on)
{
    if (s_want_fast != on) {
        s_want_fast = on;
        if (s_acquired) {
            ble_timer_arm(&s_app_t, 0);  // (app_check, on the host task)
        }
    }
}

void ios_link_set_enabled(bool on)
{
    store_set("ios_on", on ? 1 : 0);
    if (on) {
        ios_link_pair();
        link_try();
        return;
    }
    ble_later_stop(&s_on_l);
    if (s_acquired) {
        link_off();
    }
    s_state = IOS_OFF;
}

void ios_link_forget(void)
{
    if (s_acquired && ble_core_ready()) {
        forget_now();
    } else {
        store_set("ios_fg", 1);  // (the stack is off: at its next start)
        ESP_LOGI(TAG, "forget the iPhone: at the next start of the link");
    }
    s_peer[0] = 0;
}

void ios_link_status(ios_status_t *o)
{
    ble_addr_t a;
    memset(o, 0, sizeof *o);
    o->state = ios_link_enabled() ? s_state : IOS_OFF;
    snprintf(o->peer, sizeof o->peer, "%s", s_conn != CONN_NONE ? s_peer : "");
    snprintf(o->name, sizeof o->name, "%s", s_name[0] ? s_name : friends_my_name());
    o->paired = peer_saved(&a) && !store_get("ios_fg", 0);
    o->pairing = o->state == IOS_WAITING && !o->paired && s_window;
    o->ancs = s_has[SV_ANCS];
    o->ams = s_has[SV_AMS];
    o->cts = s_has[SV_CTS];
    o->notices = s_count;
}

bool ios_link_media(media_now_t *o)
{
    taskENTER_CRITICAL(&s_lock);
    *o = s_media;
    taskEXIT_CRITICAL(&s_lock);
    return s_state == IOS_READY && s_has[SV_AMS];
}

void ios_link_media_cmd(int cmd)
{
    if (s_state != IOS_READY || !s_val[C_RC]) {
        return;
    }
    const job_t j = {.kind = J_MEDIA, .arg = (uint8_t)cmd};
    job_add(&j, false);
    pump();
}

bool ios_link_answer(const char *cb, int button)
{
    unsigned long uid;
    int pos;
    if (!cb || sscanf(cb, "ios:%lu:%d", &uid, &pos) != 2) {
        return false;
    }
    if (s_state != IOS_READY) {
        ESP_LOGW(TAG, "ANCS: the action on %lu is lost (no link)", uid);
        return true;
    }
    const job_t j = {
            .kind = J_ACTION, .uid = (uint32_t)uid, .arg = pos && button == 0 ? ANCS_ACT_POSITIVE : ANCS_ACT_NEGATIVE};
    map_take(j.uid);  // (the board removes the notice itself)
    job_add(&j, false);
    pump();
    return true;
}
#endif  // CONFIG_TFN_IOS_LINK
