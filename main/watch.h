#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/watch.h.
#include "tfn/watch.h"
#include "tfn/web.h"

#include <stdbool.h>
#include <stdint.h>

// (main.c) the watch task, after tfn_init()
void watch_init(void);
// the rounds (SETUP > NOTIFICATIONS): 0 = OFF, else the minutes between two rounds (5, 10, 15, 30)
int watch_every(void);
void watch_set_every(int min);
// (notify.c) the name of the app whose watcher runs on this task now (tfn_notify of a watcher), NULL = none
const char *tfn_watch_app_now(void);
// the watchers (the log, the manager): JSON of the loaded watchers, their last check and their faults
int tfn_watch_json(char *out, int max);
// (tests: the console "watch now") a round now with all the watchers
void tfn_watch_now(void);
// (power.c DEEP IDLE) a round is due or runs now, or a service runs: the radio stays on for it
bool watch_busy(void);

// ---- THE BACKGROUND SERVICES (watch_svc.c: the table and its rules; tfn_watch.c runs the ticks on the watch task)
typedef struct {
    bool on;                // a place in use
    bool user_off;          // the user stopped it (SETUP > NOTIFICATIONS; the store key "so_<hash of the id>")
    int slot;               // the place of its watcher (tfn_app_priv.h tfa_w)
    uint32_t code;          // the version of its app
    char id[24], name[24];  // its app
    uint32_t period;        // ms
    void (*tick)(void);
    void (*web)(const tfn_web_req_t *);  // it answers web requests (tfn_web_serve; app_web.c has them)
    char kind[12];                       // what for ("mcp")
    int64_t next;                        // ms: the next tick
    int faults;                          // ticks in a row over the budget
    int last_ms, max_ms;
    uint32_t runs;
} watch_svc_t;
extern watch_svc_t watch_svc_tab[WATCH_SVC_MAX];
// a new service of the watcher in place slot (or a change of its period and tick): its index, or -1 (no place, or
// off after a fault: the store key "sf_<hash of the id>" = the version of the app at the fault)
int watch_svc_add(int slot, const char *id, const char *name, uint32_t code, uint32_t period_ms, void (*tick)(void),
                  int64_t now);
// the same for a watcher that answers web requests (with or without a tick)
int watch_svc_web(int slot, const char *id, const char *name, uint32_t code, const char *kind,
                  void (*web)(const tfn_web_req_t *));
void watch_svc_drop(int slot);   // the watcher of this place unloads
int watch_svc_due(int64_t now);  // a service whose tick is due now (-1 = none)
// the ms to the next due tick (max = when no service is due before it)
int64_t watch_svc_wait(int64_t now, int64_t max);
// the end of a tick of service i (ms: its length): the next time, the faults. false = the service is off now (it took
// too long WATCH_SVC_FAULTS times in a row); then *why has the text for the user.
bool watch_svc_done(int i, int64_t now, int ms, const char **why);
bool watch_service_active(void);  // a service runs (not stopped by the user): the WiFi stays, no automatic POWER OFF
int watch_svc_state(const char *id, uint32_t code);   // WATCH_SVC_* of an app
void watch_svc_user_set(int i, bool on);              // SETUP > NOTIFICATIONS: the switch of service i
int watch_svc_json(char *out, int max, int64_t now);  // the services (the console "watch")
