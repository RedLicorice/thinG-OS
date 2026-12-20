// The advertising sets of the background users of the BLE stack (see ble_adv.h). All logs have the tag "bleadv".
// Everything here runs on the host task (ble_timer_t), except ble_adv_set (any task: it arms the timer of its part).
#include "sdkconfig.h"
#if CONFIG_TFN_IOS_LINK || CONFIG_TFN_APP_GATT
#if !CONFIG_BT_NIMBLE_EXT_ADV || CONFIG_BT_NIMBLE_MAX_EXT_ADV_INSTANCES < 2
#error "The iPhone link and the services of the apps need CONFIG_BT_NIMBLE_EXT_ADV with 2 more advertising instances"
#endif
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "services/gap/ble_svc_gap.h"
#include "ble_core.h"
#include "ble_adv.h"
#include "ble_adv_core.h"
#include "friends.h"

static const char *TAG = "bleadv";

#define INST0    1     // the instance of the first part (the instance 0 is the legacy API: ble_core.c)
#define RETRY_MS 1000  // a start that the controller refused: the first wait (then 2x each time, up to 64 s)

static const char *const PART_NAME[ADV_PARTS] = {"the iPhone link", "the app services"};
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static ble_adv_part_t s_part[ADV_PARTS];
static bool s_has[ADV_PARTS];
static bool s_changed[ADV_PARTS];  // the part changed since the last start of its set
static int s_fails[ADV_PARTS], s_last_rc[ADV_PARTS];
static struct ble_gap_event_listener s_listener;
static bool s_listening;
static char s_name[30];

static void apply_ios(void);
static void apply_gatt(void);
static ble_timer_t s_tm[ADV_PARTS] = {BLE_TIMER(apply_ios), BLE_TIMER(apply_gatt)};

const char *ble_adv_name(void)
{
    snprintf(s_name, sizeof s_name, "%s", friends_my_name()[0] ? friends_my_name() : "TFN");
    return s_name;
}

void ble_adv_set(int part, const ble_adv_part_t *p)
{
    taskENTER_CRITICAL(&s_lock);
    const bool ch = p ? !s_has[part] || memcmp(&s_part[part], p, sizeof *p) : s_has[part];
    if (p && ch) {
        s_part[part] = *p;
    }
    s_has[part] = p != NULL;
    s_changed[part] |= ch;
    taskEXIT_CRITICAL(&s_lock);
    if (ch) {
        ble_timer_arm(&s_tm[part], 0);
    }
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

// the events of a set and of the links that it makes: the end of the set; the security events (the users get the
// others with their listeners)
static int adv_gap(struct ble_gap_event *ev, void *arg)
{
    switch (ev->type) {
    case BLE_GAP_EVENT_ADV_COMPLETE:
        ble_timer_arm(&s_tm[(int)(intptr_t)arg],
                      0);  // (a connection ended the set: it starts again while there is room)
        return 0;
    case BLE_GAP_EVENT_CONNECT:
        return 0;
    default:
        return ble_core_sec_event(ev);
    }
}

// all the links: the sets stop when the last free connection goes, and start again when one is free
static int adv_listen(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    const bool full = ev->type == BLE_GAP_EVENT_CONNECT && ev->connect.status == 0 && ble_adv_full();
    if (full || ev->type == BLE_GAP_EVENT_DISCONNECT) {
        for (int k = 0; k < ADV_PARTS; k++) {
            ble_timer_arm(&s_tm[k], 0);  // (after this event: NimBLE frees the link of a disconnection first)
        }
    }
    return 0;
}

static int start(int k, const ble_adv_part_t *p)
{
    const int inst = INST0 + k;
    const struct ble_gap_ext_adv_params ap = {
            .legacy_pdu = 1,
            .connectable = 1,
            .scannable = 1,
            .itvl_min = p->itvl_min,
            .itvl_max = p->itvl_max,
            .own_addr_type = BLE_OWN_ADDR_PUBLIC,
            .primary_phy = BLE_HCI_LE_PHY_1M,
            .secondary_phy = BLE_HCI_LE_PHY_1M,
            .tx_power = 127,  // (no preference: the default power of the controller)
            .sid = (uint8_t)inst,
    };
    struct os_mbuf *om;
    int rc = ble_gap_ext_adv_configure(inst, &ap, NULL, adv_gap, (void *)(intptr_t)k);
    if (rc == 0) {
        om = ble_hs_mbuf_from_flat(p->adv, p->adv_n);
        rc = om ? ble_gap_ext_adv_set_data(inst, om) : BLE_HS_ENOMEM;  // (it takes om)
    }
    if (rc == 0) {
        om = ble_hs_mbuf_from_flat(p->rsp, p->rsp_n);
        rc = om ? ble_gap_ext_adv_rsp_set_data(inst, om) : BLE_HS_ENOMEM;
    }
    return rc ? rc : ble_gap_ext_adv_start(inst, 0, 0);
}

// the set of a part now (the host task)
static void apply(int k)
{
    const int inst = INST0 + k;
    taskENTER_CRITICAL(&s_lock);
    const bool has = s_has[k], changed = s_changed[k];
    const ble_adv_part_t p = s_part[k];
    s_changed[k] = false;
    taskEXIT_CRITICAL(&s_lock);
    const bool active = ble_gap_ext_adv_active(inst);
    const bool pad = ble_core_users() & BLE_USER_PAD;
    const adv_do_t d = ble_adv_decide(ble_core_ready(), pad, has, changed, active, ble_adv_full());
    if (d == ADV_DO_NOTHING && active) {
        return;  // (it runs with the same part)
    }
    if (active) {
        ble_gap_ext_adv_stop(inst);  // (no ADV_COMPLETE for a stop of the host)
    }
    if (d != ADV_DO_START) {
        // a set that cannot run goes out of the controller: its activity is free (CONFIG_BT_CTRL_BLE_MAX_ACT: 3 links
        // and a scan then fit). (EALREADY: it was out; the start configures it again.)
        ble_gap_ext_adv_remove(inst);
        if (changed && !has) {
            ESP_LOGI(TAG, "advertising: %s off", PART_NAME[k]);
        }
        return;
    }
    const int rc = start(k, &p);
    if (rc == 0) {
        if (changed || s_fails[k]) {
            ESP_LOGI(TAG, "advertising: %s (%d-%d ms, set %d)", PART_NAME[k], p.itvl_min * 5 / 8, p.itvl_max * 5 / 8,
                     inst);
        }
        s_fails[k] = 0;
        s_last_rc[k] = 0;
        return;
    }
    // (the controller refused the start: no event tells when it would take it, so it tries again after a wait that
    // doubles. ENOMEM: NimBLE has no room for one more link now. Each new code once in the log.)
    if (rc != s_last_rc[k]) {
        s_last_rc[k] = rc;
        ESP_LOGW(TAG, "advertising of %s failed: %d (the board tries again)", PART_NAME[k], rc);
    }
    taskENTER_CRITICAL(&s_lock);
    s_changed[k] |= changed;
    taskEXIT_CRITICAL(&s_lock);
    const int shift = s_fails[k] < 6 ? s_fails[k] : 6;
    s_fails[k]++;
    ble_timer_arm(&s_tm[k], RETRY_MS << shift);
}
static void apply_ios(void)
{
    apply(ADV_PART_IOS);
}
static void apply_gatt(void)
{
    apply(ADV_PART_GATT);
}

void ble_adv_host_sync(void)
{
    if (!s_listening) {
        s_listening = ble_gap_event_listener_register(&s_listener, adv_listen, NULL) == 0;
    }
    if (!(ble_core_users() & BLE_USER_PAD)) {
        ble_svc_gap_device_name_set(ble_adv_name());  // (the gamepad has its own name)
    }
    for (int k = 0; k < ADV_PARTS; k++) {
        taskENTER_CRITICAL(&s_lock);
        s_changed[k] = s_has[k];  // (a new start of the host: the log tells the sets again)
        taskEXIT_CRITICAL(&s_lock);
        s_fails[k] = 0;
        ble_timer_arm(&s_tm[k], 0);
    }
}

void ble_adv_host_stop(void)
{
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
}
#endif
