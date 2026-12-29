// THE UPDATER (updater.h).
// The tasks: the app task has the state (the timers and the WiFi event post their work there with app_task_call). A
// short task with its stack in PSRAM talks to the server. An install has two sides: that task brings the bytes into a
// stream buffer, and the web task runs the update of ota.c, which takes them (a write of the flash needs a stack in the
// internal RAM: the web task has one, and a second one does not fit). A broken connection goes on where it stopped (a
// Range request) until the update gets no byte for 60 s.
// The memory: the settings and the list file are statics (PSRAM); the stream buffer (PSRAM) lives during an install.
#include "tfn/os_name.h"
#include "sdkconfig.h"
#if CONFIG_TFN_UPDATER
#include "updater.h"
#include <time.h>
#include "alarm.h"
#include "app.h"
#include "board.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "notify.h"
#include "net.h"
#include "nvs.h"
#include "ota.h"
#include "settings.h"
#include "tfn_defaults.h"
#include "tz.h"
#include "web_ws.h"

static const char *TAG = "updater";

#define DAY_S       86400
#define UPDATED_MS  (10 * 60 * 1000)  // the notice UPDATED goes by itself after this time
#define AFTER_IP_S  30      // a check waits this long after the network came up (the clock, the other services first)
#define RETRY_S     3600    // the automatic check again after a fault
#define NET_MS      12000   // the timeout of the server
#define RETRY_MS    2000    // the pause before a broken download goes on
#define LOAD_STACK  12288   // (PSRAM; a TLS connection)
#define GIVE_UP_MS  180000  // no byte for this long: the install ends (a phone that comes back into range goes on)
#define PIPE_BYTES  32768
#define BATTERY_MIN 30  // %: no install under it on the battery

static struct {
    upd_status_t st;
    int host;  // the address that gave the list file (0, 1)
    esp_timer_handle_t check_t, night_t;
    // the answer of the check task, until check_done() takes it
    char *text;
    int text_host;
    char urls[UPD_URL];
} s;

// one install: the two sides share it, the last one frees it
typedef struct {
    char urls[UPD_URL];  // the addresses of the server, and the one in use: an address that gives no byte gives way to
    int host;            // the other one (the check was at home, the install is on the road)
    char file[UPD_FILE];
    int size;
    // The pipe in this block, not xStreamBufferCreateWithCaps: vStreamBufferDeleteWithCaps of ESP-IDF 6.1 deletes the
    // stream buffer as a semaphore. That reads a flag behind the buffer and, with a 0 there, frees the block two times
    // (an abort in 1 of 3 updates).
    StreamBufferHandle_t pipe;
    StaticStreamBuffer_t pipe_ctl;
    uint8_t pipe_mem[PIPE_BYTES];
    volatile bool ended;  // the update of ota.c is over
    int refs;
} load_t;

static void tell(void);  // the state changed: the web sockets get it

// ---------------------------------------------------------------- the settings (the NVS namespace "tfnupd": texts)
static void text_get(const char *key, char *out, size_t n)
{
    nvs_handle_t h;
    size_t len = n;
    out[0] = 0;
    if (nvs_open("tfnupd", NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_str(h, key, out, &len) != ESP_OK) {
            out[0] = 0;
        }
        nvs_close(h);
    }
}
static void text_set(const char *key, const char *v)
{
    nvs_handle_t h;
    if (nvs_open("tfnupd", NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (v[0]) {
        nvs_set_str(h, key, v);
    } else {
        nvs_erase_key(h, key);
    }
    nvs_commit(h);
    nvs_close(h);
}
void updater_url(char out[UPD_URL])
{
    text_get("url", out, UPD_URL);
    if (!out[0]) {
        snprintf(out, UPD_URL, "%s", TFN_UPDATE_URL);
    }
}
bool updater_set_url(const char *urls)
{
    if (urls[0] && !upd_urls_ok(urls)) {
        return false;
    }
    text_set("url", urls);
    s.st.state = UPD_IDLE;
    tell();
    return true;
}
bool updater_auto(void)
{
    return store_get("upd_auto", 1) != 0;
}
bool updater_night(void)
{
    return store_get("upd_night", 0) != 0;
}

static void fail(const char *why)
{
    s.st.state = UPD_FAILED;
    snprintf(s.st.msg, sizeof s.st.msg, "%s", why);
    ESP_LOGW(TAG, "%s", why);
    tell();
}

// ---------------------------------------------------------------- the timers (one-shot)
static void night_arm(void);
static void check_arm(int after_s)
{
    esp_timer_stop(s.check_t);
    if (updater_auto()) {
        esp_timer_start_once(s.check_t, (uint64_t)after_s * 1000000);
    }
}
static void check_auto(void)  // (the app task: the timer of the daily check)
{
    if (updater_auto() && net_online() && !ota_busy()) {
        updater_check();
    }  // (no network: the event of the next connection arms it again)
}
static void on_check_timer(void *arg)
{
    (void)arg;
    app_task_call(check_auto);
}
static void ip_up(void)
{
    const int64_t age = time(NULL) - s.st.checked_at;
    if (!s.st.checked_at || age < 0 || age >= DAY_S) {
        check_arm(AFTER_IP_S);
    }
}
static void on_net(bool online)
{
    if (online) {
        ip_up();
    }
}
static int64_t to_local(int64_t u)
{
    char z[64];
    tz_rule_t r;
    alarm_tz_get(z, sizeof z);
    return u + (tz_parse(z, &r) ? tz_offset(&r, u, NULL) : 0);
}
void updater_ver_text(const char *ver, char *out, size_t n)
{
    const int64_t t = upd_dev_epoch(ver);
    upd_ver_text(ver, t ? to_local(t) - t : 0, out, n);
}
// the firmware on the server is one that the user went back from, or that did not start: it waits for the user
static bool skipped(void)
{
    char v[UPD_VER];
    text_get("skip", v, sizeof v);
    return !strcmp(v, s.st.info.ver);
}
static void night_now(void)  // (the app task: 03:10)
{
    bool chg = false;
    const int pct = board_battery(&chg, NULL);
    const char *why = "";
    if (s.st.state != UPD_READY || !updater_night() || skipped()) {
        return;
    }
    // (a charger that stopped at the CHARGE LIMIT gives no chg)
    if ((chg || board_ext_power() == 1 || pct < 0 || pct >= 95) && !strcmp(app_screen_state(), "off") &&
        app_current() == &app_menu && updater_install(&why)) {
        return;
    }
    ESP_LOGI(TAG, "no install this night (battery %d %%%s, screen %s) %s", pct, chg ? ", charging" : "",
             app_screen_state(), why);
    night_arm();
}
static void on_night_timer(void *arg)
{
    (void)arg;
    app_task_call(night_now);
}
static void night_arm(void)
{
    esp_timer_stop(s.night_t);
    if (updater_night() && s.st.state == UPD_READY && !skipped() && clock_time_ok()) {
        esp_timer_start_once(s.night_t, (uint64_t)upd_night_wait(to_local(time(NULL))) * 1000000);
    }
}
void updater_set_auto(bool on)
{
    store_set("upd_auto", on);
    tell();
    check_arm(AFTER_IP_S);
}
void updater_set_night(bool on)
{
    store_set("upd_night", on);
    tell();
    night_arm();
}

// ---------------------------------------------------------------- the check
static esp_http_client_handle_t client(const char *url)
{
    const esp_http_client_config_t c = {
            .url = url,
            .timeout_ms = NET_MS,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .buffer_size = 4096,  // (2 KB or more: malloc puts them in the PSRAM)
            .buffer_size_tx = 2048,
            .user_agent = OS_NAME,
    };
    return esp_http_client_init(&c);
}
// the answer of the server: the status, with the redirects of a web host followed
static int open_url(esp_http_client_handle_t h)
{
    for (int hop = 0; hop < 5; hop++) {
        if (esp_http_client_open(h, 0) != ESP_OK || esp_http_client_fetch_headers(h) < 0) {
            return -1;
        }
        const int st = esp_http_client_get_status_code(h);
        if (st != 301 && st != 302 && st != 303 && st != 307 && st != 308) {
            return st;
        }
        esp_http_client_set_redirection(h);
        esp_http_client_close(h);
    }
    return -1;
}
static void check_done(void);
static void check_task(void *arg)
{
    (void)arg;
    char *text = heap_caps_calloc(1, 1024, MALLOC_CAP_SPIRAM);
    char base[UPD_URL], url[UPD_URL + 32];
    upd_info_t in;
    bool any = false;
    // (an answer that is no list file is the page of another network with this address: the next address)
    for (int i = 0; text && !(any && upd_parse(text, &in)) && upd_url(s.urls, i, base, sizeof base); i++) {
        snprintf(url, sizeof url, "%s/%s.txt", base, BOARD_KIND_NAME);
        esp_http_client_handle_t h = client(url);
        if (!h) {
            break;
        }
        const int st = open_url(h);
        int got = 0;
        if (st == 200) {
            memset(text, 0, 1024);
            got = esp_http_client_read_response(h, text, 1023);
            any = any || got > 0;
        }
        ESP_LOGI(TAG, "%s: %d, %d bytes", url, st, got);
        esp_http_client_cleanup(h);
        s.text_host = i;
    }
    if (!any) {
        heap_caps_free(text);
        text = NULL;
    }
    s.text = text;
    app_task_call(check_done);
    vTaskDeleteWithCaps(NULL);
}
static void check_done(void)
{
    char told[UPD_VER], v[24];
    char *text = s.text;
    s.text = NULL;
    if (!text) {
        fail("THE UPDATE SERVER DOES NOT ANSWER");
        check_arm(RETRY_S);
        return;
    }
    upd_info_t in;
    const bool ok = upd_parse(text, &in);
    heap_caps_free(text);
    check_arm(DAY_S);
    if (!ok) {
        fail("THE SERVER HAS NO LIST FOR THIS BOARD");
        return;
    }
    s.st.checked_at = time(NULL);
    s.host = s.text_host;
    s.st.info = in;
    s.st.state = upd_newer(ota_version(), in.ver) ? UPD_READY : UPD_LATEST;
    ESP_LOGI(TAG, "this firmware %s, on the server %s: %s", ota_version(), in.ver,
             s.st.state == UPD_READY ? "an update" : "up to date");
    tell();
    night_arm();
    text_get("told", told, sizeof told);
    if (s.st.state != UPD_READY || !strcmp(told, in.ver) || skipped()) {
        return;  // (one notice for each version; a skipped one waits in SETUP)
    }
    text_set("told", in.ver);
    updater_ver_text(in.ver, v, sizeof v);
    char title[48];
    snprintf(title, sizeof title, "UPDATE READY: %s", v);
    notify_end_link("SETUP", "updates", 0);  // (only the newest one counts)
    notify_post("SETUP", title, in.notes[0] ? in.notes : "SETUP > UPDATES installs it", "updates");
}
void updater_check(void)
{
    if (s.st.state == UPD_CHECKING || s.st.state == UPD_LOADING) {
        return;
    }
    if (!net_online()) {
        fail("NO NETWORK");
        return;
    }
    updater_url(s.urls);
    s.st.state = UPD_CHECKING;
    tell();
    if (xTaskCreatePinnedToCoreWithCaps(check_task, "upd", LOAD_STACK, NULL, 1, NULL, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        fail("NO MEMORY FOR THE CHECK");
    }
}

// ---------------------------------------------------------------- the install
static void load_drop(load_t *l)
{
    if (__atomic_sub_fetch(&l->refs, 1, __ATOMIC_ACQ_REL) == 0) {
        vStreamBufferDelete(l->pipe);
        heap_caps_free(l);
    }
}
// the download from byte "at" on into the pipe; returns the new place
static int load_part(load_t *l, int at, char *buf, int n)
{
    char base[UPD_URL], url[UPD_URL + UPD_FILE];
    if (!upd_url(l->urls, l->host, base, sizeof base)) {
        return at;
    }
    snprintf(url, sizeof url, "%s/%s", base, l->file);
    esp_http_client_handle_t h = client(url);
    if (!h) {
        return at;
    }
    char range[32];
    snprintf(range, sizeof range, "bytes=%d-", at);
    esp_http_client_set_header(h, "Range", range);
    const int st = open_url(h);
    if (st == 206 || (st == 200 && at == 0)) {
        int r;
        while (at < l->size && !l->ended && (r = esp_http_client_read(h, buf, n)) > 0) {
            r = r > l->size - at ? l->size - at : r;
            // (the erase of the slot takes some seconds: the pipe is full then)
            if ((int)xStreamBufferSend(l->pipe, buf, (size_t)r, pdMS_TO_TICKS(30000)) != r) {
                l->ended = true;
                break;
            }
            at += r;
        }
    }
    ESP_LOGI(TAG, "%s: %d, now at %d of %d KB", base, st, at / 1024, l->size / 1024);
    esp_http_client_cleanup(h);
    return at;
}
static void load_task(void *arg)
{
    load_t *l = arg;
    char *buf = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM);
    int at = 0;
    while (buf && at < l->size && !l->ended) {
        const int was = at;
        at = load_part(l, at, buf, 4096);
        if (at == was) {
            l->host = upd_url_next(l->urls, l->host);
        }
        if (at < l->size && !l->ended) {
            // A broken link, then on from the same byte. The pause is a time, not an event: a server that stopped tells
            // nobody when it is back. pipe_recv ends the install after GIVE_UP_MS with no byte.
            vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
        }
    }
    heap_caps_free(buf);
    load_drop(l);
    vTaskDeleteWithCaps(NULL);
}
static void ws_send_all(void *arg);
static int pipe_recv(void *ctx, char *dst, int want)  // (the web task)
{
    load_t *l = ctx;
    const int r = (int)xStreamBufferReceive(l->pipe, dst, (size_t)want, pdMS_TO_TICKS(GIVE_UP_MS));
    if (r <= 0) {
        return OTA_PULL_NONE;
    }
    const int was = upd_percent(s.st.done, l->size);
    s.st.done += r;
    if (upd_percent(s.st.done, l->size) != was) {
        ws_send_all(NULL);  // (direct: the install holds the web task, its work queue waits)
    }
    return r;
}
static void install_failed(void)  // (the app task; a good install ends with the restart)
{
    text_set("want", "");
    fail("THE INSTALL FAILED: THE OLD FIRMWARE STAYS");
}
static void pull_end(void *ctx, bool ok)  // (the web task)
{
    load_t *l = ctx;
    l->ended = true;
    load_drop(l);
    if (!ok) {
        app_task_call(install_failed);
    }
}
bool updater_install(const char **why)
{
    bool chg = false;
    const int pct = board_battery(&chg, NULL);
    char base[UPD_URL], urls[UPD_URL];
    updater_url(urls);
    if (s.st.state != UPD_READY || !upd_url(urls, s.host, base, sizeof base)) {
        *why = "NO NEW FIRMWARE";
        return false;
    }
    if (!chg && pct >= 0 && pct < BATTERY_MIN) {
        *why = "CHARGE THE BATTERY FIRST";
        return false;
    }
    if (!net_online() || ota_busy()) {
        *why = "NOT NOW: NO NETWORK";
        return false;
    }
    *why = "NO MEMORY: CLOSE THE APPS";
    load_t *l = heap_caps_calloc(1, sizeof *l, MALLOC_CAP_SPIRAM);
    if (!l) {
        return false;
    }
    l->refs = 2;
    l->size = s.st.info.size;
    l->host = s.host;
    snprintf(l->urls, sizeof l->urls, "%s", urls);
    snprintf(l->file, sizeof l->file, "%s", s.st.info.file);
    l->pipe = xStreamBufferCreateStatic(sizeof l->pipe_mem, 1, l->pipe_mem, &l->pipe_ctl);
    if (xTaskCreatePinnedToCoreWithCaps(load_task, "updload", LOAD_STACK, l, 2, NULL, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        l->refs = 1;
        load_drop(l);
        return false;
    }
    s.st.done = 0;
    s.st.state = UPD_LOADING;
    text_set("want", s.st.info.ver);
    tell();  // (before ota_pull: the web task sends it, then the install takes that task)
    if (!ota_pull(l->size, pipe_recv, pull_end, l)) {
        pull_end(l, false);
        *why = "NOT NOW: THE WEB SERVER IS OFF";
        return false;
    }
    ESP_LOGI(TAG, "install %s from %s", s.st.info.ver, base);
    return true;
}

// ---------------------------------------------------------------- the firmware before
bool updater_back_ver(char ver[UPD_VER])
{
    return ota_other(ver, UPD_VER) && strcmp(ver, ota_version());
}
bool updater_go_back(void)
{
    text_set("skip", ota_version());
    return ota_go_other();
}

void updater_status(upd_status_t *out)
{
    char u[UPD_URL];
    updater_url(u);
    *out = s.st;
    out->can = ota_enforced() && u[0];
}

// a restart after an install: did the new firmware stay?
static void tell_result(void)
{
    char want[UPD_VER], v[24], t[64];
    // (the version of the last UPDATE READY runs now, also when it came another way: that notice is done)
    text_get("told", want, sizeof want);
    if (want[0] && !upd_newer(ota_version(), want)) {
        notify_end_link("SETUP", "updates", 0);
    }
    text_get("want", want, sizeof want);
    if (!want[0]) {
        return;
    }
    text_set("want", "");
    updater_ver_text(want, v, sizeof v);
    const bool ok = !strcmp(want, ota_version());
    snprintf(t, sizeof t, ok ? "UPDATED: %s" : "UPDATE %s DID NOT START", v);
    const uint32_t id = notify_post(
            "SETUP", t, ok ? "The new firmware runs" : "The board went back to the firmware before", "updates");
    if (ok) {
        notify_end(id, UPDATED_MS);
    } else {
        text_set("skip", want);
    }
}

void updater_init(void)
{
    const esp_timer_create_args_t a = {.callback = on_check_timer, .name = "upd_check"};
    const esp_timer_create_args_t b = {.callback = on_night_timer, .name = "upd_night"};
    tell_result();
    if (!ota_enforced() || esp_timer_create(&a, &s.check_t) != ESP_OK || esp_timer_create(&b, &s.night_t) != ESP_OK) {
        ESP_LOGI(TAG, "off: this build does not check the signature of an update");
        return;
    }
    net_on_change(on_net);
    ip_up();
}

// ---------------------------------------------------------------- /api/update
// GET: the state and the settings. POST with a query: check=1, install=1, auto=0|1, night=0|1, url=<address> ("-" = the
// address of the build).
// GET /api/update/ws: a web socket that sends the JSON of GET at its start, at each change of the state and at each per
// cent of an install; it takes no messages. An install runs in the web task: a socket that is open before it gets the
// progress, a new connection waits for its end.
#define JSON_MAX 1536
static size_t state_json(char *b, size_t n)
{
    static const char *const ST[] = {"idle", "checking", "latest", "ready", "loading", "failed"};
    upd_status_t st;
    char url[UPD_URL], back[UPD_VER] = "";
    updater_status(&st);
    updater_url(url);
    updater_back_ver(back);
    const bool fresh = st.state == UPD_READY || st.state == UPD_LOADING;
    size_t k = (size_t)snprintf(
            b, n, "{\"can\":%s,\"state\":\"%s\",\"auto\":%s,\"night\":%s,\"checked\":%lld,\"done\":%d,\"size\":%d",
            st.can ? "true" : "false", ST[st.state], updater_auto() ? "true" : "false",
            updater_night() ? "true" : "false", (long long)st.checked_at, st.state == UPD_LOADING ? st.done : 0,
            fresh ? st.info.size : 0);
    k = upd_json_str(b, n, k, "ver", ota_version());
    k = upd_json_str(b, n, k, "new", st.info.ver);
    k = upd_json_str(b, n, k, "notes", st.info.notes);
    k = upd_json_str(b, n, k, "back", back);
    k = upd_json_str(b, n, k, "msg", st.state == UPD_FAILED ? st.msg : "");
    k = upd_json_str(b, n, k, "url", url);
    return k + (size_t)snprintf(b + k, n - k, "}");
}

#define WS_MAX 3
static httpd_handle_t s_hd;
static int s_ws[WS_MAX] = {-1, -1, -1};  // the sockets (only the web task)
static void ws_gone(void *ctx)           // (the web server closed the session)
{
    for (int i = 0; i < WS_MAX; i++) {
        if (s_ws[i] == (int)(intptr_t)ctx) {
            s_ws[i] = -1;
        }
    }
}
static void ws_send_all(void *arg)  // (the web task)
{
    (void)arg;
    char *b = NULL;
    for (int i = 0; i < WS_MAX; i++) {
        if (s_ws[i] < 0) {
            continue;
        }
        if (!b && !(b = heap_caps_malloc(JSON_MAX, MALLOC_CAP_SPIRAM))) {
            return;
        }
        httpd_ws_frame_t f = {.type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)b, .len = state_json(b, JSON_MAX)};
        if (httpd_ws_send_frame_async(s_hd, s_ws[i], &f) != ESP_OK) {
            httpd_sess_trigger_close(s_hd, s_ws[i]);
            s_ws[i] = -1;  // (a client that does not read must not hold up an install a second time)
        }
    }
    heap_caps_free(b);
}
static void tell(void)
{
    if (s_hd) {
        httpd_queue_work(s_hd, ws_send_all, NULL);
    }
}
static esp_err_t ws_update(httpd_req_t *req)
{
    if (req->method != HTTP_GET) {
        httpd_ws_frame_t f;  // (nothing to read here but the end of the socket)
        const esp_err_t e = web_ws_recv(req, &f, 128);
        if (e == ESP_OK) {
            free(f.payload);
        }
        return e;
    }
    const int fd = httpd_req_to_sockfd(req);
    for (int i = 0; i < WS_MAX; i++) {
        if (s_ws[i] < 0) {
            s_ws[i] = fd;
            req->sess_ctx = (void *)(intptr_t)fd;
            req->free_ctx = ws_gone;
            tell();
            return ESP_OK;
        }
    }
    return ESP_FAIL;  // (no place: the socket closes)
}

static char s_web_do;  // what the web task asks the app task to do: 'c' check, 'i' install
static void web_do(void)
{
    const char *why = "";
    if (s_web_do == 'c') {
        updater_check();
    } else if (!updater_install(&why)) {
        ESP_LOGW(TAG, "the web asked for an install: %s", why);
    }
}
static void web_timers(void)  // (the web changed DAILY CHECK or AUTO INSTALL)
{
    check_arm(AFTER_IP_S);
    night_arm();
}
static esp_err_t api_update(httpd_req_t *req)
{
    char q[UPD_URL + 64], v[UPD_URL];
    if (req->method == HTTP_POST && httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK) {
        if (httpd_query_key_value(q, "url", v, sizeof v) == ESP_OK && !updater_set_url(strcmp(v, "-") ? v : "")) {
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                       "url: http://... or https://..., one or two with a ,");
        }
        if (httpd_query_key_value(q, "auto", v, sizeof v) == ESP_OK) {
            store_set("upd_auto", v[0] == '1');
            app_task_call(web_timers);
        }
        if (httpd_query_key_value(q, "night", v, sizeof v) == ESP_OK) {
            store_set("upd_night", v[0] == '1');
            app_task_call(web_timers);
        }
        tell();
        const bool inst = httpd_query_key_value(q, "install", v, sizeof v) == ESP_OK && v[0] == '1';
        if (inst || (httpd_query_key_value(q, "check", v, sizeof v) == ESP_OK && v[0] == '1')) {
            s_web_do = inst ? 'i' : 'c';
            app_task_call(web_do);
        }
    }
    char *b = heap_caps_malloc(JSON_MAX, MALLOC_CAP_SPIRAM);
    if (!b) {
        return httpd_resp_send_500(req);
    }
    const size_t n = state_json(b, JSON_MAX);
    httpd_resp_set_type(req, "application/json");
    const esp_err_t e = httpd_resp_send(req, b, (ssize_t)n);
    heap_caps_free(b);
    return e;
}
void updater_web(void *h)
{
    const httpd_uri_t g = {.uri = "/api/update", .method = HTTP_GET, .handler = api_update};
    const httpd_uri_t p = {.uri = "/api/update", .method = HTTP_POST, .handler = api_update};
    httpd_register_uri_handler((httpd_handle_t)h, &g);
    httpd_register_uri_handler((httpd_handle_t)h, &p);
    const httpd_uri_t w = {.uri = "/api/update/ws", .method = HTTP_GET, .handler = ws_update, .is_websocket = true};
    httpd_register_uri_handler((httpd_handle_t)h, &w);
    s_hd = h;
}
#endif
