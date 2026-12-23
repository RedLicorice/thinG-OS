// The remote shutter of the iPhone (ble_shutter.h): a user of the BLE stack (ble_core.h) with the HID service of NimBLE
// and one report, a consumer control key. All logs have the tag "shutter".
//
// ONLY A MEDIA KEY, NO KEYBOARD: a keyboard in the report map would hide the keyboard of the screen of the iPhone.
// ONLY WHILE THE APP IS OPEN: the stack starts again with the HID service and once more without it (the link of the
// iPhone comes back by itself in 1-2 s). The phone keeps the services of a bonded board, so it gets Service Changed at
// the first link with each new table (ble_shutter_host_ready).
#include "sdkconfig.h"
#if CONFIG_TFN_IOS_LINK
#include <string.h>
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "services/dis/ble_svc_dis.h"
#include "services/gatt/ble_svc_gatt.h"
#include "services/hid/ble_svc_hid.h"
#include "app.h"
#include "settings.h"
#include "ble_core.h"
#include "ble_shutter.h"
#include "bt_pad.h"

static const char *TAG = "shutter";

#define CONN_NONE  BLE_HS_CONN_HANDLE_NONE
#define REPORT_ID  1
#define KEY_VOL_UP 0x00E9      // the consumer usage VOLUME INCREMENT
#define PRESS_MS   80          // the key is down this long (a long press takes a video in the Camera app)
#define RETRY_MS   20          // the release found no free buffer
#define KEEP_MS    2000        // a quick switch between apps does not restart the stack
#define KEY_TABLE  "shut_tab"  // the store: the HID service was in the last table

static const uint8_t REPORT_MAP[] = {
        0x05, 0x0C,             // Usage Page (Consumer)
        0x09, 0x01,             // Usage (Consumer Control)
        0xA1, 0x01,             // Collection (Application)
        0x85, REPORT_ID,        //   Report ID
        0x15, 0x00,             //   Logical Minimum (0)
        0x26, 0xFF,      0x03,  //   Logical Maximum (1023)
        0x19, 0x00,             //   Usage Minimum (0)
        0x2A, 0xFF,      0x03,  //   Usage Maximum (1023)
        0x75, 0x10,             //   Report Size (16)
        0x95, 0x01,             //   Report Count (1)
        0x81, 0x00,             //   Input (Data, Array)
        0xC0,                   // End Collection
};
// the vendor id source (2 = USB), the vendor (Espressif), the product, the version: little endian
static const char PNP_ID[7] = {0x02, 0x3A, 0x30, 0x02, 0x00, 0x00, 0x01};

static const app_t *s_owner;
static bool s_on;  // a user of the stack
static uint16_t s_report;
static volatile uint16_t s_conn = CONN_NONE;  // the central that takes the key
static struct ble_gap_event_listener s_listener;
static bool s_listening;

static void key_up(void);
static void gone(void);
static ble_timer_t s_up_t = BLE_TIMER(key_up);  // (the host task)
static ble_later_t s_gone_l = BLE_LATER(gone);  // (the app task)

static bool send(uint16_t usage)
{
    const uint8_t r[2] = {usage & 0xFF, usage >> 8};
    const uint16_t c = s_conn;
    if (c == CONN_NONE) {
        return false;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(r, sizeof r);
    return om && ble_gatts_notify_custom(c, s_report, om) == 0;  // (it takes om, also at an error)
}

static void key_up(void)
{
    if (!send(0) && s_conn != CONN_NONE) {
        ble_timer_arm(&s_up_t, RETRY_MS);  // (no event tells when NimBLE has a buffer again; a key must not stay down)
    }
}

static int listen(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    struct ble_gap_conn_desc d;
    if (ev->type == BLE_GAP_EVENT_SUBSCRIBE && ev->subscribe.attr_handle == s_report) {
        const uint16_t c = ev->subscribe.conn_handle;
        // (only a bonded phone: another central gets no key)
        if (ev->subscribe.cur_notify && ble_gap_conn_find(c, &d) == 0 && d.sec_state.encrypted && d.sec_state.bonded) {
            s_conn = c;
            ESP_LOGI(TAG, "conn %d took the shutter key", c);
        } else if (s_conn == c) {
            s_conn = CONN_NONE;
        }
    } else if (ev->type == BLE_GAP_EVENT_DISCONNECT && ev->disconnect.conn.conn_handle == s_conn) {
        s_conn = CONN_NONE;
    }
    return 0;
}

// ---------------------------------------------------------------- the user of the stack (ble_core.h)
static bool shutter_gatt(void)
{
    struct ble_svc_hid_params p = {0};
    memcpy(p.report_map, REPORT_MAP, sizeof REPORT_MAP);
    p.report_map_len = sizeof REPORT_MAP;
    p.hid_info = 0x02000111;  // HID 1.11, no country, "normally connectable"
    p.proto_mode_present = 1;
    p.proto_mode = BLE_SVC_HID_PROTO_MODE_REPORT;
    p.rpts[0].id = REPORT_ID;
    p.rpts[0].type = BLE_SVC_HID_RPT_TYPE_INPUT;
    p.rpts[0].len = 2;
    p.rpts_len = 1;
    const int rc = ble_svc_hid_add(p);
    if (rc != 0) {
        ESP_LOGE(TAG, "the HID service: %d", rc);
        return false;
    }
    ble_svc_dis_init();  // (HID over GATT wants the device information with the PnP id)
    ble_svc_dis_pnp_id_set(PNP_ID);
    ble_svc_hid_init();
    return true;
}

static void shutter_sync(void)
{
    s_conn = CONN_NONE;
    if (ble_gatts_find_chr(BLE_UUID16_DECLARE(BLE_SVC_HID_UUID16), BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_RPT), NULL,
                           &s_report) != 0) {
        ESP_LOGE(TAG, "no HID service in the table");
        return;
    }
    if (!s_listening) {
        s_listening = ble_gap_event_listener_register(&s_listener, listen, NULL) == 0;
    }
}

static void shutter_stop(void)
{
    if (s_listening) {
        ble_gap_event_listener_unregister(&s_listener);
        s_listening = false;
    }
    s_conn = CONN_NONE;
    ble_svc_hid_reset();  // (its memory; ble_core.c takes the table down, ble_svc_dis_init frees its old data)
}

// the open app changed (the app task)
static void shutter_app(void)
{
    if (app_current() == s_owner) {
        ble_later_stop(&s_gone_l);
    } else {
        ble_later_arm(&s_gone_l, KEEP_MS);
    }
}
static void gone(void)
{
    if (s_on && app_current() != s_owner) {
        s_on = false;
        ble_core_release(BLE_USER_SHUTTER);
    }
}

static const ble_user_ops_t SHUTTER_OPS = {
        .gatt = shutter_gatt, .sync = shutter_sync, .stop = shutter_stop, .app = shutter_app};

void ble_shutter_host_ready(void)
{
    const uint32_t in = s_on;
    if (store_get(KEY_TABLE, 0) != in) {
        ble_svc_gatt_changed(0x0001, 0xFFFF);
        store_set(KEY_TABLE, in);
    }
}

// ---------------------------------------------------------------- the API
bool ble_shutter_start(void)
{
    s_owner = app_current();
    ble_later_stop(&s_gone_l);
    if (s_on) {
        return true;
    }
    bt_pad_stop();  // (GAMEPAD and BT KEYS keep the radio and the HID service for 2 s after they close)
    s_on = true;    // (first: the host task reads it at its start)
    if (!ble_core_acquire(BLE_USER_SHUTTER, &SHUTTER_OPS)) {
        s_on = false;
        ESP_LOGW(TAG, "the BLE stack did not start");
    }
    return s_on;
}

bool ble_shutter_ready(void)
{
    return s_conn != CONN_NONE;
}

bool ble_shutter_press(void)
{
    if (!send(KEY_VOL_UP)) {
        return false;
    }
    ble_timer_arm(&s_up_t, PRESS_MS);
    ESP_LOGI(TAG, "the shutter key");
    return true;
}
#endif  // CONFIG_TFN_IOS_LINK
