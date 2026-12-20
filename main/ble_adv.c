// The shared advertising of the background users of the BLE stack (see ble_adv.h). All logs have the tag "bleadv".
#include "sdkconfig.h"
#if CONFIG_TFN_IOS_LINK || CONFIG_TFN_APP_GATT
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "services/gap/ble_svc_gap.h"
#include "ble_core.h"
#include "ble_adv.h"
#include "friends.h"

static const char *TAG = "bleadv";

#define RETRY_MS 1000  // a start that failed tries again after this time
#define STALE_MS 3000  // after a connection of this set, a set with no owner is this one

static ble_adv_part_t s_part[ADV_PARTS];
static bool s_has[ADV_PARTS];
static bool s_dirty;                // a part changed: the set starts again with it
static volatile bool s_ours;        // the set that advertises now is this one (false after a connection or a stop)
static volatile int64_t s_conn_at;  // ms: the last connection of this set
static bool s_was_ready;
static int s_turn;  // the part that advertises now
static int64_t s_turn_at, s_retry_at;
static int s_fails, s_last_rc;
static char s_name[30];

const char *ble_adv_name(void)
{
    snprintf(s_name, sizeof s_name, "%s", friends_my_name()[0] ? friends_my_name() : "TFN");
    return s_name;
}

void ble_adv_set(int part, const ble_adv_part_t *p)
{
    if (!p) {
        s_dirty |= s_has[part];
        s_has[part] = false;
        return;
    }
    if (s_has[part] && !memcmp(&s_part[part], p, sizeof *p)) {
        return;
    }
    s_part[part] = *p;
    s_has[part] = true;
    s_dirty = true;
}

void ble_gap_conn_foreach_handle(ble_gap_conn_foreach_handle_fn *cb, void *arg);  // (NimBLE, no public header)

static int count_conn(uint16_t conn, void *arg)
{
    (void)conn;
    (*(int *)arg)++;
    return 0;
}
bool ble_adv_full(void)
{
    int n = 0;
    ble_gap_conn_foreach_handle(count_conn, &n);
    return n >= CONFIG_BT_NIMBLE_MAX_CONNECTIONS;
}

// the links of this set: the security events (the users get the others with their listeners)
static int adv_gap(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        s_conn_at = esp_timer_get_time() / 1000;
        s_ours = false;  // (the controller ended the set: ble_adv_tick starts it again)
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        s_ours = false;
        return 0;
    default:
        return ble_core_sec_event(ev);
    }
}

static void start(int k, bool log)
{
    const ble_adv_part_t *p = &s_part[k];
    struct ble_gap_adv_params ap = {
            .conn_mode = BLE_GAP_CONN_MODE_UND,
            .disc_mode = BLE_GAP_DISC_MODE_GEN,
            .itvl_min = p->itvl_min,
            .itvl_max = p->itvl_max,
    };
    int rc = ble_gap_adv_set_data(p->adv, p->adv_n);
    if (rc == 0) {
        rc = ble_gap_adv_rsp_set_data(p->rsp, p->rsp_n);
    }
    if (rc == 0) {
        rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &ap, adv_gap, NULL);
    }
    if (rc == 0) {
        s_ours = true;
        s_turn = k;
        if (log || s_fails) {
            ESP_LOGI(TAG, "advertising: %s%s (%d-%d ms)", k == ADV_PART_IOS ? "the iPhone link" : "the app services",
                     s_has[!k] ? ", in turns with the other part" : "", p->itvl_min * 5 / 8, p->itvl_max * 5 / 8);
        }
        s_fails = 0;
        s_last_rc = 0;
        return;
    }
    // (ENOMEM: NimBLE has no room for one more link now; EALREADY/EBUSY: another advertiser. Each new code once.)
    s_fails++;
    if (rc != s_last_rc) {
        s_last_rc = rc;
        ESP_LOGW(TAG, "advertising failed: %d (the board tries again each second)", rc);
    }
}

void ble_adv_tick(int64_t now)
{
    const bool ready = ble_core_ready();
    if (ready != s_was_ready) {
        s_was_ready = ready;
        s_ours = false;
        s_dirty = true;
        if (ready && !(ble_core_users() & BLE_USER_PAD)) {
            ble_svc_gap_device_name_set(ble_adv_name());  // (the gamepad has its own name)
        }
    }
    const bool any = s_has[0] || s_has[1];
    if (!ready || (!any && !s_ours)) {
        return;
    }
    // the part of now: the other one after a turn (when both are there)
    int k = s_has[s_turn] ? s_turn : !s_turn;
    if (s_has[0] && s_has[1] && now >= s_turn_at) {
        k = !s_turn;
    }
    const bool change = s_dirty || k != s_turn || !any;
    if (ble_gap_adv_active()) {
        // (a connection that came while the set started again for a turn leaves a set that NimBLE runs for nobody: it is
        // this one, so it starts again. Else another advertiser has the set: this one waits)
        const bool stale = !s_ours && now - s_conn_at < STALE_MS;
        if (!stale && (!s_ours || !change)) {
            return;
        }
        ble_gap_adv_stop();
        s_ours = false;
    }
    if (!any || now < s_retry_at || ble_adv_full()) {
        return;
    }
    const bool log = s_dirty;
    s_dirty = false;
    start(k, log);
    if (s_ours) {
        s_turn_at = now + ADV_TURN_MS;
    } else {
        s_retry_at = now + RETRY_MS;
        s_dirty = log;
    }
}
#endif
