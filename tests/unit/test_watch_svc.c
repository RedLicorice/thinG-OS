// The unit test of the rules of the background services (main/watch_svc.c, watch.h): the cap, the shortest period, the
// order of the ticks, the faults, the switch of the user, the unload of a watcher.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "watch.h"

// ---- a fake store (tfn/settings.h)
static struct {
    char k[16];
    uint32_t v;
} s_kv[32];
static int s_nkv;
uint32_t store_get(const char *key, uint32_t def)
{
    for (int i = 0; i < s_nkv; i++) {
        if (!strcmp(s_kv[i].k, key)) {
            return s_kv[i].v;
        }
    }
    return def;
}
void store_set(const char *key, uint32_t val)
{
    for (int i = 0; i < s_nkv; i++) {
        if (!strcmp(s_kv[i].k, key)) {
            s_kv[i].v = val;
            return;
        }
    }
    snprintf(s_kv[s_nkv].k, sizeof s_kv[0].k, "%s", key);
    s_kv[s_nkv++].v = val;
}

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static void tick_a(void)
{
}
static void tick_b(void)
{
}
static void tick_c(void)
{
}

static void web_a(const tfn_web_req_t *r)
{
    (void)r;
}

int main(void)
{
    const char *why = NULL;
    // the cap and the shortest period
    int a = watch_svc_add(0, "appa", "APP A", 7, 500, tick_a, 1000);
    int b = watch_svc_add(3, "appb", "APP B", 1, 4000, tick_b, 1000);
    CHECK(a >= 0 && b >= 0 && a != b);
    CHECK(watch_svc_tab[a].period == WATCH_SVC_MIN_MS);
    CHECK(watch_svc_add(5, "appc", "APP C", 1, 3000, tick_c, 1000) < 0);
    // the same watcher again: the same place, a new period
    CHECK(watch_svc_add(0, "appa", "APP A", 7, 3000, tick_a, 1000) == a);
    CHECK(watch_svc_tab[a].period == 3000);
    CHECK(watch_service_active());
    CHECK(watch_svc_state("appa", 7) == WATCH_SVC_RUNS);
    CHECK(watch_svc_state("nobody", 1) == WATCH_SVC_NONE);
    // the order of the ticks: a at 4000, b at 5000
    CHECK(watch_svc_due(3999) < 0);
    CHECK(watch_svc_wait(1000, 60000) == 3000);
    CHECK(watch_svc_due(4000) == a);
    CHECK(watch_svc_done(a, 4010, 10, &why));
    CHECK(watch_svc_tab[a].next == 7010);
    CHECK(watch_svc_due(5000) == b);
    CHECK(watch_svc_wait(5000, 100) == 0);
    // the faults: a slow tick is a fault; WATCH_SVC_FAULTS in a row stop the service of this version
    for (int k = 1; k < WATCH_SVC_FAULTS; k++) {
        CHECK(watch_svc_done(b, 6000, WATCH_SVC_BUDGET_MS + 1, &why));
    }
    CHECK(watch_svc_done(b, 6000, 20, &why));  // (a good tick: the count starts again)
    CHECK(watch_svc_tab[b].faults == 0);
    for (int k = 1; k < WATCH_SVC_FAULTS; k++) {
        CHECK(watch_svc_done(b, 6000, WATCH_SVC_BUDGET_MS + 1, &why));
    }
    why = NULL;
    CHECK(!watch_svc_done(b, 6000, WATCH_SVC_BUDGET_MS + 1, &why));
    CHECK(why != NULL);
    CHECK(watch_svc_state("appb", 1) == WATCH_SVC_FAULT);
    CHECK(watch_svc_due(1000000) != b);
    watch_svc_drop(3);
    CHECK(watch_svc_state("appb", 1) == WATCH_SVC_FAULT);  // (the store key: until a new version)
    CHECK(watch_svc_add(3, "appb", "APP B", 1, 4000, tick_b, 1000) < 0);
    CHECK(watch_svc_state("appb", 2) == WATCH_SVC_NONE);
    b = watch_svc_add(3, "appb", "APP B", 2, 4000, tick_b, 1000);  // (a new version)
    CHECK(b >= 0);
    // the switch of SETUP: no tick, not active, the state; the key stays for the next load
    watch_svc_user_set(a, false);
    watch_svc_user_set(b, false);
    CHECK(!watch_service_active());
    CHECK(watch_svc_due(1000000) < 0);
    CHECK(watch_svc_wait(0, 777) == 777);
    CHECK(watch_svc_state("appa", 7) == WATCH_SVC_USER_OFF);
    watch_svc_drop(0);
    CHECK(watch_svc_state("appa", 7) == WATCH_SVC_USER_OFF);
    a = watch_svc_add(0, "appa", "APP A", 8, 3000, tick_a, 1000);
    CHECK(a >= 0 && watch_svc_tab[a].user_off);
    watch_svc_user_set(a, true);
    CHECK(watch_service_active());
    CHECK(watch_svc_state("appa", 8) == WATCH_SVC_RUNS);
    // the JSON of the console
    char j[512];
    watch_svc_json(j, sizeof j, 1000);
    CHECK(strstr(j, "\"id\":\"appa\"") && strstr(j, "\"on\":true") && strstr(j, "\"on\":false"));
    // the unload of the watchers
    watch_svc_drop(0);
    watch_svc_drop(3);
    CHECK(!watch_service_active());
    CHECK(watch_svc_add(9, NULL, "X", 1, 3000, tick_c, 0) < 0);
    CHECK(watch_svc_add(9, "x", "X", 1, 3000, NULL, 0) < 0);
    // a service that only answers web requests: it runs with no tick; the same watcher can have both in one place
    a = watch_svc_web(4, "appw", "APP W", 1, "mcp", web_a);
    CHECK(a >= 0 && watch_service_active());
    CHECK(watch_svc_state("appw", 1) == WATCH_SVC_RUNS);
    CHECK(watch_svc_due(1000000) < 0);
    CHECK(watch_svc_wait(0, 777) == 777);
    watch_svc_json(j, sizeof j, 1000);
    CHECK(strstr(j, "\"web\":\"mcp\"") && strstr(j, "\"next_ms\":0"));
    CHECK(watch_svc_add(4, "appw", "APP W", 1, 3000, tick_a, 1000) == a);
    CHECK(watch_svc_tab[a].web == web_a && watch_svc_due(4000) == a);
    watch_svc_user_set(a, false);
    CHECK(!watch_service_active() && watch_svc_state("appw", 1) == WATCH_SVC_USER_OFF);
    watch_svc_drop(4);
    CHECK(watch_svc_web(4, "appx", "X", 1, "mcp", NULL) < 0);
    if (s_fail) {
        printf("WATCH SVC: %d FAULTS\n", s_fail);
        return 1;
    }
    printf("WATCH SVC OK\n");
    return 0;
}
