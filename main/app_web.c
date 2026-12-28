// The web requests of the apps (tfn/web.h, app_web.h): the table of the requests, the keys, the shared memory. The
// watch task is the only one that takes an event out and that sends; another task only adds a request or sets a flag, and
// wakes the watch task (nothing here looks again and again: the watch task sleeps until the next time of the table).
#include "app_web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "tfn_app.h"
#include "tfn/wifi.h"

// A held request: a comment line each PING_MS. Only a send tells that the client is gone (its socket is not in the list
// of the server while the board holds it), and some proxies close a stream that is silent for 30 s.
#define PING_MS    10000
#define HOLD_MAX   (60 * 60 * 1000)
#define SHARED_MAX 32768
#define SECRET     "web_key"
#define KEY_CHARS  16

enum {
    R_FREE,
    R_NEW,   // it waits for the watch task
    R_CALL,  // its event is in the watcher now
    R_HELD
};
typedef struct {
    uint32_t id;
    uint8_t state, event;
    bool held, stream, answered;
    volatile bool wake;
    int slot;
    int64_t until, ping;
    const app_web_io_t *io;
    void *conn;
    char *text;  // the texts of in, one after the other
    app_web_in_t in;
    int status;
    char type[40];
    char *answer;
} req_t;

static req_t s_r[TFN_WEB_MAX];
static uint32_t s_id;

static SemaphoreHandle_t lock(void)
{
    static StaticSemaphore_t mem;
    static SemaphoreHandle_t m;
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    taskENTER_CRITICAL(&mux);
    if (!m) {
        m = xSemaphoreCreateMutexStatic(&mem);
    }
    taskEXIT_CRITICAL(&mux);
    xSemaphoreTake(m, portMAX_DELAY);
    return m;
}
#define UNLOCK(m) xSemaphoreGive(m)

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void *big(size_t n)
{
    void *p = heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM);
    return p ? p : calloc(1, n);
}

// ---------------------------------------------------------------- the table

bool app_web_add(int slot, const app_web_in_t *in, const app_web_io_t *io, void *conn)
{
    const char *const from[] = {in->verb, in->path, in->agent, in->version, in->method, in->name};
    size_t n = (size_t)in->len + 1;
    for (size_t i = 0; i < sizeof from / sizeof from[0]; i++) {
        n += strlen(from[i]) + 1;
    }
    char *text = big(n);
    if (!text) {
        return false;
    }
    app_web_in_t own = {.len = in->len};
    const char **const to[] = {&own.verb, &own.path, &own.agent, &own.version, &own.method, &own.name};
    char *p = text;
    for (size_t i = 0; i < sizeof from / sizeof from[0]; i++) {
        const size_t l = strlen(from[i]) + 1;
        memcpy(p, from[i], l);
        *to[i] = p;
        p += l;
    }
    memcpy(p, in->body, (size_t)in->len);  // (the 0 after it: calloc)
    own.body = p;
    bool ok = false;
    SemaphoreHandle_t m = lock();
    for (int i = 0; i < TFN_WEB_MAX && !ok; i++) {
        req_t *r = &s_r[i];
        if (r->state != R_FREE) {
            continue;
        }
        if (!++s_id) {
            s_id = 1;
        }
        *r = (req_t){.id = s_id, .slot = slot, .io = io, .conn = conn, .text = text, .in = own};
        __atomic_store_n(&r->state, R_NEW, __ATOMIC_RELEASE);  // (last: the watch task reads it with no lock)
        ok = true;
    }
    UNLOCK(m);
    if (!ok) {
        free(text);
        return false;
    }
    app_web_kick();
    return true;
}

// the end of a request (the watch task): the client gets the end of the answer, the place is free
static void finish(req_t *r, bool ok)
{
    r->io->close(r->conn, ok, r->stream);
    free(r->text);
    free(r->answer);
    SemaphoreHandle_t m = lock();
    memset(r, 0, sizeof *r);
    UNLOCK(m);
}

// the answer of a held request: one message of the stream (each line of the text is a data line)
static bool send_message(req_t *r)
{
    const char *s = r->answer ? r->answer : "";
    size_t lines = 1;
    for (const char *p = s; *p; p++) {
        lines += *p == '\n';
    }
    char *o = big(strlen(s) + lines * 6 + 4);
    if (!o) {
        return false;
    }
    char *w = o + sprintf(o, "data: ");
    for (; *s; s++) {
        *w++ = *s;
        if (*s == '\n') {
            w += sprintf(w, "data: ");
        }
    }
    strcpy(w, "\n\n");
    const bool ok = r->io->send(r->conn, o);
    free(o);
    return ok;
}

static int svc_of(int slot)
{
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        const watch_svc_t *S = &watch_svc_tab[i];
        if (S->on && S->slot == slot && S->web && !S->user_off) {
            return i;
        }
    }
    return -1;
}

bool app_web_next(int64_t now, app_web_ev_t *ev)
{
    for (int i = 0; i < TFN_WEB_MAX; i++) {
        req_t *r = &s_r[i];
        const uint8_t st = __atomic_load_n(&r->state, __ATOMIC_ACQUIRE);
        if (st != R_NEW && st != R_HELD) {
            continue;
        }
        const int svc = svc_of(r->slot);
        if (st == R_NEW) {
            if (svc < 0) {  // (a stop in SETUP after the check of the web server)
                finish(r, r->io->answer(r->conn, 503, "text/plain", "the service is stopped"));
                continue;
            }
            r->event = TFN_WEB_REQUEST;
        } else if (svc < 0) {
            r->event = TFN_WEB_GONE;
        } else if (r->wake) {
            r->wake = false;
            r->event = TFN_WEB_WAKE;
        } else if (now >= r->until) {
            r->event = TFN_WEB_TIME;
        } else if (now >= r->ping) {
            r->ping = now + PING_MS;
            if (r->io->send(r->conn, ":\n\n")) {
                continue;
            }
            r->event = TFN_WEB_GONE;
        } else {
            continue;
        }
        // (a service that the user stopped still gets GONE: its app takes the question away)
        void (*fn)(const tfn_web_req_t *) = NULL;
        int at = svc;
        for (int k = 0; k < WATCH_SVC_MAX && !fn; k++) {
            if (watch_svc_tab[k].on && watch_svc_tab[k].slot == r->slot) {
                fn = watch_svc_tab[k].web;
                at = k;
            }
        }
        if (!fn) {
            finish(r, false);
            continue;
        }
        r->state = R_CALL;
        *ev = (app_web_ev_t){.slot = r->slot, .svc = at, .fn = fn};
        ev->req = (tfn_web_req_t){.id = r->id,
                                  .event = r->event,
                                  .verb = r->in.verb,
                                  .path = r->in.path,
                                  .body = r->in.body,
                                  .len = r->in.len,
                                  .agent = r->in.agent,
                                  .version = r->in.version,
                                  .method = r->in.method,
                                  .name = r->in.name};
        return true;
    }
    return false;
}

static req_t *of_id(uint32_t id)
{
    for (int i = 0; id && i < TFN_WEB_MAX; i++) {
        if (s_r[i].id == id && s_r[i].state != R_FREE) {
            return &s_r[i];
        }
    }
    return NULL;
}

void app_web_done(const app_web_ev_t *ev)
{
    req_t *r = of_id(ev->req.id);
    if (!r) {
        return;  // (its watcher went in the call)
    }
    if (r->event == TFN_WEB_GONE) {
        finish(r, false);
    } else if (r->answered) {
        finish(r, r->stream ? send_message(r) : r->io->answer(r->conn, r->status, r->type, r->answer));
    } else if (r->event == TFN_WEB_TIME) {
        finish(r, true);  // (the stream ends with no message)
    } else if (!r->held) {
        finish(r, r->io->answer(r->conn, 500, "text/plain", "the app gave no answer"));
    } else {
        if (!r->stream) {
            r->stream = true;
            r->ping = now_ms() + PING_MS;
            if (!r->io->stream(r->conn)) {
                r->ping = 0;  // (the next event: the client is gone)
            }
        }
        r->state = R_HELD;
    }
}

int64_t app_web_wait(int64_t now, int64_t max)
{
    int64_t w = max;
    for (int i = 0; i < TFN_WEB_MAX; i++) {
        const req_t *r = &s_r[i];
        if (r->state == R_NEW || (r->state == R_HELD && (r->wake || svc_of(r->slot) < 0))) {
            return 0;
        }
        if (r->state == R_HELD) {
            const int64_t at = r->until < r->ping ? r->until : r->ping;
            w = at - now < w ? at - now : w;
        }
    }
    return w < 0 ? 0 : w;
}

void app_web_drop(int slot)
{
    for (int i = 0; i < TFN_WEB_MAX; i++) {
        if (s_r[i].state != R_FREE && s_r[i].slot == slot) {
            finish(&s_r[i], false);
        }
    }
}

// ---------------------------------------------------------------- the calls of the watcher and of the app

bool tfn_web_answer(uint32_t id, int status, const char *type, const char *body)
{
    req_t *r = of_id(id);
    if (!r || r->state != R_CALL || r->answered || r->event == TFN_WEB_GONE) {
        return false;
    }
    char *a = NULL;
    if (body) {
        a = big(strlen(body) + 1);
        if (!a) {
            return false;
        }
        strcpy(a, body);
    }
    r->answer = a;
    r->status = status;
    snprintf(r->type, sizeof r->type, "%s", type ? type : "text/plain");
    r->answered = true;
    return true;
}

bool tfn_web_hold(uint32_t id, uint32_t ms)
{
    req_t *r = of_id(id);
    if (!r || r->state != R_CALL || r->event != TFN_WEB_REQUEST || r->answered) {
        return false;
    }
    r->held = true;
    r->until = now_ms() + (ms > HOLD_MAX ? HOLD_MAX : ms);
    return true;
}

void tfn_web_wake(uint32_t id)
{
    SemaphoreHandle_t m = lock();
    req_t *r = of_id(id);
    if (r) {
        r->wake = true;
    }
    UNLOCK(m);
    if (r) {
        app_web_kick();
    }
}

int app_web_find(const char *id)
{
    for (int i = 0; id && i < WATCH_SVC_MAX; i++) {
        if (watch_svc_tab[i].on && watch_svc_tab[i].web && !strcmp(watch_svc_tab[i].id, id)) {
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------- the key

// (base32 of RFC 4648 with no I and O, which a person reads as 1 and 0: they are 8 and 9 here. 16 x 5 = 80 bits)
int app_web_key_of(const char *id, char *out, int max, bool fresh)
{
    static const char ABC[] = "ABCDEFGH8JKLMN9PQRSTUVWXYZ234567";
    char k[KEY_CHARS + 4] = "";
    if (!id) {
        return 0;
    }
    if (fresh || tfn_secret_get_for(id, SECRET, k, sizeof k) != KEY_CHARS + 3) {
        int n = 0;
        for (int i = 0; i < KEY_CHARS; i++) {
            if (i && i % 4 == 0) {
                k[n++] = '-';
            }
            k[n++] = ABC[esp_random() & 31];
        }
        k[n] = 0;
        if (!tfn_secret_set_for(id, SECRET, k)) {
            return 0;
        }
    }
    return snprintf(out, (size_t)max, "%s", k);
}

bool app_web_key_ok(const char *id, const char *auth)
{
    char k[KEY_CHARS + 4] = "";
    if (strncasecmp(auth, "Bearer ", 7) || tfn_secret_get_for(id, SECRET, k, sizeof k) != KEY_CHARS + 3) {
        return false;
    }
    auth += 7;
    // (the same time for each wrong key: no way to find it one character after the other)
    unsigned bad = strlen(auth) != KEY_CHARS + 3;
    for (int i = 0; i < KEY_CHARS + 3; i++) {
        bad |= (unsigned char)(k[i] ^ (bad ? 0 : auth[i]));
    }
    return !bad;
}

// ---------------------------------------------------------------- the shared memory

void *app_web_shared(const char *id, uint32_t code, size_t n)
{
    static struct {
        char id[24];
        uint32_t code;
        size_t n;
        void *mem;
    } T[4];
    if (!id || !n || n > SHARED_MAX) {
        return NULL;
    }
    void *got = NULL;
    SemaphoreHandle_t m = lock();
    int at = -1;
    for (int i = 0; i < 4; i++) {
        if (T[i].mem && !strcmp(T[i].id, id)) {
            at = i;
            break;
        }
        if (!T[i].mem && at < 0) {
            at = i;
        }
    }
    if (at >= 0) {
        if (T[at].mem && T[at].code == code) {
            got = T[at].n == n ? T[at].mem : NULL;
        } else {
            // (the block of an old version stays until the restart: its watcher can still hold it)
            got = big(n);
            if (got) {
                snprintf(T[at].id, sizeof T[at].id, "%s", id);
                T[at].code = code;
                T[at].n = n;
                T[at].mem = got;
            }
        }
    }
    UNLOCK(m);
    return got;
}
