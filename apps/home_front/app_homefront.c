// HOME FRONT: the alerts of Pikud HaOref for the chosen places.
//   HOME     the watch ON / OFF, the chosen places, the alerts in Israel now (this app reads them each 2.5 s while it
//            is open), the link, the last alert of this board, TEST
//   AREAS    the 33 areas of Pikud HaOref, with the count of the chosen places in each one
//   PLACES   the places of one area (a tap chooses or frees a place; ALL, CLEAR); the seconds to the protected space
//   NOW      the places with an alert now (all of Israel)
//   ALERT    the full screen of an alert: red (an alert: the time to the protected space, then the stay), amber (an
//            update), green (the event ended); STOP THE SIREN
// THE LAYERS: the watch in the background is the background service of this app (hf_svc.c, the watcher of the app
// file: tfn/watch.h watch_service): it reads the settings file that this app writes (libs/oref/oref_core.inc), and at
// an alert it writes /data/oref_last.txt and the key "oref_seq", then tfn_notify_alert() wakes the screen, plays the
// alert sound and opens this app with the argument "alert". This app then shows the ALERT screen and plays the siren.
// While this app is open, it also watches itself (hf_watch.inc: the same match). When the user stops the service
// (SETUP > NOTIFICATIONS), HOME says that the alerts come only while the app is open.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tfn/app.h"
#include "tfn/audio.h"
#include "tfn/board.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "tfn/gfx.h"
#include "tfn/input.h"
#include "tfn/kfont.h"
#include "tfn/settings.h"
#include "tfn/tz.h"
#include "tfn/sysui.h"
#include "tfn/uikit.h"
#include "tfn/watch.h"
#include "tfn/net.h"
#include "tfn/wifi.h"
#include "tfdraw/tfdraw.h"
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
typedef void *TaskHandle_t;
#define pdMS_TO_TICKS(ms) (ms)
static inline void vTaskDelay(int t)
{
    (void)t;
}
#endif
#include "tfnet/tfnet.h"
#include "oref/oref_core.inc"

static bool s_he;  // the language: false English, true Hebrew
#include "hf_text.inc"
#include "hf_places.inc"

#define BAR BOARD_BAR_SCREEN
static int64_t s_now;  // ms
static int64_t ms_now(void)
{
    return esp_timer_get_time() / 1000;
}
static char s_toast[96];
static int64_t s_toast_t;
static void toast(const char *s)
{
    snprintf(s_toast, sizeof s_toast, "%s", s);
    s_toast_t = s_now;
}

// ================================================================ the settings (the file of the service)
static oref_cfg_t s_cfg;
static bool s_chosen[HF_NPLACE];
static void chosen_from_cfg(void)
{
    for (int i = 0; i < HF_NPLACE; i++) {
        s_chosen[i] = oref_cfg_find(&s_cfg, HF_PLACES[i].name[1]) >= 0;
    }
}
// write the file, and tell the service (a new "oref_ver")
static void cfg_save(void)
{
    oref_cfg_write(OREF_CFG, &s_cfg);
    store_set("oref_ver", store_get("oref_ver", 0) + 1);
}
static bool place_set(int i, bool on)
{
    const char *n = HF_PLACES[i].name[1];
    const int k = oref_cfg_find(&s_cfg, n);
    if (on && k < 0) {
        if (s_cfg.n >= OREF_PLACES) {
            return false;
        }
        oref_cpy(s_cfg.place[s_cfg.n++], OREF_LABEL, n);
    }
    if (!on && k >= 0) {
        memmove(s_cfg.place[k], s_cfg.place[k + 1], (size_t)(s_cfg.n - k - 1) * OREF_LABEL);
        s_cfg.n--;
    }
    s_chosen[i] = on;
    return true;
}
static int area_count(int a)
{
    int n = 0;
    for (int i = HF_AREA0[a]; i < HF_AREA0[a + 1]; i++) {
        n += s_chosen[i];
    }
    return n;
}
static int place_of(const char *he)
{
    for (int i = 0; i < HF_NPLACE; i++) {
        if (!strcmp(HF_PLACES[i].name[1], he)) {
            return i;
        }
    }
    return -1;
}
// the name of a place for the screen (English: the English name of the list; a place not in the list: as it came)
static const char *place_name(const char *he)
{
    if (s_he) {
        return he;
    }
    const int i = place_of(he);
    return i >= 0 ? HF_PLACES[i].name[0] : he;
}

// ================================================================ the live view (a task of the app: one GET a time)
#define BODY_MAX (24 * 1024)
static char *s_body;
static oref_alert_t s_live;  // the last answer
static bool s_live_new;      // a new answer for the watch of this app (hf_watch.inc)
static volatile int s_rq_gen, s_rq_done, s_rq_st, s_rq_len;
static volatile bool s_task_run, s_task_alive, s_cancel;
static TaskHandle_t s_task;
static TaskHandle_t volatile s_orphan;  // the task of a left app that is still in a link (it deletes itself)
static char s_url[sizeof s_cfg.url];
static int64_t s_rq_at, s_next_at, s_ok_at;
static bool s_pending;
static int s_link;  // 0 waits, 1 OK, 2 no link, 3 no WiFi
#define HF_HDR "Referer: https://www.oref.org.il/\r\nX-Requested-With: XMLHttpRequest\r\n"
static void net_once(void)
{
    int st = 0;
    const int n = tn_fetch("GET", s_url, HF_HDR, NULL, 0, s_body, BODY_MAX, 6000, &s_cancel, &st);
    s_rq_st = st;
    s_rq_len = n;
}
#ifdef ESP_PLATFORM
static void net_task(void *arg)
{
    (void)arg;
    int seen = 0;
    while (s_task_run) {
        if (s_rq_gen == seen) {
            vTaskDelay(pdMS_TO_TICKS(30));
            continue;
        }
        seen = s_rq_gen;
        net_once();
        s_rq_done = seen;
    }
    s_task_alive = false;
    for (;;) {  // (leave() deletes the task; a task that leave() left in a link deletes itself)
        if (s_orphan) {
            TaskHandle_t me = s_orphan;
            s_orphan = NULL;
            vTaskDeleteWithCaps(me);
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
#endif
static bool task_start(void)
{
#ifdef ESP_PLATFORM
    for (int i = 0; i < 150 && s_orphan; i++) {
        vTaskDelay(pdMS_TO_TICKS(20));  // (the task of the last open)
    }
    if (s_orphan) {
        return false;  // (it still uses the body)
    }
#endif
    if (!s_body) {
        s_body = heap_caps_malloc(BODY_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_body) {
        return false;
    }
    s_rq_gen = s_rq_done = 0;
    s_pending = false;
    s_next_at = 0;
    s_task_run = true;
    s_task_alive = true;
    s_cancel = false;
#ifdef ESP_PLATFORM
    // the stack in PSRAM (this task never writes the flash: the app task writes the files)
    if (xTaskCreatePinnedToCoreWithCaps(net_task, "hfnet", 12288, NULL, 3, &s_task, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_task_alive = false;
        return false;
    }
#endif
    return true;
}
static void task_stop(void)
{
    s_cancel = true;
    s_task_run = false;
#ifdef ESP_PLATFORM
    for (int i = 0; i < 300 && s_task_alive; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (s_task && !s_task_alive) {
        vTaskDeleteWithCaps(s_task);
    } else if (s_task) {
        // (the task is still in a link, for example a read of 6 s: it writes into the body until its end. So the body
        // stays; the task deletes itself at its end, and the loader frees the body when the app unloads)
        s_orphan = s_task;
        s_task = NULL;
        return;
    }
#endif
    s_task = NULL;
    s_task_alive = false;
    free(s_body);
    s_body = NULL;
}
static void net_tick(void)
{
    if (!s_task_alive || !s_body) {
        return;
    }
#ifndef ESP_PLATFORM
    if (s_pending && s_rq_done != s_rq_gen) {  // (the PC: no task)
        net_once();
        s_rq_done = s_rq_gen;
    }
#endif
    if (s_pending) {
        if (s_rq_done != s_rq_gen) {
            if (s_now - s_rq_at > 12000) {
                s_link = 2;  // (a slow answer: no link for now)
            }
            return;
        }
        s_pending = false;
        if (s_rq_st == 200 && s_rq_len >= 0) {
            s_link = 1;
            s_ok_at = s_now;
            if (!oref_parse(s_body, s_rq_len, &s_live)) {
                s_live.n = 0;
            }
            s_live_new = true;
        } else {
            s_link = 2;
            s_live.n = 0;
        }
        s_next_at = s_now + (s_link == 1 ? 2500 : 5000);
    }
    if (s_now < s_next_at) {
        return;
    }
    if (!net_online()) {
        s_link = 3;
        s_next_at = s_now + 2000;
        return;
    }
    snprintf(s_url, sizeof s_url, "%s", s_cfg.url[0] ? s_cfg.url : OREF_URL);
    s_cancel = false;
    s_rq_at = s_now;
    s_pending = true;
    s_rq_gen++;
}

// ================================================================ the last alert of this board (the file of the service)
typedef struct {
    uint32_t seq;
    int64_t time;  // epoch s
    int kind, n;
    bool test;
    char title[160], desc[224];
    char place[OREF_PLACES][OREF_LABEL];
    int shelter;  // the shortest time to the protected space of its places (s)
} last_t;
static last_t s_last;
static uint32_t s_seq_seen;
static bool last_read(void)
{
    static char b[4096];
    memset(&s_last, 0, sizeof s_last);
    if (oref_read_all(OREF_LAST, b, sizeof b) < 0) {
        return false;
    }
    s_last.shelter = 90;
    int sh = 999;
    char *p = b;
    for (char *ln; (ln = oref_line(&p));) {
        if (!strncmp(ln, "seq ", 4)) {
            s_last.seq = (uint32_t)oref_num(ln + 4);
        } else if (!strncmp(ln, "time ", 5)) {
            s_last.time = oref_num(ln + 5);
        } else if (!strncmp(ln, "kind ", 5)) {
            s_last.kind = (int)oref_num(ln + 5);
        } else if (!strncmp(ln, "test 1", 6)) {
            s_last.test = true;
        } else if (!strncmp(ln, "title ", 6)) {
            oref_cpy(s_last.title, sizeof s_last.title, ln + 6);
        } else if (!strncmp(ln, "desc ", 5)) {
            oref_cpy(s_last.desc, sizeof s_last.desc, ln + 5);
        } else if (!strncmp(ln, "place ", 6) && s_last.n < OREF_PLACES) {
            oref_cpy(s_last.place[s_last.n++], OREF_LABEL, ln + 6);
            const int i = place_of(ln + 6);
            if (i >= 0 && HF_PLACES[i].shelter < sh) {
                sh = HF_PLACES[i].shelter;
            }
        }
    }
    if (sh != 999) {
        s_last.shelter = sh;
    }
    return s_last.seq != 0;
}

// ================================================================ the screens
enum {
    SC_HOME,
    SC_AREAS,
    SC_PLACES,
    SC_NOW,
    SC_ALERT
};
static int s_scr, s_area;
static float s_scroll;
static bool s_down, s_drag;
static int s_dy0;
static float s_scroll0;
static int s_fw;  // the background service of this app (hf_svc.c): 1 it runs, 2 not (stopped or off)
static int64_t s_test_at;
static void open_alert(void)
{
    if (last_read()) {
        s_seq_seen = s_last.seq;
        s_scr = SC_ALERT;
        s_scroll = 0;
    }
}
static bool siren_may_run(void)
{
    return s_last.kind == OREF_ALERT && s_cfg.sound && store_get("oref_stop", 0) != s_last.seq &&
           time(NULL) - s_last.time < 90;
}

// ================================================================ the settings panel
enum {
    PI_LANG,
    PI_SOUND,
    PI_VOL,
    PI_UPD
};
static const char *const LANG_VALS[] = {"ENGLISH", "אנגלית", "HEBREW", "עברית"};
static const char *const ONOFF[] = {"OFF", "כבוי", "ON", "פועל"};
static const char *const VOL_VALS[] = {"LOW", "חלש", "MEDIUM", "בינוני", "HIGH", "חזק"};
static pitem_t s_items[] = {
        {PI_PICK, PI_LANG, 2, 1, {"LANGUAGE", "שפה"}, LANG_VALS, "oref_lang"},
        {PI_PICK, PI_SOUND, 2, 0, {"THE SIREN", "הצופר"}, ONOFF, NULL},
        {PI_PICK, PI_VOL, 3, 0, {"VOLUME", "עוצמה"}, VOL_VALS, NULL},
        {PI_PICK, PI_UPD, 2, 0, {"THE UPDATES", "העדכונים"}, ONOFF, NULL},
};
#define NITEMS ((int)(sizeof(s_items) / sizeof(s_items[0])))
static bool item_shown(int id)
{
    (void)id;
    return true;
}
static int item_get(int id)
{
    switch (id) {
    case PI_SOUND:
        return s_cfg.sound;
    case PI_VOL:
        return s_cfg.vol < 55 ? 0 : s_cfg.vol < 85 ? 1 : 2;
    case PI_UPD:
        return s_cfg.updates;
    default:
        return 0;
    }
}
static void item_set(int id, int v)
{
    static const uint8_t VOL[3] = {40, 70, 100};
    switch (id) {
    case PI_LANG:
        s_he = v == 1;
        return;
    case PI_SOUND:
        s_cfg.sound = v != 0;
        break;
    case PI_VOL:
        s_cfg.vol = VOL[v < 0 ? 0 : v > 2 ? 2 : v];
        break;
    case PI_UPD:
        s_cfg.updates = v != 0;
        break;
    }
    cfg_save();
}
static void panel_opened(void)
{
    s_down = s_drag = false;
}
static const pitems_t PANEL = {s_items, NITEMS, item_shown, item_get, item_set, panel_opened, panel_opened};

#include "hf_watch.inc"
#include "hf_draw.inc"

// ================================================================ the touches
static void input(const input_event_t *ev)
{
    const int y = ev->y - rl_oy;  // (the round frame: the point in the middle box)
    switch (ev->kind) {
    case IN_DOWN:
        s_down = true;
        s_drag = false;
        s_dy0 = y;
        s_scroll0 = s_scroll;
        break;
    case IN_MOVE:
        if (s_down && !s_drag && abs(y - s_dy0) > 8) {
            s_drag = true;
            input_tap_cancel();
        }
        if (s_drag) {
            s_scroll = s_scroll0 - (float)(y - s_dy0);
            if (s_scroll < 0) {
                s_scroll = 0;
            }
        }
        break;
    case IN_UP:
        s_down = s_drag = false;
        break;
    case IN_TAP: {
        const int h = hit_at(ev->x, ev->y);  // (the targets keep the points of the screen)
        if (h >= 0) {
            hit_do(h);
        }
        break;
    }
    default:
        break;
    }
}

// ================================================================ enter / leave / update
static void enter(int64_t now)
{
    (void)now;
    s_now = ms_now();
    s_he = store_get("oref_lang", 1) == 1;  // (Hebrew when nothing is saved)
    oref_cfg_read(OREF_CFG, &s_cfg);
    chosen_from_cfg();
    s_scr = SC_HOME;
    s_scroll = 0;
    s_down = s_drag = false;
    s_toast[0] = 0;
    s_link = 0;
    s_live.n = 0;
    s_test_at = 0;
    s_live_new = false;
    s_siren_next = 0;
    s_hf_seen[0] = 0;
    s_fw = watch_service_state() == WATCH_SVC_RUNS ? 1 : 2;
    last_read();
    s_seq_seen = store_get("oref_seq", 0);
    if (!strcmp(app_launch_arg(), "alert")) {
        open_alert();  // (the service opened this app: the siren of the alert)
        hf_sound(s_last.kind);
    }
    task_start();
    sysui_panel_items(&PANEL);
}
static void leave(void)
{
    task_stop();
    store_set("oref_lang", s_he);
}
static void update(int64_t now)
{
    (void)now;
    s_now = ms_now();
    net_tick();
    if (s_live_new) {
        s_live_new = false;
        hf_watch_check();
    }
    hf_watch_siren();
    // the state of the service; a new alert of the service while the app is open
    static int64_t s_chk;
    if (s_now - s_chk >= 500) {
        s_chk = s_now;
        s_fw = watch_service_state() == WATCH_SVC_RUNS ? 1 : 2;
        const uint32_t sq = store_get("oref_seq", 0);
        if (sq != s_seq_seen) {
            s_seq_seen = sq;
            open_alert();
            hf_sound(s_last.kind);
        }
    }
}
static bool keep_on(void)
{
    return s_scr == SC_ALERT;
}
const app_t app_homefront = {
        .name = "HOME FRONT",
        .landscape = true,
        .round = APP_ROUND_HI,  // (the round boards: the native round frame, the round layout of hf_draw.inc)
        .enter = enter,
        .leave = leave,
        .input = input,
        .update = update,
        .render = render,
        .draw_icon = icon,
        .keep_on = keep_on,
};
