// The web requests of the apps on the board web server (app_web.h, tfn/web.h):
//   ANY /x/<id>[/...]             a request for the watcher of the app: the key of the app, then the table of app_web.c.
//                                 The answer comes from the watch task, later: the web server goes on with the other
//                                 requests (httpd_req_async_handler_begin).
//   GET /api/apps/web?id=<id>     how to connect to it: {"ok":true,"id","name","kind","on","url"[,"key"]}. The key is in
//                                 it when the board has a web password (the caller gave it); else only after a tap on
//                                 the board: &ask=1 shows the question there, and the answer waits for it.
#include "app_web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "sysui.h"
#include "web_auth.h"
#include "wifi.h"

static const char *TAG = "app_web";
#define ASK_S 60  // the time for the tap on the board

// ---------------------------------------------------------------- the transport of a request (the watch task)
static const char *status_text(int st)
{
    static const struct {
        int st;
        const char *t;
    } T[] = {{200, "200 OK"},
             {202, "202 Accepted"},
             {204, "204 No Content"},
             {400, "400 Bad Request"},
             {401, "401 Unauthorized"},
             {403, "403 Forbidden"},
             {404, "404 Not Found"},
             {405, "405 Method Not Allowed"},
             {413, "413 Content Too Large"},
             {429, "429 Too Many Requests"},
             {503, "503 Service Unavailable"}};
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        if (T[i].st == st) {
            return T[i].t;
        }
    }
    return "500 Internal Server Error";
}
static bool io_answer(void *conn, int status, const char *type, const char *body)
{
    httpd_req_t *req = conn;
    httpd_resp_set_status(req, status_text(status));
    httpd_resp_set_type(req, type);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, body ? HTTPD_RESP_USE_STRLEN : 0) == ESP_OK;
}
static bool io_stream(void *conn)
{
    httpd_req_t *req = conn;
    httpd_resp_set_type(req, "text/event-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Accel-Buffering", "no");  // (a proxy must not collect the stream)
    return httpd_resp_sendstr_chunk(req, ":\n\n") == ESP_OK;
}
static bool io_send(void *conn, const char *text)
{
    return httpd_resp_sendstr_chunk(conn, text) == ESP_OK;
}
static void io_close(void *conn, bool ok, bool stream)
{
    httpd_req_t *req = conn;
    if (ok && stream) {
        ok = httpd_resp_sendstr_chunk(req, NULL) == ESP_OK;  // (the end of a chunked answer)
    }
    if (!ok) {
        httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
    }
    httpd_req_async_handler_complete(req);
}
static const app_web_io_t IO = {.answer = io_answer, .stream = io_stream, .send = io_send, .close = io_close};

// ---------------------------------------------------------------- /x/<id> (the web server task)
static esp_err_t refuse(httpd_req_t *req, int status, const char *why)
{
    char o[96];
    snprintf(o, sizeof o, "{\"error\":\"%s\"}", why);
    if (status == 503) {
        httpd_resp_set_hdr(req, "Retry-After", "5");
    }
    io_answer(req, status, "application/json", o);
    return ESP_OK;  // (the web server throws the rest of the body away)
}

// a web page of another site (a browser sends Origin with each such request): the host of Origin is not our Host
static bool foreign(httpd_req_t *req)
{
    char o[96] = "", h[80] = "";
    if (!httpd_req_get_hdr_value_len(req, "Origin")) {
        return false;
    }
    if (httpd_req_get_hdr_value_str(req, "Origin", o, sizeof o) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "Host", h, sizeof h) != ESP_OK) {
        return true;
    }
    const char *at = strstr(o, "://");
    return !at || strcasecmp(at + 3, h);
}

static esp_err_t x_any(httpd_req_t *req)
{
    const char *from = req->uri + 3;  // (after "/x/")
    const size_t n = strcspn(from, "/?");
    char id[24];
    snprintf(id, sizeof id, "%.*s", (int)(n < sizeof id ? n : 0), from);
    const int i = id[0] ? app_web_find(id) : -1;
    if (i < 0) {
        return refuse(req, 404, "no such app");
    }
    if (foreign(req)) {
        return refuse(req, 403, "a page of another site");
    }
    char auth[48] = "";
    httpd_req_get_hdr_value_str(req, "Authorization", auth, sizeof auth);
    if (!app_web_key_ok(id, auth)) {
        ESP_LOGW(TAG, "/x/%s: %s key", id, auth[0] ? "a wrong" : "no");
        return refuse(req, 401, "this address needs the key of the app");
    }
    const watch_svc_t *S = &watch_svc_tab[i];
    if (S->user_off) {
        return refuse(req, 503, "the service is stopped on the board");
    }
    if (req->content_len > TFN_WEB_BODY) {
        return refuse(req, 413, "the body is too long");
    }
    // (one task runs all handlers, and the table copies the texts)
    static char agent[64], ver[16], method[48], name[64];
    agent[0] = ver[0] = method[0] = name[0] = 0;
    httpd_req_get_hdr_value_str(req, "User-Agent", agent, sizeof agent);  // (a longer one: its start)
    httpd_req_get_hdr_value_str(req, "MCP-Protocol-Version", ver, sizeof ver);
    httpd_req_get_hdr_value_str(req, "Mcp-Method", method, sizeof method);
    httpd_req_get_hdr_value_str(req, "Mcp-Name", name, sizeof name);
    char *body = heap_caps_malloc(req->content_len + 1, MALLOC_CAP_SPIRAM);
    if (!body) {
        return refuse(req, 503, "no memory");
    }
    size_t len = 0;
    while (len < req->content_len) {
        const int r = httpd_req_recv(req, body + len, req->content_len - len);
        if (r <= 0) {
            free(body);
            return ESP_FAIL;  // (the client went: the connection closes)
        }
        len += (size_t)r;
    }
    body[len] = 0;
    httpd_req_t *own = NULL;
    const app_web_in_t in = {.verb = http_method_str(req->method),
                             .path = from + n,
                             .body = body,
                             .len = (int)len,
                             .agent = agent,
                             .version = ver,
                             .method = method,
                             .name = name};
    const int slot = S->slot;
    if (httpd_req_async_handler_begin(req, &own) != ESP_OK) {
        free(body);
        return refuse(req, 503, "no memory");
    }
    if (!app_web_add(slot, &in, &IO, own)) {
        refuse(own, 503, "too many requests at a time");
        httpd_req_async_handler_complete(own);
    }
    free(body);
    return ESP_OK;
}

// ---------------------------------------------------------------- /api/apps/web: how to connect
// The answer has no "Access-Control-Allow-Origin": a page of another site cannot read it.
static void info_send(httpd_req_t *req, const char *id, bool key)
{
    char o[320], k[24] = "";
    const int i = app_web_find(id);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (i < 0) {
        httpd_resp_sendstr(req, "{\"ok\":false,\"msg\":\"This app has no web address now.\"}");
        return;
    }
    const watch_svc_t *S = &watch_svc_tab[i];
    const char *ip = wifi_ip();
    int n = snprintf(o, sizeof o, "{\"ok\":true,\"id\":\"%s\",\"name\":\"%s\",\"kind\":\"%s\",\"on\":%s,\"url\":\"",
                     S->id, S->name, S->kind, S->user_off ? "false" : "true");
    n += ip[0] ? snprintf(o + n, sizeof o - n, "http://%s/x/%s\"", ip, S->id) : snprintf(o + n, sizeof o - n, "\"");
    if (key && app_web_key_of(S->id, k, sizeof k, false)) {
        n += snprintf(o + n, sizeof o - n, ",\"key\":\"%s\"", k);
    }
    snprintf(o + n, sizeof o - n, "}");
    httpd_resp_sendstr(req, o);
}
static void info_no(httpd_req_t *req, const char *msg)
{
    char o[128];
    snprintf(o, sizeof o, "{\"ok\":false,\"msg\":\"%s\"}", msg);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, o);
}

// the question on the board: one request waits for it. The web server task sets s_ask (only when it is NULL), the main
// task shows the question, answers and sets it to NULL.
static httpd_req_t *volatile s_ask;
static char s_ask_id[24];
static bool s_ask_on;  // (the main task) the question shows

static void ask_done(int a)
{
    httpd_req_t *req = s_ask;
    s_ask_on = false;
    if (!req) {
        return;
    }
    if (a == 1) {
        info_send(req, s_ask_id, true);
    } else {
        info_no(req, a == 0 ? "You said no on the board." : "No answer on the board.");
    }
    httpd_req_async_handler_complete(req);
    __atomic_store_n(&s_ask, NULL, __ATOMIC_RELEASE);
}

void app_web_tick(void)
{
    if (!__atomic_load_n(&s_ask, __ATOMIC_ACQUIRE)) {
        return;
    }
    if (s_ask_on) {
        if (!sysui_ask_is(ask_done)) {
            ask_done(-1);  // (another question, a call, took its place)
        }
        return;
    }
    const int i = app_web_find(s_ask_id);
    if (i < 0 || sysui_active()) {
        ask_done(-1);
        return;
    }
    char t[48];
    snprintf(t, sizeof t, "GIVE THE KEY OF %.20s?", watch_svc_tab[i].name);
    app_screen_wake();
    s_ask_on = true;
    sysui_ask(t, "A PAGE OR A PHONE ASKS FOR IT", "GIVE", "NO", ASK_S, ask_done);
    sysui_ask_closable();
    sysui_ask_finger();
}

static esp_err_t info_get(httpd_req_t *req)
{
    char q[64] = "", id[24] = "", ask[4] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof q) == ESP_OK) {
        httpd_query_key_value(q, "id", id, sizeof id);
        httpd_query_key_value(q, "ask", ask, sizeof ask);
    }
    if (ask[0] != '1' || web_auth_on() || app_web_find(id) < 0) {
        info_send(req, id, web_auth_on());
        return ESP_OK;
    }
    if (foreign(req)) {
        return refuse(req, 403, "a page of another site");
    }
    if (s_ask) {
        info_no(req, "The board asks already.");
        return ESP_OK;
    }
    httpd_req_t *own = NULL;
    if (httpd_req_async_handler_begin(req, &own) != ESP_OK) {
        info_no(req, "The board has no memory for it now.");
        return ESP_OK;
    }
    snprintf(s_ask_id, sizeof s_ask_id, "%s", id);
    __atomic_store_n(&s_ask, own, __ATOMIC_RELEASE);
    return ESP_OK;
}

esp_err_t __real_httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler);

void app_web_register(void *server)
{
    // (/x/*: the real registration, with no gate of the web password. A request has only one header Authorization: here
    // it is the key of the app, that x_any checks)
    httpd_uri_t x = {.uri = "/x/*", .method = HTTP_ANY, .handler = x_any};
    __real_httpd_register_uri_handler(server, &x);
    httpd_uri_t g = {.uri = "/api/apps/web", .method = HTTP_GET, .handler = info_get};
    httpd_register_uri_handler(server, &g);
}
