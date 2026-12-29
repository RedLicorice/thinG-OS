// The simulator: the background services of the watchers (watch.h) and the alerts (tfn_notify_alert, notify.h).
// The board loads watch.elf of an installed app; here each app of the build with a watcher ("watch" of main/apps.json)
// has its watcher built in (simulator/build.py writes the list into sim_watch.inc). The watch task calls init() of each
// watcher, then runs the service ticks with the rules of main/watch_svc.c (the same file as the board). There are no
// background rounds (check()) here: the simulator has no network for them. A test gives the web requests of tfn/web.h
// (tfnsim_web) in place of the web server; main/app_web.c is the file of the board.
// An alert does what notify.c does on the board: the wake of the screen, the alert sound, the open of the app (the log
// line "alert of <app>" tells the tests about it).
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "app_web.h"
#include "audio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "notify.h"
#include "sim.h"
#include "tfn_app.h"
#include "watch.h"

typedef struct {
    const char *name;  // the menu name of the app
    const watch_t *w;
} sim_watch_t;
#define SIM_WATCH(name, sym) {name, &sym},
#if __has_include("sim_watch.inc")
#include "sim_watch.inc"  // (simulator/build.py: SIM_WATCH_DECL lines, then SIM_WATCH_LIST)
static const sim_watch_t WATCHERS[] = {SIM_WATCH_LIST{NULL, NULL}};
#else
static const sim_watch_t WATCHERS[] = {{NULL, NULL}};
#endif

static const char *TAG = "watch";
static volatile int s_cur = -1;  // the watcher that runs now on the watch task
static TaskHandle_t s_task;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

bool watch_service(uint32_t period_ms, void (*tick)(void))
{
    if (s_cur < 0 || xTaskGetCurrentTaskHandle() != s_task) {
        return false;
    }
    const char *name = WATCHERS[s_cur].name;
    const int i = watch_svc_add(s_cur, name, name, 1, period_ms, tick, now_ms());
    if (i >= 0) {
        ESP_LOGI(TAG, "%s: a background service, a tick each %lu ms", name, (unsigned long)watch_svc_tab[i].period);
    }
    return i >= 0;
}

// ---------------------------------------------------------------- the web requests (as main/tfn_watch.c)
static const char *owner(void)  // the app that calls: a watcher on the watch task, else the open app
{
    const app_t *a = app_current();
    return s_cur >= 0 && xTaskGetCurrentTaskHandle() == s_task ? WATCHERS[s_cur].name : a ? a->name : NULL;
}
static char s_sec[4][2][32];  // (the only secret that app_web.c keeps for an app: its key)
int tfn_secret_get_for(const char *id, const char *key, char *out, int max)
{
    (void)key;
    for (int i = 0; i < 4; i++) {
        if (!strcmp(s_sec[i][0], id)) {
            return snprintf(out, (size_t)max, "%s", s_sec[i][1]);
        }
    }
    return -1;
}
bool tfn_secret_set_for(const char *id, const char *key, const char *value)
{
    (void)key;
    for (int i = 0; i < 4; i++) {
        if (!s_sec[i][0][0] || !strcmp(s_sec[i][0], id)) {
            snprintf(s_sec[i][0], sizeof s_sec[i][0], "%s", id);
            snprintf(s_sec[i][1], sizeof s_sec[i][1], "%s", value);
            return true;
        }
    }
    return false;
}

bool tfn_web_serve(const char *kind, void (*fn)(const tfn_web_req_t *))
{
    const char *name = owner();
    const int i = s_cur >= 0 ? watch_svc_web(s_cur, name, name, 1, kind, fn) : -1;
    if (i >= 0) {
        ESP_LOGI(TAG, "%s: it answers web requests (%s)", name, kind);
    }
    return i >= 0;
}
int tfn_web_url(char *out, int max)
{
    return snprintf(out, (size_t)max, "http://192.168.1.20/x/ping");
}
int tfn_web_key(char *out, int max)
{
    return app_web_key_of(owner(), out, max, false);
}
bool tfn_web_key_new(void)
{
    char k[24];
    return app_web_key_of(owner(), k, sizeof k, true) > 0;
}
void *tfn_shared(size_t n)
{
    return app_web_shared(owner(), 1, n);
}
void app_web_kick(void)
{
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

// the requests of a test: one after the other in its own places
enum {
    W_FREE,
    W_ASKED,  // the main task gives it to app_web.c (a thread of the PC is no task of the firmware)
    W_OPEN,
    W_ENDED
};
static struct {
    volatile int state;
    volatile bool gone;  // the client went away
    char app[32], body[TFN_WEB_BODY + 1], head[4][64];
    char out[8192];
} s_web[TFN_WEB_MAX];

static bool web_put(void *conn, const char *text)
{
    const int i = (int)(intptr_t)conn;
    const size_t n = strlen(s_web[i].out);
    snprintf(s_web[i].out + n, sizeof s_web[i].out - n, "%s", text);
    return !s_web[i].gone;
}
static bool web_answer(void *conn, int status, const char *type, const char *body)
{
    char h[80];
    snprintf(h, sizeof h, "%d %s\n", status, type ? type : "");
    return web_put(conn, h) && web_put(conn, body ? body : "");
}
static bool web_stream(void *conn)
{
    return web_put(conn, "200 text/event-stream\n");
}
static void web_close(void *conn, bool ok, bool stream)
{
    (void)ok;
    (void)stream;
    s_web[(intptr_t)conn].state = W_ENDED;
}

void app_web_tick(void)  // (main.c, each frame)
{
    static const app_web_io_t IO = {web_answer, web_stream, web_put, web_close};
    for (int i = 0; i < TFN_WEB_MAX; i++) {
        if (s_web[i].state != W_ASKED) {
            continue;
        }
        const int svc = app_web_find(s_web[i].app);
        const app_web_in_t in = {.verb = "POST",
                                 .path = "",
                                 .body = s_web[i].body,
                                 .agent = s_web[i].head[0],
                                 .version = s_web[i].head[1],
                                 .method = s_web[i].head[2],
                                 .name = s_web[i].head[3],
                                 .len = (int)strlen(s_web[i].body)};
        s_web[i].state = W_OPEN;
        if (svc < 0 || !app_web_add(watch_svc_tab[svc].slot, &in, &IO, (void *)(intptr_t)i)) {
            web_answer((void *)(intptr_t)i, 503, "", "");
            s_web[i].state = W_ENDED;
        }
    }
}

// a POST to the web service of an app (its menu name), with the headers User-Agent, MCP-Protocol-Version, Mcp-Method and
// Mcp-Name; the place for tfnsim_web_read(), -1 = none free
SIM_API int tfnsim_web(const char *app, const char *body, const char *agent, const char *version, const char *method,
                       const char *name)
{
    for (int i = 0; i < TFN_WEB_MAX; i++) {
        if (s_web[i].state == W_FREE) {
            const char *const h[] = {agent, version, method, name};
            for (int k = 0; k < 4; k++) {
                snprintf(s_web[i].head[k], sizeof s_web[i].head[k], "%s", h[k]);
            }
            snprintf(s_web[i].app, sizeof s_web[i].app, "%s", app);
            snprintf(s_web[i].body, sizeof s_web[i].body, "%s", body);
            s_web[i].out[0] = 0;
            s_web[i].gone = false;
            s_web[i].state = W_ASKED;
            return i;
        }
    }
    return -1;
}
// what came so far (the first line: the status and the type); 1 = the answer is whole (the place is free then)
SIM_API int tfnsim_web_read(int i, char *out, int max)
{
    snprintf(out, (size_t)max, "%s", s_web[i].out);
    if (s_web[i].state != W_ENDED) {
        return 0;
    }
    s_web[i].state = W_FREE;
    return 1;
}
SIM_API void tfnsim_web_leave(int i)
{
    s_web[i].gone = true;
}

int watch_service_state(void)
{
    if (s_cur >= 0 && xTaskGetCurrentTaskHandle() == s_task) {
        return watch_svc_state(WATCHERS[s_cur].name, 1);
    }
    const app_t *a = app_current();
    return a && a->name ? watch_svc_state(a->name, 1) : WATCH_SVC_NONE;
}

bool watch_busy(void)
{
    return watch_service_active();
}

static void task(void *arg)
{
    (void)arg;
    for (int i = 0; WATCHERS[i].name; i++) {
        if (!WATCHERS[i].w->check) {
            // (the board refuses it too: main/tfn_watch.c)
            ESP_LOGE(TAG, "%s: watch.elf gave no watcher", WATCHERS[i].name);
            continue;
        }
        if (WATCHERS[i].w->init) {
            s_cur = i;
            WATCHERS[i].w->init();
            s_cur = -1;
        }
    }
    for (;;) {
        const int64_t w = app_web_wait(now_ms(), watch_svc_wait(now_ms(), 1000));
        if (w > 0) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(w < 10 ? 10 : w));
        }
        app_web_ev_t ev;
        while (app_web_next(now_ms(), &ev)) {
            s_cur = ev.slot;
            ev.fn(&ev.req);
            s_cur = -1;
            app_web_done(&ev);
        }
        int i;
        while ((i = watch_svc_due(now_ms())) >= 0) {
            watch_svc_t *S = &watch_svc_tab[i];
            const int64_t t0 = now_ms();
            s_cur = S->slot;
            S->tick();
            s_cur = -1;
            const int64_t t1 = now_ms();
            const char *why = NULL;
            if (!watch_svc_done(i, t1, (int)(t1 - t0), &why)) {
                ESP_LOGE(TAG, "the service of %s is off: %s", S->id, why);
            }
        }
    }
}

void watch_init(void)
{
    if (!WATCHERS[0].name || s_task) {
        return;
    }
    xTaskCreatePinnedToCore(task, "watch", 8192, NULL, 1, &s_task, 1);
}

// ---------------------------------------------------------------- the alerts (as main/notify.c)
static volatile uint32_t s_al_flags;
static char s_al_app[NT_NAME], s_al_link[NT_LINK];
static const tune_note_t AL_TUNE[] = {
        {0, 600, 76, 12, W_SQUARE | TUNE_HOLD, 70},
        {650, 600, 76, 12, W_SQUARE | TUNE_HOLD, 70},
};

uint32_t tfn_notify_alert(const char *title, const char *text, const char *link, uint32_t flags)
{
    const bool w = s_cur >= 0 && xTaskGetCurrentTaskHandle() == s_task;
    const app_t *a = app_current();
    const char *app = w ? WATCHERS[s_cur].name : a && a->name ? a->name : NULL;
    if (!app) {
        return 0;
    }
    ESP_LOGW(TAG, "alert of %s: %s / %s", app, title ? title : "", text ? text : "");
    flags &= TFN_NOTIFY_WAKE | TFN_NOTIFY_SOUND | TFN_NOTIFY_OPEN;  // (no DO NOT DISTURB here: CALM changes nothing)
    if (!w) {
        flags &= ~TFN_NOTIFY_OPEN;
    }
    snprintf(s_al_app, sizeof s_al_app, "%s", app);
    snprintf(s_al_link, sizeof s_al_link, "%s", link ? link : "");
    s_al_flags = flags;
    return 1;
}

void tfn_notify_end(uint32_t id, uint32_t after_ms)
{
    ESP_LOGW(TAG, "notice %u ends in %u ms", (unsigned)id, (unsigned)after_ms);
}

void notify_alert_tick(int64_t now)
{
    (void)now;
    const uint32_t f = s_al_flags;
    if (!f) {
        return;
    }
    s_al_flags = 0;
    if (f & TFN_NOTIFY_WAKE) {
        app_screen_wake();
    }
    if (f & TFN_NOTIFY_SOUND) {
        audio_alert(AL_TUNE, sizeof AL_TUNE / sizeof AL_TUNE[0], 80);
    }
    if (f & TFN_NOTIFY_OPEN) {
        const app_t *a = app_find(s_al_app);
        if (a && app_current() != a) {
            app_open_arg(a, s_al_link);
        }
    }
}
