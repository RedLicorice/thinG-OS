#pragma once
// The OS part of the web requests of the apps (tfn/web.h): the table of the requests (app_web.c). It has no HTTP code:
// app_web_http.c gives it the requests of the board web server, the simulator gives it the ones of a test.
#include "tfn/web.h"
#include "watch.h"

// what a request needs from its transport. The functions run on the watch task; false = the client is gone.
typedef struct {
    bool (*answer)(void *conn, int status, const char *type, const char *body);  // the whole answer
    bool (*stream)(void *conn);                                                  // the start of an event stream
    bool (*send)(void *conn, const char *text);                                  // a part of the stream
    // the end (always the last call): ok = the connection can stay; stream = an event stream ran
    void (*close)(void *conn, bool ok, bool stream);
} app_web_io_t;

// the texts of a new request (the table copies them)
typedef struct {
    const char *verb, *path, *body, *agent, *version, *method, *name;
    int len;
} app_web_in_t;

// a new request for the watcher in place slot, from any task: false = no place (503) or no memory; then conn stays with
// the caller. app_web_kick() must wake the watch task.
bool app_web_add(int slot, const app_web_in_t *in, const app_web_io_t *io, void *conn);
void app_web_kick(void);  // (tfn_watch.c: it wakes the watch task)

// ---- the watch task
typedef struct {
    int slot;  // the place of the watcher
    int svc;   // its index in watch_svc_tab
    void (*fn)(const tfn_web_req_t *);
    tfn_web_req_t req;
} app_web_ev_t;
// the next event that is due (false = none). The caller calls ev->fn(&ev->req) as a service tick (the crash guard, the
// owner), and then app_web_done().
bool app_web_next(int64_t now, app_web_ev_t *ev);
void app_web_done(const app_web_ev_t *ev);
int64_t app_web_wait(int64_t now, int64_t max);  // the ms to the next event (max = none before it)
void app_web_drop(int slot);                     // the watcher of this place unloads: its requests end

// ---- the key (the secret "web_key" of the app). id = the app
int app_web_key_of(const char *id, char *out, int max, bool fresh);  // fresh = a new key; it makes the first one too
bool app_web_key_ok(const char *id, const char *authorization);      // the value of the header Authorization
// the service of an app that answers requests: its index in watch_svc_tab, or -1
int app_web_find(const char *id);
// the shared memory of the app id, version code (tfn_shared)
void *app_web_shared(const char *id, uint32_t code, size_t n);

// ---- the board web server (app_web_http.c)
void app_web_register(void *server);  // /x/<id> and /api/apps/web
void app_web_tick(void);              // (main.c, each frame) the question of the key for a page or a phone
