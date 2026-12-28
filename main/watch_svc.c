// TFN OS: the background services of the watchers (watch.h): the table and its rules. No task and no ESP-IDF call
// here: tfn_watch.c runs the ticks on the watch task (the simulator and the unit test use this file too).
// The rules:
// - WATCH_SVC_MAX services on the board (a watcher has one; a new call of the same watcher changes it);
// - the period is WATCH_SVC_MIN_MS or more;
// - a tick of more than WATCH_SVC_BUDGET_MS is a fault; WATCH_SVC_FAULTS faults in a row stop the service until a new
//   version of the app (the store key "sf_<hash>" = that version);
// - the user can stop a service (the store key "so_<hash>" = 1): it stays in the table (SETUP shows it), with no tick.
#include <stdio.h>
#include <string.h>
#include "tfn/settings.h"
#include "watch.h"

watch_svc_t watch_svc_tab[WATCH_SVC_MAX];

static uint32_t fnv32(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) {
        h = (h ^ (uint8_t)*s) * 16777619u;
    }
    return h;
}
static void key_of(char kind, const char *id, char k[16])
{
    snprintf(k, 16, "s%c_%08lx", kind, (unsigned long)fnv32(id));
}

// the place of the watcher in slot (the one that it has, or a new one), -1 = none
static int place(int slot, const char *id, const char *name, uint32_t code)
{
    if (!id) {
        return -1;
    }
    char k[16];
    key_of('f', id, k);
    if (store_get(k, 0) == code) {
        return -1;  // (off after a fault of this version)
    }
    int i = 0;
    while (i < WATCH_SVC_MAX && !(watch_svc_tab[i].on && watch_svc_tab[i].slot == slot)) {
        i++;
    }
    if (i == WATCH_SVC_MAX) {
        i = 0;
        while (i < WATCH_SVC_MAX && watch_svc_tab[i].on) {
            i++;
        }
        if (i == WATCH_SVC_MAX) {
            return -1;  // (no place)
        }
        watch_svc_t *S = &watch_svc_tab[i];
        memset(S, 0, sizeof *S);
        S->slot = slot;
        S->code = code;
        snprintf(S->id, sizeof S->id, "%s", id);
        snprintf(S->name, sizeof S->name, "%s", name ? name : id);
        key_of('o', id, k);
        S->user_off = store_get(k, 0) != 0;
        S->on = true;
    }
    return i;
}

int watch_svc_add(int slot, const char *id, const char *name, uint32_t code, uint32_t period_ms, void (*tick)(void),
                  int64_t now)
{
    const int i = tick ? place(slot, id, name, code) : -1;
    if (i < 0) {
        return -1;
    }
    watch_svc_t *S = &watch_svc_tab[i];
    S->period = period_ms < WATCH_SVC_MIN_MS ? WATCH_SVC_MIN_MS : period_ms;
    S->tick = tick;
    S->next = now + S->period;
    return i;
}

int watch_svc_web(int slot, const char *id, const char *name, uint32_t code, const char *kind,
                  void (*web)(const tfn_web_req_t *))
{
    const int i = web ? place(slot, id, name, code) : -1;
    if (i >= 0) {
        watch_svc_t *S = &watch_svc_tab[i];
        snprintf(S->kind, sizeof S->kind, "%s", kind ? kind : "");
        S->web = web;
    }
    return i;
}

void watch_svc_drop(int slot)
{
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        if (watch_svc_tab[i].on && watch_svc_tab[i].slot == slot) {
            memset(&watch_svc_tab[i], 0, sizeof watch_svc_tab[i]);
        }
    }
}

static bool runs(const watch_svc_t *S)
{
    return S->on && !S->user_off && (S->tick || S->web);
}

int watch_svc_due(int64_t now)
{
    int best = -1;
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        const watch_svc_t *S = &watch_svc_tab[i];
        if (runs(S) && S->tick && now >= S->next && (best < 0 || S->next < watch_svc_tab[best].next)) {
            best = i;
        }
    }
    return best;
}

int64_t watch_svc_wait(int64_t now, int64_t max)
{
    int64_t w = max;
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        const watch_svc_t *S = &watch_svc_tab[i];
        if (runs(S) && S->tick && S->next - now < w) {
            w = S->next - now;
        }
    }
    return w < 0 ? 0 : w;
}

bool watch_svc_done(int i, int64_t now, int ms, const char **why)
{
    watch_svc_t *S = &watch_svc_tab[i];
    if (!S->on) {
        return true;  // (the watcher went in its own tick)
    }
    S->runs++;
    S->last_ms = ms;
    if (ms > S->max_ms) {
        S->max_ms = ms;
    }
    // the next tick: one period after the end of this one (a slow tick does not make the ticks come together)
    S->next = now + S->period;
    if (ms <= WATCH_SVC_BUDGET_MS) {
        S->faults = 0;
        return true;
    }
    if (++S->faults < WATCH_SVC_FAULTS) {
        return true;
    }
    char k[16];
    key_of('f', S->id, k);
    store_set(k, S->code);
    if (why) {
        *why = "IT TOOK TOO LONG FIVE TIMES IN A ROW. A NEW VERSION OF THE APP TURNS IT ON AGAIN.";
    }
    S->web = NULL;
    S->tick = NULL;  // (the caller removes it after the notice: it needs the name)
    return false;
}

bool watch_service_active(void)
{
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        if (runs(&watch_svc_tab[i])) {
            return true;
        }
    }
    return false;
}

int watch_svc_state(const char *id, uint32_t code)
{
    if (!id) {
        return WATCH_SVC_NONE;
    }
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        const watch_svc_t *S = &watch_svc_tab[i];
        if (S->on && !strcmp(S->id, id)) {
            return S->user_off ? WATCH_SVC_USER_OFF : S->tick || S->web ? WATCH_SVC_RUNS : WATCH_SVC_FAULT;
        }
    }
    char k[16];
    key_of('f', id, k);
    if (code && store_get(k, 0) == code) {
        return WATCH_SVC_FAULT;
    }
    key_of('o', id, k);
    return store_get(k, 0) ? WATCH_SVC_USER_OFF : WATCH_SVC_NONE;
}

void watch_svc_user_set(int i, bool on)
{
    if (i < 0 || i >= WATCH_SVC_MAX || !watch_svc_tab[i].on) {
        return;
    }
    watch_svc_t *S = &watch_svc_tab[i];
    char k[16];
    key_of('o', S->id, k);
    store_set(k, on ? 0 : 1);
    S->user_off = !on;
    S->faults = 0;
}

int watch_svc_json(char *o, int max, int64_t now)
{
    int k = snprintf(o, max, "[");
    for (int i = 0, n = 0; i < WATCH_SVC_MAX && k < max - 160; i++) {
        const watch_svc_t *S = &watch_svc_tab[i];
        if (!S->on) {
            continue;
        }
        k += snprintf(o + k, max - k,
                      "%s{\"id\":\"%s\",\"period_ms\":%lu,\"on\":%s,\"runs\":%lu,\"last_ms\":%d,\"max_ms\":%d,"
                      "\"faults\":%d,\"next_ms\":%lld,\"web\":\"%s\"}",
                      n++ ? "," : "", S->id, (unsigned long)S->period, runs(S) ? "true" : "false",
                      (unsigned long)S->runs, S->last_ms, S->max_ms, S->faults,
                      S->tick ? (long long)(S->next - now) : 0LL, S->kind);
    }
    k += snprintf(o + k, max - k, "]");
    return k < max ? k : max - 1;
}
