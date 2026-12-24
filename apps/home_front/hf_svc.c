// HOME FRONT: the background service (the watcher of the app file: tfn/watch.h). It watches the alerts of Pikud HaOref
// for the chosen places also while another app runs and with the screen off.
//
// init() asks for a service tick each HF_SVC_MS (watch_service). Each tick:
// - reads the settings file again when the key "oref_ver" changes (the app writes it);
// - with the watch on and a chosen place: one GET of alerts.json (tn_fetch, HF_SVC_TIMEOUT at most), the reader and
//   the match (libs/oref/oref_core.inc);
// - an alert for the chosen places (once for its id and its places; the key "oref_seen" is shared with the app):
//   /data/oref_last.txt, the key "oref_seq", then tfn_notify_alert(): the screen comes on, the alert sound plays and
//   HOME FRONT opens with the argument "alert" (it shows the ALERT screen and plays the siren).
// The tests: the line "url file:<path>" of the settings file makes the tick read that file in place of the network
// (a fake source: the simulator and the board console).
// The check() of the watcher does nothing: the service does the work.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_heap_caps.h"
#include "tfn/notify.h"
#include "tfn/settings.h"
#include "tfn/watch.h"
#include "tfn/net.h"
#include "tfn/wifi.h"
#include "tfnet/tfnet.h"
#include "oref/oref_core.inc"

#define HF_SVC_MS      3000  // the period of the tick
#define HF_SVC_TIMEOUT 3500  // the longest GET (the budget of a tick is WATCH_SVC_BUDGET_MS)
#define HF_BODY_MAX    (24 * 1024)
#define HF_HDR         "Referer: https://www.oref.org.il/\r\nX-Requested-With: XMLHttpRequest\r\n"

static char *s_body;  // the answer (PSRAM)
static oref_cfg_t s_cfg;
static oref_alert_t s_al;
static uint32_t s_ver = 0xFFFFFFFFu;
static char s_seen[48];  // the id and the hash of the places of the last alert of this service
static char s_txt[3072];
static int s_m[OREF_MAXP];

static uint32_t fnv(uint32_t h, const char *s)
{
    for (; *s; s++) {
        h = (h ^ (uint8_t)*s) * 16777619u;
    }
    return h;
}

// the answer: from the network, or from a file of a test ("file:<path>"); its length, or -1
static int fetch(void)
{
    if (!strncmp(s_cfg.url, "file:", 5)) {
        return oref_read_all(s_cfg.url + 5, s_body, HF_BODY_MAX);
    }
    if (!net_online()) {
        return -1;
    }
    int st = 0;
    const int n = tn_fetch("GET", s_cfg.url[0] ? s_cfg.url : OREF_URL, HF_HDR, NULL, 0, s_body, HF_BODY_MAX - 1,
                           HF_SVC_TIMEOUT, NULL, &st);
    return st == 200 ? n : -1;
}

// an alert for the chosen places: the file and the keys (as the app), then the notice that opens the app
static void fire(int kind, int nm)
{
    int p = snprintf(s_txt, sizeof s_txt, "kind %d\ncat %d\nid %s\ntitle %s\ndesc %s\n", kind, s_al.cat, s_al.id,
                     s_al.title, s_al.desc);
    for (int i = 0; i < nm && p < (int)sizeof s_txt - OREF_LABEL * 2; i++) {
        p += snprintf(s_txt + p, sizeof s_txt - (size_t)p, "place %s\n", oref_place(&s_al, s_m[i]));
    }
    const uint32_t seq = store_get("oref_seq", 0) + 1;
    static char b[sizeof s_txt + 64];
    const int n = snprintf(b, sizeof b, "seq %lu\ntime %lld\n%s", (unsigned long)seq, (long long)time(NULL), s_txt);
    FILE *f = fopen(OREF_LAST, "wb");
    if (f) {
        fwrite(b, 1, (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1), f);
        fclose(f);
    }
    store_set("oref_seq", seq);
    const uint32_t fl = TFN_NOTIFY_WAKE | TFN_NOTIFY_OPEN | (s_cfg.sound ? TFN_NOTIFY_SOUND : 0);
    tfn_notify_alert(s_al.title[0] ? s_al.title : "HOME FRONT", nm ? oref_place(&s_al, s_m[0]) : "", "alert", fl);
}

static void tick(void)
{
    const uint32_t v = store_get("oref_ver", 0);
    if (v != s_ver) {
        s_ver = v;
        oref_cfg_default(&s_cfg);
        oref_cfg_read(OREF_CFG, &s_cfg);
    }
    if (!s_cfg.on || !s_cfg.n || !s_body) {
        return;
    }
    const int n = fetch();
    if (n < 0) {
        return;
    }
    s_body[n < HF_BODY_MAX ? n : HF_BODY_MAX - 1] = 0;
    if (!oref_parse(s_body, n, &s_al)) {
        return;
    }
    const int nm = oref_match(&s_al, &s_cfg, s_m, OREF_MAXP);
    if (!nm) {
        return;
    }
    const int kind = oref_kind(&s_al);
    if (kind != OREF_ALERT && !s_cfg.updates) {
        return;
    }
    uint32_t h = 2166136261u;
    for (int i = 0; i < nm; i++) {
        h = fnv(h, oref_place(&s_al, s_m[i]));
    }
    char key[sizeof s_seen];
    snprintf(key, sizeof key, "%.36s/%08lx", s_al.id, (unsigned long)h);
    const uint32_t hk = fnv(2166136261u, key) | 1;  // (the key of the app and its service)
    if (!strcmp(key, s_seen) || store_get("oref_seen", 0) == hk) {
        return;
    }
    snprintf(s_seen, sizeof s_seen, "%s", key);
    store_set("oref_seen", hk);
    fire(kind, nm);
}

static void init(void)
{
    s_body = heap_caps_malloc(HF_BODY_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    watch_service(HF_SVC_MS, tick);
}

static void check(void)
{
}

const watch_t watch_homefront = {60, init, check};
