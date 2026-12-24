// AI LIMITS: the usage limits of your Claude and ChatGPT (Codex) plans (a store app, UTIL).
//
// The board does it all itself, with no PC: it signs in to each plan with a login of its own (OAuth with
// PKCE: the setup page of the app, al_web.inc), keeps and renews its tokens (al_auth.inc), and asks the usage
// APIs: Claude (api.anthropic.com/api/oauth/usage) and ChatGPT (chatgpt.com/backend-api/wham/usage).
//
// The screen: a card for each plan (CLAUDE, CODEX), a meter for each window (5 HOURS, WEEK): the percent, a
// bar, a tick at the part of the window that went by (the pace: a bar past its tick uses the limit faster
// than the time goes), and the reset (IN 2H 41M  12:40, in the home zone of the board). A tap asks for a new
// round now; a hold (or CONNECT in the panel) shows the setup view with the QR code of the setup page. The
// last values stay in /data/ai_limits.txt: the app shows them at once when it opens.
//
// The tasks: a worker task of the app (its stack in PSRAM) does the HTTPS calls and serves the
// setup page; the app task writes the files (a task with its stack in PSRAM must not write the flash). On the
// PC (the host test, the simulator) there is no worker: update() runs its steps, and the test answers in
// place of the servers.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "esp_timer.h"
#include "tfn/app.h"
#include "tfn/device_guard.h"
#include "tfn/audio.h"
#include "tfn/board.h"
#include "tfn/gfx.h"
#include "tfn/input.h"
#include "tfn/mfont.h"
#include "tfn/qr.h"
#include "tfn/settings.h"
#include "tfn/alarm.h"
#include "tfn/tz.h"
#include "tfn/storage.h"
#include "tfn/sysui.h"
#include "tfn/uikit.h"
#include "tfn/net.h"
#include "tfn/wifi.h"
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include "mbedtls/platform.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#endif

#include "interfont/stocks_font.inc"  // the Inter faces of STOCKS (SF_*: the same look for the info apps)

#define SNAP_FILE  "/data/ai_limits.txt"  // the last values (shown at once at the next open)
#define AL_TXT_MAX 2048
#define AL_SRC     2  // the plans (cards)
#define AL_MET     4  // the meters of a plan
#define AL_NOTE    2
#define KEY_SCREEN "ai_limits_scr"  // the save keys start with the id of the app
#define KEY_IVL    "ai_limits_ivl"

#define C_BG     rgb(4, 6, 12)
#define C_CARD   rgb(16, 20, 32)
#define C_CARD2  rgb(30, 36, 54)
#define C_TXT    rgb(246, 247, 251)
#define C_DIM    rgb(146, 153, 176)
#define C_FAINT  rgb(84, 92, 118)
#define C_OK     rgb(34, 197, 94)
#define C_AMBER  rgb(251, 191, 36)
#define C_RED    rgb(239, 68, 68)
#define C_CLAUDE rgb(217, 119, 87)  // the accents of the two cards
#define C_CODEX  rgb(45, 190, 150)

// ---------------------------------------------------------------- the layout of each board kind
#if BOARD_BAR_SCREEN  // the 3.49: 640 x 172, the two cards side by side
#define CARD_Y       6
#define CARD_H       140
#define CARD_GAP     6
#define STATUS_BASE  165
#define SIDE_BY_SIDE 1
#define HEAD_H       36  // the head of a card: the dot, the title, the note, the plan
#define TITLE_BASE   28
#define CHIP_Y       9
#else  // the 320 x 240 frame (CoreS3, AMOLED, Watcher): the cards one over the other
#define CARD_Y       4
#define CARD_H       106
#define CARD_GAP     4
#define STATUS_BASE  235
#define SIDE_BY_SIDE 0
#define HEAD_H       32
#define TITLE_BASE   26
#define CHIP_Y       7
#endif
#define CAP(f) ((f)->asc * 3 / 4)  // the height of the capitals and digits of an Inter face (about)
// the round frame (APP_ROUND_HI, 466; the Watcher 412: scaled): the two cards one over the other in the middle of the
// circle, as wide as the circle at the narrower end of the two; the state line and the hint in the bottom cap
#define RV(v) ((v) * gfx_w / 466)
static int rnd_half(int y)
{
    const int R = gfx_w / 2, dy = y - gfx_h / 2;
    int h = 0;
    while ((h + 1) * (h + 1) + dy * dy <= R * R) {
        h++;
    }
    return h;
}

// ---------------------------------------------------------------- the data of the cards
typedef struct {
    char label[16];
    int pct;
    int32_t resets;      // Unix s; 0 = no window now
    int win;             // the window in minutes (0: none, for example the extra usage)
    char day[4], hm[6];  // the local time of the reset ("MON", "02:00"); "-" = none
} al_meter_t;

typedef struct {
    char id[10], title[16], plan[16], state[8];  // state: ok, stale (old values), err (no values)
    int32_t fetched;                             // the time of the values (Unix s)
    int32_t retry_at;                            // after a fault: the time of the next try (Unix s), 0 = none
    uint8_t conn;                                // 0 = not connected, 1 = connected, 2 = sign in again
    uint8_t busy;                                // a round runs
    int n, nn;
    al_meter_t m[AL_MET];
    char note[AL_NOTE][44];
} al_src_t;

typedef struct {
    int32_t now;  // the time of the data (Unix s; the Date of the servers)
    int seq, n;
    al_src_t s[AL_SRC];  // [0] Claude, [1] ChatGPT
} al_data_t;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// The network is up (on the PC: s_pc_net, which the host test changes).
#ifndef ESP_PLATFORM
static bool s_pc_net = true;
#endif
static bool net_up(void)
{
#ifdef ESP_PLATFORM
    return net_online();
#else
    return s_pc_net;
#endif
}

#include "al_util.inc"
#include "al_roots.inc"
#include "al_auth.inc"

// ---------------------------------------------------------------- the worker: the rounds

static tz_rule_t s_tz;   // the local zone of the board (the home zone: alarm_tz_get)
static al_data_t s_pub;  // the hand-over to the app task: the worker writes it while !s_pub_ready
static volatile bool s_pub_ready, s_pub_more, s_tap, s_task_done;
static volatile uint8_t s_check;   // the chime at the reset: a round of these plans now (bit = the plan)
static volatile int64_t s_upd_ms;  // the last update(): none for 3 s = the screen is off and the app waits
static int s_pub_seq;

static void local_dayhm(int64_t utc, char day[4], char hm[6])
{
    static const char *const D[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    tz_tm_t m;
    tz_split(utc + tz_offset(&s_tz, utc, NULL), &m);
    snprintf(day, 4, "%s", D[(m.wd % 7 + 7) % 7]);
    const int h = (m.h % 24 + 24) % 24, mi = (m.mi % 60 + 60) % 60;
    hm[0] = (char)('0' + h / 10);
    hm[1] = (char)('0' + h % 10);
    hm[2] = ':';
    hm[3] = (char)('0' + mi / 10);
    hm[4] = (char)('0' + mi % 10);
    hm[5] = 0;
}

static void build_pub(al_data_t *d)
{
    memset(d, 0, sizeof *d);
    d->now = (int32_t)w_epoch();
    d->seq = ++s_pub_seq;
    d->n = AC_N;
    for (int i = 0; i < AC_N; i++) {
        al_src_t *s = &d->s[i];
        *s = s_run[i].src;
        snprintf(s->id, sizeof s->id, "%s", i == AC_CLAUDE ? "claude" : "codex");
        snprintf(s->title, sizeof s->title, "%s", i == AC_CLAUDE ? "CLAUDE" : "CODEX");
        snprintf(s->plan, sizeof s->plan, "%s", s_ac[i].plan);
        s->conn = s_ac[i].rt[0] ? (s_ac[i].rejected ? 2 : 1) : 0;
        if (!s->state[0]) {
            snprintf(s->state, sizeof s->state, "%s", s->n ? "ok" : "err");
        }
        for (int k = 0; k < s->n; k++) {
            al_meter_t *m = &s->m[k];
            // (to the nearest minute: Claude resets at hh:mm:59.9, and its /usage says the next minute)
            if (m->resets) {
                local_dayhm(m->resets + 30, m->day, m->hm);
            }
        }
    }
}

static void publish(void)
{
    if (s_pub_ready) {  // (the app task did not take the last one yet)
        s_pub_more = true;
        return;
    }
    s_pub_more = false;
    build_pub(&s_pub);
    __sync_synchronize();
    s_pub_ready = true;
}

static int usage_get(int ac)
{
    const al_acct_t *a = &s_ac[ac];
    if (ac == AC_CLAUDE) {
        return al_http(false, C_USAGE, NULL, NULL, a->at, "anthropic-beta", C_BETA, &s_r);
    }
    return al_http(false, O_USAGE, NULL, NULL, a->at, a->acct[0] ? "ChatGPT-Account-Id" : NULL, a->acct, &s_r);
}

// The end of a round: good (the new values), or a fault (the old values stay, marked as old, with the
// reason).
static void round_done(int ac, int st, const al_src_t *got)
{
    al_acct_t *a = &s_ac[ac];
    al_run_t *u = &s_run[ac];
    const int64_t t = now_ms();
    u->src.busy = 0;
    if (got) {
        u->src.n = got->n;
        memcpy(u->src.m, got->m, sizeof got->m);
        u->src.nn = got->nn;
        memcpy(u->src.note, got->note, sizeof got->note);
        snprintf(u->src.state, sizeof u->src.state, "ok");
        u->src.fetched = (int32_t)w_epoch();
        u->src.retry_at = 0;
        u->fails = 0;
        u->ever = true;
        u->next_ms = t + (int64_t)s_ivl_min * 60000;
    } else if (a->rejected) {
        // (renew() wrote the reason into note[0]); no more rounds until a new login
        snprintf(u->src.state, sizeof u->src.state, "%s", u->src.n ? "stale" : "err");
        u->src.nn = 1;
        u->next_ms = INT64_MAX;
    } else {
        int64_t wait;
        char why[44];
        if (st == 429) {
            // a real limit of the requests (renew() was tried first): Retry-After, else 10, 20, 40 minutes
            wait = s_r.retry_after > 0 ? (int64_t)s_r.retry_after * 1000 : 600000LL << (u->fails < 2 ? u->fails : 2);
            if (wait > 3600000) {
                wait = 3600000;
            }
            snprintf(why, sizeof why, "RATE LIMITED");
        } else {
            wait = 120000LL << (u->fails < 4 ? u->fails : 4);
            if (wait > 1800000) {
                wait = 1800000;
            }
            // (short: the note shows between the title and the plan chip)
            if (st == 200) {
                snprintf(why, sizeof why, "UNREADABLE ANSWER");
            } else if (st < 0) {
                snprintf(why, sizeof why, "NO ANSWER");
            } else {
                snprintf(why, sizeof why, "SERVER: HTTP %d", st);
            }
        }
        u->fails++;
        u->next_ms = t + wait;
        u->src.retry_at = w_epoch() ? (int32_t)(w_epoch() + wait / 1000) : 0;
        snprintf(u->src.state, sizeof u->src.state, "%s", u->src.n ? "stale" : "err");
        snprintf(u->src.note[0], sizeof u->src.note[0], "%s", why);
        u->src.nn = 1;
    }
    publish();
}

// One round of a plan: the renewal when its time came, the usage (a renewal and one more try after 401 / 403,
// and after 429 for Claude), the plan of Claude once a day.
static void round_acct(int ac)
{
    al_acct_t *a = &s_ac[ac];
    al_run_t *u = &s_run[ac];
    u->last_ms = now_ms();
    u->src.busy = 1;
    publish();
    const int64_t ep = w_epoch();
    const int64_t every = ac == AC_CLAUDE ? RENEW_C_S : RENEW_O_S;
    int rr = 0;
    if (!a->at[0] || (ep && ((a->expires && ep > a->expires - 600) || !a->renewed || ep - a->renewed >= every))) {
        rr = renew(ac);
    }
    if (rr < 0) {
        round_done(ac, 0, NULL);
        return;
    }
    int st = usage_get(ac);
    if ((st == 401 || st == 403 || (st == 429 && ac == AC_CLAUDE)) && rr <= 0) {
        rr = renew(ac);
        if (rr < 0) {
            round_done(ac, 0, NULL);
            return;
        }
        if (rr > 0) {
            st = usage_get(ac);
        }
    }
    static al_src_t got;
    memset(&got, 0, sizeof got);
    const int n = st != 200         ? 0
                  : ac == AC_CLAUDE ? parse_claude(s_r.body, &got)
                                    : parse_openai(s_r.body, w_epoch(), &got, a->plan, sizeof a->plan);
    if (n > 0 && ac == AC_CLAUDE && (!a->plan[0] || (w_epoch() && w_epoch() - a->plan_at > 86400))) {
        claude_plan();
    }
    round_done(ac, st, n > 0 ? &got : NULL);
}

// One step of the worker: the tap of the user, the rounds that are due, a hand-over that waited.
static void work_step(void)
{
    const int64_t t = now_ms();
    if (s_tap) {  // (a tap: a new round now, but not two in a minute)
        s_tap = false;
        for (int ac = 0; ac < AC_N; ac++) {
            if (s_ac[ac].rt[0] && !s_ac[ac].rejected && t - s_run[ac].last_ms >= 60000) {
                s_run[ac].next_ms = 0;
            }
        }
    }
    if (s_check) {  // (the chime: the reset time came; a round, not two in 45 s)
        const uint8_t c = s_check;
        s_check = 0;
        for (int ac = 0; ac < AC_N; ac++) {
            if ((c >> ac & 1) && t - s_run[ac].last_ms >= 45000) {
                s_run[ac].next_ms = 0;
            }
        }
    }
    if (net_up()) {
        for (int ac = 0; ac < AC_N && !s_quit; ac++) {
            if (s_ac[ac].rt[0] && !s_ac[ac].rejected && t >= s_run[ac].next_ms) {
                round_acct(ac);
            }
        }
    }
    if (s_pub_more && !s_pub_ready) {
        publish();
    }
    if (s_save_again && !s_save_ready) {
        s_save_again = false;
        queue_save();
    }
}

#include "al_web.inc"

#ifdef ESP_PLATFORM
static TaskHandle_t s_task;

static void worker(void *arg)
{
    (void)arg;
    publish();
    while (!s_quit) {
        if (net_up()) {
            web_poll(150);  // (the setup page: it waits for a request at most 150 ms)
        } else {
            web_close();
            vTaskDelay(pdMS_TO_TICKS(200));
        }
        // the screen is off and update() does not run (a chime that waits, until shortly before its reset):
        // no rounds, no page, the CPU can sleep (the light sleep of STANDBY); the next update() starts them
        // again
        while (!s_quit && s_upd_ms && now_ms() - s_upd_ms > 3000) {
            web_close();
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        work_step();
    }
    web_close();
    s_task_done = true;
    vTaskDeleteWithCaps(NULL);  // a task of the app ends (behave.md section 10)
}
#endif

// ---------------------------------------------------------------- the file of the last values
// AILIM 1 / T <now> <seq> / P <id> <state> <fetched> <plan|-> <title> / M <id> <pct> <resets> <win> <day>
// <hm> <label> / N <id> <note>. The parser takes only these lines (a damaged file shows nothing, it does not
// stop the app).

static char *next_tok(char **p)
{
    char *s = *p;
    while (*s == ' ') {
        s++;
    }
    if (!*s) {
        return NULL;
    }
    char *e = s;
    while (*e && *e != ' ') {
        e++;
    }
    if (*e) {
        *e++ = 0;
    }
    *p = e;
    return s;
}

static char *rest_of(char *p)
{
    while (*p == ' ') {
        p++;
    }
    int n = (int)strlen(p);
    while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\r')) {
        p[--n] = 0;
    }
    return p;
}

static void copy_txt(char *dst, int n, const char *src)
{
    int i = 0;
    for (; src && src[i] && i < n - 1; i++) {
        dst[i] = (src[i] >= 32 && src[i] < 127) ? src[i] : ' ';
    }
    dst[i] = 0;
}

static int32_t num(const char *t)
{
    return t ? (int32_t)strtol(t, NULL, 10) : 0;
}

static const char *or_empty(const char *t)
{
    return t ? t : "";
}

static al_src_t *src_of(al_data_t *d, const char *id)
{
    for (int i = 0; i < d->n; i++) {
        if (!strcmp(d->s[i].id, id)) {
            return &d->s[i];
        }
    }
    return NULL;
}

static bool al_parse(const char *txt, int len, al_data_t *d)
{
    static char buf[AL_TXT_MAX + 1];
    if (len <= 0 || len > AL_TXT_MAX) {
        return false;
    }
    memcpy(buf, txt, (size_t)len);
    buf[len] = 0;
    memset(d, 0, sizeof *d);
    char *line = buf;
    bool head = false;
    while (line && *line) {
        char *nl = strchr(line, '\n');
        if (nl) {
            *nl = 0;
        }
        char *p = line;
        char *k = next_tok(&p);
        if (!head) {
            char *v = next_tok(&p);
            if (!k || strcmp(k, "AILIM") || !v || num(v) < 1) {
                return false;
            }
            head = true;
        } else if (k && !strcmp(k, "T")) {
            d->now = num(next_tok(&p));
            d->seq = (int)num(next_tok(&p));
        } else if (k && !strcmp(k, "P") && d->n < AL_SRC) {
            char *id = next_tok(&p);
            if (id && !src_of(d, id)) {
                al_src_t *s = &d->s[d->n++];
                copy_txt(s->id, sizeof s->id, id);
                copy_txt(s->state, sizeof s->state, next_tok(&p));
                s->fetched = num(next_tok(&p));
                char *plan = next_tok(&p);
                copy_txt(s->plan, sizeof s->plan, plan && strcmp(plan, "-") ? plan : "");
                for (char *c = s->plan; *c; c++) {
                    if (*c == '_') {
                        *c = ' ';  // ("MAX_20X": the plan is one word in the file)
                    }
                }
                copy_txt(s->title, sizeof s->title, rest_of(p));
                if (!s->title[0]) {
                    copy_txt(s->title, sizeof s->title, s->id);
                }
            }
        } else if (k && !strcmp(k, "M")) {
            al_src_t *s = src_of(d, or_empty(next_tok(&p)));
            if (s && s->n < AL_MET) {
                al_meter_t *m = &s->m[s->n++];
                const int pct = (int)num(next_tok(&p));
                m->pct = pct < 0 ? 0 : pct > 999 ? 999 : pct;
                m->resets = num(next_tok(&p));
                m->win = (int)num(next_tok(&p));
                copy_txt(m->day, sizeof m->day, next_tok(&p));
                copy_txt(m->hm, sizeof m->hm, next_tok(&p));
                copy_txt(m->label, sizeof m->label, rest_of(p));
            }
        } else if (k && !strcmp(k, "N")) {
            al_src_t *s = src_of(d, or_empty(next_tok(&p)));
            if (s && s->nn < AL_NOTE) {
                copy_txt(s->note[s->nn++], sizeof s->note[0], rest_of(p));
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    return head;
}

static int al_format(const al_data_t *d, char *out, int cap)
{
    int o = snprintf(out, (size_t)cap, "AILIM 1\nT %ld %d\n", (long)d->now, d->seq);
    for (int i = 0; i < d->n && o < cap; i++) {
        const al_src_t *s = &d->s[i];
        if (!s->n) {
            continue;
        }
        char plan[sizeof s->plan];
        snprintf(plan, sizeof plan, "%s", s->plan[0] ? s->plan : "-");
        for (char *c = plan; *c; c++) {
            if (*c == ' ') {
                *c = '_';
            }
        }
        o += snprintf(out + o, (size_t)(cap - o), "P %s %s %ld %s %s\n", s->id, s->state, (long)s->fetched, plan,
                      s->title);
        for (int k = 0; k < s->n && o < cap; k++) {
            const al_meter_t *m = &s->m[k];
            o += snprintf(out + o, (size_t)(cap - o), "M %s %d %ld %d %s %s %s\n", s->id, m->pct, (long)m->resets,
                          m->win, m->day[0] ? m->day : "-", m->hm[0] ? m->hm : "-", m->label);
        }
        for (int k = 0; k < s->nn && o < cap; k++) {
            o += snprintf(out + o, (size_t)(cap - o), "N %s %s\n", s->id, s->note[k]);
        }
    }
    return o < cap ? o : -1;
}

// ---------------------------------------------------------------- the state of the app task

static al_data_t s_d;  // what the screen shows ([0] Claude, [1] ChatGPT)
static bool s_live;    // a hand-over of the worker came while the app is open
static bool s_setup;   // the setup view (the QR code of the setup page)
static bool s_keep_on;
static int64_t s_touch_ms, s_snap_ms, s_save_try_ms;
static int s_snap_seq;
static int64_t s_clk_epoch, s_clk_ms;  // the clock of the screen: the time of the data at a local ms

// The time now in Unix s (0: not known): the time of the servers from the hand-over; the board clock only
// when it has one (the board has SNTP only with the VPN).
static int64_t epoch_now(void)
{
    if (s_clk_ms) {
        return s_clk_epoch + (now_ms() - s_clk_ms) / 1000;
    }
    const time_t t = time(NULL);
    return t > 1700000000 ? (int64_t)t : 0;
}

static bool any_conn(void)
{
    return s_d.s[AC_CLAUDE].conn || s_d.s[AC_OPENAI].conn;
}

// ---------------------------------------------------------------- the chime at the reset
// When a plan reaches its limit, a button sets a chime for the reset of the usage, so the user knows when to go
// back to work. It also works with the sound OFF and the volume 0, and with the screen off. A tap on the
// card of a plan at its limit sets the chime, a tap again takes it away. After the reset time a round each
// minute, until the server says that the plan is under its limit (not the clock only); then the screen wakes,
// audio_alert() of the firmware plays the chime through the mute (the class sound.alert) and the setting
// goes. While a chime waits, app_t.background keeps update() and the sound on with the screen off. Only while
// AI LIMITS is the open app.
#define KEY_ALARM "ai_limits_alm"  // the plans with a chime (bits), kept over a close of the app
#define KEY_AVOL  "ai_limits_avol"
static const int AVOL[] = {30, 50, 75, 100};
static uint8_t s_alarm;               // bit = the plan
static int32_t s_alarm_seen[AL_SRC];  // the time of the values when the chime was set: only newer values decide
static int64_t s_alarm_ask_ms[AL_SRC];
static int s_avol = 50;
static int s_back = -1;  // the plan that came back (the banner), -1 = none
static int64_t s_back_until;
static int64_t s_chime_end;  // the chime plays until then (the sound must stay on)
static struct {
    int x, y, w, h;
} s_box[AL_SRC];  // the cards on the screen now (the taps)

// two bell phrases up (about 3 s): C6 E6 G6 C7
static const tune_note_t BACK_CHIME[] = {
        {0, 170, 84, 0, W_SINE, 80},    {190, 170, 88, 0, W_SINE, 80},
        {380, 170, 91, 0, W_SINE, 80},  {570, 650, 96, 0, W_SINE | TUNE_HOLD, 75},
        {1500, 170, 84, 0, W_SINE, 80}, {1690, 170, 88, 0, W_SINE, 80},
        {1880, 170, 91, 0, W_SINE, 80}, {2070, 900, 96, 0, W_SINE | TUNE_HOLD, 75},
};
#define BACK_N ((int)(sizeof BACK_CHIME / sizeof BACK_CHIME[0]))

// a plan at its limit: a window at 100 % or more (the values of the server, not the local reset time)
static bool limited(const al_src_t *s)
{
    for (int i = 0; i < s->n; i++) {
        if (s->m[i].pct >= 100) {
            return true;
        }
    }
    return false;
}

// the window at its limit that ends last (its reset is the time to go back to work), NULL = none
static const al_meter_t *limit_end(const al_src_t *s)
{
    const al_meter_t *e = NULL;
    for (int i = 0; i < s->n; i++) {
        if (s->m[i].pct >= 100 && (!e || s->m[i].resets > e->resets)) {
            e = &s->m[i];
        }
    }
    return e;
}

static void chime_set(int ac, bool on)
{
    s_alarm = (uint8_t)(on ? s_alarm | 1 << ac : s_alarm & ~(1 << ac));
    s_alarm_seen[ac] = s_d.s[ac].fetched;
    s_alarm_ask_ms[ac] = 0;
    store_set(KEY_ALARM, s_alarm);
    app_standby_hold(s_alarm != 0);  // (no power off in STANDBY before the chime)
}

static void alarm_test(void)
{
    audio_alert(BACK_CHIME, BACK_N, s_avol);
}

static void alarm_step(int64_t t)
{
    if (s_back >= 0 && t > s_back_until) {
        s_back = -1;
    }
    const int64_t ep = epoch_now();
    for (int ac = 0; ac < AL_SRC; ac++) {
        if (!(s_alarm >> ac & 1)) {
            continue;
        }
        const al_src_t *s = &s_d.s[ac];
        if (s->conn != 1 || !s_live) {
            continue;  // (no login now, or only the saved values: wait)
        }
        if (!s->busy && !strcmp(s->state, "ok") && s->fetched > s_alarm_seen[ac] && !limited(s)) {
            chime_set(ac, false);
            s_back = ac;
            s_back_until = t + 120000;
            s_chime_end = t + 4000;
            app_screen_wake();
            alarm_test();
            continue;
        }
        const al_meter_t *e = limit_end(s);
        if (e && e->resets && ep && ep >= e->resets + 5 && t - s_alarm_ask_ms[ac] >= 60000) {
            s_alarm_ask_ms[ac] = t;  // (the reset time came: ask the server, each minute)
            s_check |= (uint8_t)(1 << ac);
        }
    }
}

static void setup_url(char *out, int cap)
{
#ifdef ESP_PLATFORM
    const char *ip = wifi_ip();
    snprintf(out, (size_t)cap, "http://%s:%d", ip && ip[0] ? ip : "?", WEB_PORT);
#else
    snprintf(out, (size_t)cap, "http://192.0.2.10:%d", WEB_PORT);  // (the PC: an example address, RFC 5737)
#endif
}

static void snap_save(void)
{
    static char txt[AL_TXT_MAX];
    const int n = al_format(&s_d, txt, sizeof txt);
    if (n > 0 && storage_ok() && storage_write(SNAP_FILE, txt, (size_t)n)) {
        s_snap_seq = s_d.seq;
        s_snap_ms = now_ms();
    }
}

// (s_save_try_ms: the time of a write that failed; the next try waits 2 s. 0 = no fault: at once)
static void save_logins(void)
{
    if (!s_save_ready) {
        return;
    }
    if (acct_write(s_save_buf, s_save_len)) {
        __sync_synchronize();
        s_save_ready = false;
        s_save_try_ms = 0;
    } else {
        s_save_try_ms = now_ms();
    }
}

// the hand-over of the worker: take it
static void take_pub(void)
{
    if (!s_pub_ready) {
        return;
    }
    bool was[AL_SRC];
    for (int i = 0; i < AL_SRC; i++) {
        was[i] = s_d.s[i].conn == 1;
    }
    s_d = s_pub;
    __sync_synchronize();
    s_pub_ready = false;
    for (int i = 0; i < AL_SRC; i++) {
        if (!was[i] && s_d.s[i].conn == 1) {
            s_setup = false;  // (a new login: the board shows its values at once)
        }
    }
    s_live = true;
    if (s_d.now > 1700000000) {
        s_clk_epoch = s_d.now;
        s_clk_ms = now_ms();
    }
}

// ---------------------------------------------------------------- the settings panel

enum {
    IT_SCREEN,
    IT_IVL,
    IT_AVOL,
    IT_TEST,
    IT_CONNECT
};
static const char *const V_SCREEN[] = {"AUTO", "אוטומטי", "ALWAYS ON", "תמיד דולק"};
static const char *const V_IVL[] = {"2 MIN", "2 דקות", "5 MIN", "5 דקות", "15 MIN", "15 דקות"};
static const char *const V_AVOL[] = {"30%", "30%", "50%", "50%", "75%", "75%", "100%", "100%"};
static const int IVL_MIN[] = {2, 5, 15};
static const pitem_t ITEMS[] = {
        {PI_PICK, IT_SCREEN, 2, 0, {"SCREEN", "מסך"}, V_SCREEN, KEY_SCREEN},
        {PI_PICK, IT_IVL, 3, 1, {"UPDATE EVERY", "עדכון כל"}, V_IVL, KEY_IVL},
        {PI_PICK, IT_AVOL, 4, 1, {"CHIME VOLUME", "עוצמת הצליל"}, V_AVOL, KEY_AVOL},
        {PI_ACT, IT_TEST, 0, 0, {"TEST CHIME", "בדיקת הצליל"}, NULL, NULL},
        {PI_ACT, IT_CONNECT, 0, 0, {"CONNECT", "חיבור"}, NULL, NULL},
};
static void item_set(int id, int v)
{
    if (id == IT_SCREEN) {
        s_keep_on = v == 1;
    }
    if (id == IT_IVL) {
        s_ivl_min = IVL_MIN[v >= 0 && v < 3 ? v : 1];
    }
    if (id == IT_AVOL) {
        s_avol = AVOL[v >= 0 && v < 4 ? v : 1];
    }
    if (id == IT_TEST) {
        alarm_test();  // (through the mute too: the volume of the chime to hear)
    }
    if (id == IT_CONNECT) {
        s_setup = true;
    }
}
static void panel_resume(void)
{
    s_touch_ms = now_ms();
}
static const pitems_t PANEL = {ITEMS, 5, NULL, NULL, item_set, NULL, panel_resume};

// ---------------------------------------------------------------- the drawing helpers

static void fit_text(const mfont_t *f, int x, int base, const char *s, int w, uint16_t c)
{
    char t[96];
    snprintf(t, sizeof t, "%s", s);
    int n = (int)strlen(t);
    if (mf_width(f, t, 0) > w) {
        while (n > 0 && mf_width(f, t, 0) > w - mf_width(f, "...", 0)) {
            t[--n] = 0;
        }
        while (n > 0 && t[n - 1] == ' ') {
            t[--n] = 0;
        }
        snprintf(t + n, sizeof t - (size_t)n, "...");
    }
    mf_text(f, x, base, t, c, 255, 0);
}

static void right_text(const mfont_t *f, int rx, int base, const char *s, uint16_t c)
{
    mf_text(f, rx - mf_width(f, s, 0), base, s, c, 255, 0);
}

static void centre_text(const mfont_t *f, int cx, int base, const char *s, int w, uint16_t c)
{
    const int tw = mf_width(f, s, 0);
    if (tw <= w) {
        mf_text(f, cx - tw / 2, base, s, c, 255, 0);
    } else {
        fit_text(f, cx - w / 2, base, s, w, c);
    }
}

static uint16_t accent_of(const al_src_t *s)
{
    return strcmp(s->id, "codex") ? C_CLAUDE : C_CODEX;
}

static uint16_t level_col(int pct, uint16_t accent)
{
    return pct >= 90 ? C_RED : pct >= 75 ? C_AMBER : accent;
}

static void age_text(int64_t secs, char *o, int n)
{
    if (secs < 60) {
        snprintf(o, (size_t)n, "%d S AGO", (int)(secs < 0 ? 0 : secs));
    } else if (secs < 3600) {
        snprintf(o, (size_t)n, "%d MIN AGO", (int)(secs / 60));
    } else if (secs < 86400 * 2) {
        snprintf(o, (size_t)n, "%d H AGO", (int)(secs / 3600));
    } else {
        snprintf(o, (size_t)n, "%d DAYS AGO", (int)(secs / 86400));
    }
}

// The percent that shows: after the reset time the window is new (0 %) until the next round says more.
static int shown_pct(const al_meter_t *m, int64_t now)
{
    return m->resets && now && now >= m->resets ? 0 : m->pct;
}

// The reset line: "IN 2H 41M  12:40", "IN 5D 14H  MON 02:00", "NEW WINDOW", "NOT STARTED". full = false: only
// the countdown ("IN 5D 14H"), for a narrow box.
static void reset_text(const al_meter_t *m, int64_t now, char *o, int n, bool full)
{
    const bool has_at = full && m->hm[0] && strcmp(m->hm, "-");
    if (!m->resets) {  // (no window runs: it starts at the next use; win 0 = the monthly extra usage)
        snprintf(o, (size_t)n, "%s", m->win ? (full ? "NOT STARTED" : "IDLE") : (full ? "THIS MONTH" : "MONTH"));
        return;
    }
    if (!now) {  // (no clock yet: the local time of the reset only)
        if (m->hm[0] && strcmp(m->hm, "-")) {
            snprintf(o, (size_t)n, "RESETS %s %s", m->day, m->hm);
        } else {
            o[0] = 0;
        }
        return;
    }
    const int64_t d = m->resets - now;
    if (d <= 0) {
        snprintf(o, (size_t)n, "%s", full ? "NEW WINDOW" : "NEW");
        return;
    }
    char cd[24];
    if (d < 3600) {
        snprintf(cd, sizeof cd, "IN %dM", (int)((d + 59) / 60));
    } else if (d < 86400) {
        snprintf(cd, sizeof cd, "IN %dH %dM", (int)(d / 3600), (int)(d % 3600 / 60));
    } else {
        snprintf(cd, sizeof cd, "IN %dD %dH", (int)(d / 86400), (int)(d % 86400 / 3600));
    }
    if (!has_at) {
        snprintf(o, (size_t)n, "%s", cd);
    } else if (d < 86400) {
        snprintf(o, (size_t)n, "%s  %s", cd, m->hm);
    } else {
        snprintf(o, (size_t)n, "%s  %s %s", cd, m->day, m->hm);
    }
}

// The bar: the track, the fill, and the tick of the pace (the part of the window that went by).
static void bar(int x, int y, int w, int h, const al_meter_t *m, int pct, int64_t now, uint16_t col)
{
    ui_rrect(x, y, w, h, h / 2, C_CARD2);
    int fw = (int)((int64_t)w * (pct > 100 ? 100 : pct) / 100);
    if (fw > 0) {
        if (fw < h) {
            fw = h;  // (a small value still shows as a round dot)
        }
        ui_rrect(x, y, fw, h, h / 2, col);
    }
    if (m->resets && m->win > 0 && now && now < m->resets) {
        const int64_t left = m->resets - now, len = (int64_t)m->win * 60;
        if (left < len) {
            const int tx = x + (int)((int64_t)w * (len - left) / len);
            gfx_fill_rect(tx - 1, y - 3, 2, h + 6, C_TXT);
        }
    }
}

// (card() sets them for its meters) the chime of the plan: 0 = none, 1 = it can be set, 2 = set; the local
// time
static int s_draw_alarm;
static char s_draw_at[12];

// the reset line for a width: the whole one, else the countdown only (then fit_text cuts it). At the limit:
// the chime.
static void reset_fit(const al_meter_t *m, int pct, int64_t now, int w, char *rt, int n)
{
    if (pct >= 100) {
        const bool full = w >= 150;
        if (s_draw_alarm == 2) {
            snprintf(rt, (size_t)n, full ? "CHIME AT %s" : "CHIME %s", s_draw_at);
        } else if (s_draw_alarm == 1) {
            snprintf(rt, (size_t)n, "%s", full ? "TAP: CHIME AT RESET" : "TAP: CHIME");
        } else {
            snprintf(rt, (size_t)n, "%s", "LIMIT REACHED");
        }
        return;
    }
    reset_text(m, now, rt, n, true);
    if (mf_width(&SF_T13, rt, 0) > w) {
        reset_text(m, now, rt, n, false);
    }
}

// One meter in a box of w x h. A column (h >= 84: the meters side by side on a wide card): the label, the big
// percent, the bar and the reset one under the other. Tall (h >= 44, w >= 240): the big percent at the left,
// then the label, the bar and the reset. A cell (h >= 44, narrow: 3 or 4 meters on a card of the 3.49): the
// label, the percent with the bar, the reset. Short: the label and the reset on one line, then the percent
// and the bar.
static void meter(int x, int y, int w, int h, const al_meter_t *m, uint16_t accent, int64_t now)
{
    const int pct = shown_pct(m, now);
    const uint16_t col = level_col(pct, accent);
    char pt[16], rt[40];
    snprintf(pt, sizeof pt, "%d%%", pct);
    const uint16_t rc = pct < 100 ? C_TXT : s_draw_alarm == 2 ? C_OK : s_draw_alarm == 1 ? C_AMBER : C_RED;
    if (h >= 44 && h < 84 && w < 240) {
        const mfont_t *pf = &SF_T19;
        const int pw = mf_width(pf, "100%", 0);
        fit_text(&SF_T13, x, y + 12, m->label, w, C_DIM);
        mf_text(pf, x + pw - mf_width(pf, pt, 0), y + 31, pt, pct >= 75 ? col : C_TXT, 255, 0);
        bar(x + pw + 8, y + 31 - CAP(pf) / 2 - 4, w - pw - 8, 8, m, pct, now, col);
        reset_fit(m, pct, now, w, rt, sizeof rt);
        fit_text(&SF_T13, x, y + h - 3, rt, w, rc);
        return;
    }
    reset_fit(m, pct, now,
              h >= 84   ? w
              : h >= 44 ? w - mf_width(&SF_N34, "100%", 0) - 14
                        : w - mf_width(&SF_T13, m->label, 0) - 12,
              rt, sizeof rt);
    if (h >= 84) {
        const int y0 = y + (h - 88) / 2;
        fit_text(&SF_T13, x, y0 + 12, m->label, w, C_DIM);
        mf_text(&SF_N34, x - 2, y0 + 48, pt, pct >= 75 ? col : C_TXT, 255, 0);
        bar(x, y0 + 56, w, 10, m, pct, now, col);
        fit_text(&SF_T13, x, y0 + 84, rt, w, rc);
    } else if (h >= 44) {
        // (h 49 on the 3.49: the label on y+12, the bar y+18..28, the reset on y+43; the percent at the left)
        const mfont_t *pf = &SF_N34;
        const int pw = mf_width(pf, "100%", 0);
        mf_text(pf, x + pw - mf_width(pf, pt, 0), y + h - 8, pt, pct >= 75 ? col : C_TXT, 255, 0);
        const int bx = x + pw + 14, bw = w - pw - 14;
        fit_text(&SF_T13, bx, y + 12, m->label, bw, C_DIM);
        bar(bx, y + 18, bw, 10, m, pct, now, col);
        fit_text(&SF_T13, bx, y + h - 6, rt, bw, rc);
    } else {
        // (h 35 on the 320 x 240 frame: the label and the reset on y+12, then the percent and the bar; a
        // narrow cell where the two do not fit on one line: the reset takes the place of the bar)
        const mfont_t *pf = h >= 40 ? &SF_N26 : h >= 33 ? &SF_T19 : &SF_T16;
        const int pw = mf_width(pf, "100%", 0);
        fit_text(&SF_T13, x, y + 12, m->label, w, C_DIM);
        const int lw = mf_width(&SF_T13, m->label, 0) + 12;
        const bool beside = lw + mf_width(&SF_T13, rt, 0) <= w;
        if (beside) {
            right_text(&SF_T13, x + w, y + 12, rt, rc);
        }
        const int base = y + h - 3;
        if (beside) {
            mf_text(pf, x + pw - mf_width(pf, pt, 0), base, pt, pct >= 75 ? col : C_TXT, 255, 0);
            const int bh = h >= 40 ? 10 : 8;
            bar(x + pw + 12, base - CAP(pf) / 2 - bh / 2, w - pw - 12, bh, m, pct, now, col);
        } else {
            const int tw = mf_width(pf, pt, 0) + 10;
            mf_text(pf, x, base, pt, pct >= 75 ? col : C_TXT, 255, 0);
            reset_fit(m, pct, now, w - tw, rt, sizeof rt);
            fit_text(&SF_T13, x + tw, base - 1, rt, w - tw, rc);
        }
    }
}

static void card(int x, int y, int w, int h, const al_src_t *s, int64_t now)
{
    const uint16_t acc = accent_of(s);
    const int ac = (int)(s - s_d.s);
    s_box[ac].x = x, s_box[ac].y = y, s_box[ac].w = w, s_box[ac].h = h;
    const al_meter_t *le = s->conn == 1 ? limit_end(s) : NULL;
    s_draw_alarm = !le ? 0 : (s_alarm >> ac & 1) ? 2 : 1;
    snprintf(s_draw_at, sizeof s_draw_at, "%s", le && le->hm[0] && strcmp(le->hm, "-") ? le->hm : "RESET");
    ui_rrect(x, y, w, h, 12, C_CARD);
    ui_circle(x + 18, y + TITLE_BASE - CAP(&SF_N26) / 2, 5, acc, 255);
    mf_text(&SF_N26, x + 30, y + TITLE_BASE, s->title, C_TXT, 255, 0);
    int right = x + w - 12;
    const int nb = y + CHIP_Y + 11 + CAP(&SF_T13) / 2;  // (the baseline of the small texts of the head)
    if (s->plan[0]) {                                   // the plan chip
        const int cw = mf_width(&SF_T13, s->plan, 0) + 18;
        ui_rrect(right - cw, y + CHIP_Y, cw, 22, 11, ui_mix(C_CARD, acc, 70));
        mf_text(&SF_T13, right - cw + 9, nb, s->plan, C_TXT, 255, 0);
        right -= cw + 10;
    }
    // the note of the head: a fault of the last round first, then the age of old values, else the note of the
    // plan
    char nt[48] = "";
    uint16_t nc = C_DIM;
    const bool stale = !strcmp(s->state, "stale") || (now && s->fetched && now - s->fetched > 20 * 60);
    if (s->conn == 2) {
        // (the reason is in the middle of the card)
    } else if (s->busy) {
        snprintf(nt, sizeof nt, "UPDATING...");
    } else if (!strcmp(s->state, "stale") && s->n && s->nn) {
        snprintf(nt, sizeof nt, "%s", s->note[0]);
        nc = C_AMBER;
    } else if (stale && s->fetched && now) {
        char a[24];
        age_text(now - s->fetched, a, sizeof a);
        char *p = strstr(a, " AGO");
        if (p) {
            *p = 0;
        }
        snprintf(nt, sizeof nt, "%s OLD", a);  // ("40 MIN OLD")
        nc = C_AMBER;
    } else if (s->nn && s->n) {  // (a card with no meter shows its note in the middle)
        snprintf(nt, sizeof nt, "%s", s->note[0]);
    }
    // (only a whole note: a cut one tells nothing; the faults also show in the status line)
    const int tx = x + 30 + mf_width(&SF_N26, s->title, 0) + 12;
    if (nt[0] && mf_width(&SF_T13, nt, 0) <= right - tx) {
        right_text(&SF_T13, right, nb, nt, nc);
    }
    // the meters, or what to do
    const int mx = x + 14, mw = w - 28, my = y + HEAD_H, mh = h - HEAD_H - (SIDE_BY_SIDE ? 6 : 4);
    if (s->conn == 2) {
        centre_text(&SF_T16, x + w / 2, my + mh / 2 - 8, "SIGN IN AGAIN: HOLD THE SCREEN", mw, C_AMBER);
        if (s->nn) {
            centre_text(&SF_T13, x + w / 2, my + mh / 2 + 14, s->note[0], mw, C_DIM);
        }
        return;
    }
    if (!s->n) {
        const char *a = s->busy || !s->nn ? "GETTING THE LIMITS..." : s->note[0];
        centre_text(&SF_T16, x + w / 2, my + mh / 2, a, mw, s->busy || !s->nn ? C_DIM : C_AMBER);
        return;
    }
    // a wide card (one plan on the 3.49): the meters side by side; 3 or 4 meters: 2 columns; else one under
    // the other. A box higher than a tall meter needs gets the meter in its middle.
    const bool wide = mw >= 480 && s->n >= 2;
    const int cols = wide ? s->n : s->n >= 3 ? 2 : 1, gap = wide ? 28 : 20;
    const int rows = (s->n + cols - 1) / cols;
    const int cw = (mw - (cols - 1) * gap) / cols, rh = mh / rows, th = cols > 1 ? rh : rh > 52 ? 52 : rh;
    for (int i = 0; i < s->n; i++) {
        meter(mx + (i % cols) * (cw + gap), my + (i / cols) * rh + (rh - th) / 2, cw, th, &s->m[i], acc, now);
    }
}

static void status_line(int64_t now)
{
    const int y = gfx_round() ? RV(402) : STATUS_BASE;
    char a[48], b[96];
    uint16_t dot, c = C_DIM;
    const bool busy = s_d.s[0].busy || s_d.s[1].busy;
    const al_src_t *bad = NULL;  // the first plan whose last round failed
    for (int i = 0; i < AL_SRC && !bad; i++) {
        if (s_d.s[i].conn == 1 && strcmp(s_d.s[i].state, "ok") && s_d.s[i].nn && !s_d.s[i].busy) {
            bad = &s_d.s[i];
        }
    }
    const int arm = s_alarm & 1 ? AC_CLAUDE : s_alarm & 2 ? AC_OPENAI : -1;
    if (!net_up()) {
        dot = C_RED;
        c = C_RED;
        snprintf(b, sizeof b, "NO WIFI: CONNECT THE BOARD IN SETUP");
    } else if (arm >= 0 && s_d.s[arm].conn == 1) {
        // a chime waits: when, and that the screen can go off
        const al_meter_t *e = limit_end(&s_d.s[arm]);
        dot = C_OK;
        c = C_OK;
        if (e && e->resets && now && now < e->resets) {
            snprintf(b, sizeof b, "CHIME %s %s  -  THE SCREEN CAN GO OFF",
                     e->hm[0] && strcmp(e->hm, "-") ? e->hm : "AT RESET", s_d.s[arm].title);
        } else {
            snprintf(b, sizeof b, "CHIME SET: CHECKING %s", s_d.s[arm].title);
        }
    } else if (bad) {
        dot = C_AMBER;
        c = C_AMBER;
        const int64_t w = bad->retry_at && now ? bad->retry_at - now : 0;
        if (w > 0) {
            snprintf(b, sizeof b, "%s: %s  -  NEXT TRY IN %d MIN", bad->title, bad->note[0], (int)((w + 59) / 60));
        } else {
            snprintf(b, sizeof b, "%s: %s", bad->title, bad->note[0]);
        }
    } else if (busy) {
        dot = C_AMBER;
        snprintf(b, sizeof b, "UPDATING...");
    } else if (!s_live) {
        dot = C_FAINT;
        snprintf(b, sizeof b, "SAVED VALUES");
    } else {
        int64_t newest = 0;
        for (int i = 0; i < AL_SRC; i++) {
            if (s_d.s[i].conn == 1 && s_d.s[i].fetched > newest) {
                newest = s_d.s[i].fetched;
            }
        }
        dot = newest && now && now - newest < 20 * 60 ? C_OK : C_AMBER;
        if (newest && now) {
            age_text(now - newest, a, sizeof a);
            snprintf(b, sizeof b, "UPDATED %s", a);
        } else {
            snprintf(b, sizeof b, "NO VALUES YET");
        }
    }
    if (gfx_round()) {  // (the line and the hint centred, each as wide as the circle at its row)
        const int w1 = 2 * rnd_half(y) - 40, tw = mf_width(&SF_T16, b, 0) < w1 - 16 ? mf_width(&SF_T16, b, 0) : w1 - 16;
        ui_circle(gfx_w / 2 - tw / 2 - 10, y - 5, 4, dot, 255);
        centre_text(&SF_T16, gfx_w / 2 + 6, y, b, w1 - 16, c);
        centre_text(&SF_T16, gfx_w / 2, y + RV(26), "HOLD: CONNECT", 2 * rnd_half(y + RV(26)) - 30, C_FAINT);
        return;
    }
    ui_circle(14, y - 5, 4, dot, 255);
    const char *hint = SIDE_BY_SIDE ? "TAP: UPDATE   HOLD: CONNECT" : "HOLD: CONNECT";
    const int hw = mf_width(&SF_T13, hint, 0) + 16;
    fit_text(&SF_T13, 26, y, b, gfx_w - 32 - hw, c);
    right_text(&SF_T13, gfx_w - 8, y, hint, C_FAINT);
}

// The setup view: the QR code of the setup page and the state of each login.
static void setup_view(void)
{
    if (!device_guard_setup_allowed()) {
        centre_text(&SF_T19, gfx_w / 2, gfx_h / 2 - 10, "ADMIN ACCESS REQUIRED", gfx_w - 16, C_TXT);
        centre_text(&SF_T13, gfx_w / 2, gfx_h / 2 + 16, "UNLOCK IN SETUP, THEN RETURN HERE", gfx_w - 16, C_DIM);
        return;
    }
    char url[40];
    setup_url(url, sizeof url);
    const bool wifi = net_up();
#if SIDE_BY_SIDE
    const int qx = 14, tx = 160;
    const int side = wifi ? qr_side(4, url) : 0;
    if (side) {
        qr_draw(qx, (gfx_h - side) / 2, 4, url);
    }
    const int lx = side ? tx : 24;
    mf_text(&SF_N26, lx, 32, "CONNECT YOUR PLANS", C_TXT, 255, 0);
    if (wifi) {
        mf_text(&SF_T13, lx, 56, "Open this page on your phone or PC, then sign in:", C_DIM, 255, 0);
        mf_text(&SF_T19, lx, 82, url, C_TXT, 255, 0);
    } else {
        mf_text(&SF_T16, lx, 72, "THE BOARD IS NOT ON WIFI: CONNECT IT IN SETUP", C_RED, 255, 0);
    }
    for (int i = 0; i < AL_SRC; i++) {
        const al_src_t *s = &s_d.s[i];
        const int y = 110 + i * 22;
        ui_circle(lx + 5, y - 5, 5, i ? C_CODEX : C_CLAUDE, 255);
        mf_text(&SF_T16, lx + 16, y, i ? "CHATGPT" : "CLAUDE", C_TXT, 255, 0);
        char st[40];
        snprintf(st, sizeof st, "%s%s%s",
                 s->conn == 1   ? "CONNECTED"
                 : s->conn == 2 ? "SIGN IN AGAIN"
                                : "NOT CONNECTED",
                 s->conn == 1 && s->plan[0] ? "  -  " : "", s->conn == 1 ? s->plan : "");
        mf_text(&SF_T13, lx + 110, y, st, s->conn == 1 ? C_OK : s->conn == 2 ? C_AMBER : C_FAINT, 255, 0);
    }
    mf_text(&SF_T13, lx, 162,
            any_conn() ? "Keep the app open while you sign in.  TAP: BACK" : "Keep the app open while you sign in.",
            C_FAINT, 255, 0);
#else
    // (the round frames and the Tab5 have room: a bigger code and bigger text; before, all of it was a small block
    // at the top and the rest of the screen was empty)
    const bool big = gfx_round() || gfx_h >= 300;
    const int qm = !big ? 4 : gfx_w >= 440 ? 6 : 5;
    const int side = wifi ? qr_side(qm, url) : 0, oy = gfx_round() ? RV(52) : big ? 16 : 0;  // (the round frame: lower)
    if (side) {
        qr_draw((gfx_w - side) / 2, 6 + oy, qm, url);
    }
    const int gap = big ? 30 : 22;
    int y = (side ? side + 26 + (big ? 10 : 0) : 60) + oy;
    centre_text(big ? &SF_N26 : &SF_T19, gfx_w / 2, y, "CONNECT YOUR PLANS", gfx_w - 16, C_TXT);
    y += gap;
    if (wifi) {
        centre_text(big ? &SF_T19 : &SF_T16, gfx_w / 2, y, url, gfx_w - 16, C_DIM);
    } else {
        centre_text(big ? &SF_T16 : &SF_T13, gfx_w / 2, y, "THE BOARD IS NOT ON WIFI: CONNECT IT IN SETUP", gfx_w - 16,
                    C_RED);
    }
    y += gap;
    char st[64];
    for (int i = 0; i < AL_SRC; i++) {
        const al_src_t *s = &s_d.s[i];
        snprintf(st, sizeof st, "%s: %s", i ? "CHATGPT" : "CLAUDE",
                 s->conn == 1   ? "CONNECTED"
                 : s->conn == 2 ? "SIGN IN AGAIN"
                                : "NOT CONNECTED");
        centre_text(big ? &SF_T16 : &SF_T13, gfx_w / 2, y, st, gfx_w - 16,
                    s->conn == 1   ? C_OK
                    : s->conn == 2 ? C_AMBER
                                   : C_FAINT);
        y += big ? 24 : 18;
    }
    if (any_conn()) {
        centre_text(gfx_round() ? &SF_T16 : &SF_T13, gfx_w / 2, gfx_round() ? gfx_h - RV(44) : gfx_h - 4, "TAP: BACK",
                    gfx_w - 16, C_FAINT);
    }
#endif
}

// ---------------------------------------------------------------- the app

static void al_enter(int64_t now)
{
    (void)now;
    const int64_t t = now_ms();
    s_live = false;
    s_quit = false;
    s_task_done = false;
    s_tap = false;
    s_pub_ready = s_pub_more = s_save_ready = s_save_again = false;
    s_tok_busy = false;
    s_clk_ms = s_clk_epoch = 0;
    s_wclk_ms = s_wclk_epoch = 0;
    s_snap_ms = s_save_try_ms = 0;
    s_touch_ms = t;
    s_keep_on = store_get(KEY_SCREEN, 0) == 1;
    const uint32_t iv = store_get(KEY_IVL, 1);
    s_ivl_min = IVL_MIN[iv < 3 ? iv : 1];
    // the local zone of the board: the home zone (SETUP, CLOCK)
    char zone[64];
    alarm_tz_get(zone, sizeof zone);
    if (!tz_parse(zone, &s_tz)) {
        tz_parse("UTC0", &s_tz);
    }
    // the logins (the app task reads the file before the worker starts)
    acct_load();
    memset(s_run, 0, sizeof s_run);
    s_run[AC_CLAUDE].next_ms = t + 300;
    s_run[AC_OPENAI].next_ms = t + 1500;  // (the two first rounds one after the other)
    // the last values, at once
    static char txt[AL_TXT_MAX];
    size_t n = 0;
    al_data_t snap;
    memset(&s_d, 0, sizeof s_d);
    s_d.n = AL_SRC;
    if (storage_ok() && storage_read(SNAP_FILE, txt, sizeof txt, &n) && n && al_parse(txt, (int)n, &snap)) {
        s_d.now = snap.now;
        s_d.seq = s_snap_seq = snap.seq;
        for (int i = 0; i < snap.n; i++) {
            const int ac = strcmp(snap.s[i].id, "codex") ? AC_CLAUDE : AC_OPENAI;
            s_d.s[ac] = snap.s[i];
        }
    }
    for (int ac = 0; ac < AC_N; ac++) {
        al_src_t *s = &s_d.s[ac];
        snprintf(s->id, sizeof s->id, "%s", ac == AC_CLAUDE ? "claude" : "codex");
        snprintf(s->title, sizeof s->title, "%s", ac == AC_CLAUDE ? "CLAUDE" : "CODEX");
        s->conn = s_ac[ac].rt[0] ? (s_ac[ac].rejected ? 2 : 1) : 0;
        if (s_ac[ac].plan[0]) {
            snprintf(s->plan, sizeof s->plan, "%s", s_ac[ac].plan);
        }
        s->busy = 0;
        s_run[ac].src = *s;  // (the worker starts from the saved values)
        if (s->conn != 1) {
            s_run[ac].src.n = 0;
        }
    }
    s_setup = !any_conn();
    // the chimes that wait (kept over a close): only values newer than these decide
    s_alarm = (uint8_t)(store_get(KEY_ALARM, 0) & 3);
    const uint32_t av = store_get(KEY_AVOL, 1);
    s_avol = AVOL[av < 4 ? av : 1];
    s_back = -1;
    s_check = 0;
    s_upd_ms = 0;
    s_chime_end = 0;
    app_standby_hold(s_alarm != 0);
    memset(s_box, 0, sizeof s_box);
    for (int ac = 0; ac < AC_N; ac++) {
        s_alarm_seen[ac] = s_d.s[ac].fetched;
        s_alarm_ask_ms[ac] = 0;
    }
    sysui_panel_items(&PANEL);
#ifdef ESP_PLATFORM
    // the worker: a TLS handshake needs about 6 KB of stack (mbedTLS) under a request of the page; in PSRAM
    if (xTaskCreatePinnedToCoreWithCaps(worker, "ailimits", 16384, NULL, 2, &s_task, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_task = NULL;
        s_task_done = true;
    }
#endif
}

static void al_leave(void)
{
    s_quit = true;
    __sync_synchronize();
#ifdef ESP_PLATFORM
    // a turn of a token that runs now must reach the file: wait for it (an HTTPS call: 15 s at most), and
    // write
    for (int i = 0; i < 2000 && s_tok_busy; i++) {
        save_logins();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
#endif
    save_logins();
    if (s_save_again && !s_save_ready) {  // (the worker turns no token after s_quit: the logins stay as they are)
        s_save_again = false;
        queue_save();
        save_logins();
    }
#ifdef ESP_PLATFORM
    for (int i = 0; i < 300 && !s_task_done; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    // (a task that still waits for a server ends by itself; the system keeps the code of the app until then)
    s_task = NULL;
#endif
    take_pub();
    if (s_live && s_d.seq != s_snap_seq) {
        snap_save();
    }
}

static void al_input(const input_event_t *ev)
{
    s_touch_ms = now_ms();
    if (ev->kind == IN_LONG) {
        s_setup = true;
    } else if (ev->kind == IN_TAP) {
        if (s_setup) {
            if (any_conn()) {
                s_setup = false;
            }
        } else if (s_back >= 0) {
            s_back = -1;
        } else {
            // a tap on a plan at its limit: the chime at its reset on / off
            for (int ac = 0; ac < AL_SRC; ac++) {
                const al_src_t *s = &s_d.s[ac];
                if (!s->conn || !s_box[ac].w || ev->x < s_box[ac].x || ev->x >= s_box[ac].x + s_box[ac].w ||
                    ev->y < s_box[ac].y || ev->y >= s_box[ac].y + s_box[ac].h) {
                    continue;
                }
                if (s->conn == 1 && (limited(s) || (s_alarm >> ac & 1))) {
                    chime_set(ac, !(s_alarm >> ac & 1));
                    sfx_play(SFX_CLICK);
                    return;
                }
            }
            s_tap = true;  // (the worker: a new round now, not two in a minute)
        }
    }
}

static void al_update(int64_t now)
{
    (void)now;
    const int64_t t = now_ms();
    s_upd_ms = t;
#ifndef ESP_PLATFORM
    work_step();  // (the PC: no worker task)
#endif
    take_pub();
    if (s_save_ready && (!s_save_try_ms || t - s_save_try_ms > 2000)) {
        save_logins();
    }
    if (s_live && s_d.seq != s_snap_seq && (!s_snap_ms || t - s_snap_ms > 5 * 60 * 1000)) {
        snap_save();
    }
    if (!any_conn()) {
        s_setup = true;
    }
    alarm_step(t);
#ifdef ESP_PLATFORM
    // the battery: nothing moves here, so with no touch for 3 s the frames come slowly (the countdowns show
    // minutes)
    if (t - s_touch_ms > 3000) {
        vTaskDelay(pdMS_TO_TICKS(140));
    }
#endif
}

static void al_render(int64_t now)
{
    (void)now;
    gfx_fill(C_BG);
    if (s_setup) {
        setup_view();
        return;
    }
    const int64_t ep = epoch_now();
    const al_src_t *show[AL_SRC];
    int n = 0;
    for (int i = 0; i < AL_SRC; i++) {
        if (s_d.s[i].conn) {
            show[n++] = &s_d.s[i];
        }
    }
#if SIDE_BY_SIDE
    const int w = (gfx_w - CARD_GAP * (n + 1)) / (n ? n : 1);
    for (int i = 0; i < n; i++) {
        card(CARD_GAP + i * (w + CARD_GAP), CARD_Y, w, CARD_H, show[i], ep);
    }
#else
    if (gfx_round()) {
        // (the round frame: one card from 92 to 372, two cards from 62 to 380, as wide as the circle allows)
        const int y0 = n == 1 ? RV(92) : RV(62), y1 = n == 1 ? RV(372) : RV(380), g = RV(8);
        const int h = n > 1 ? (y1 - y0 - g) / 2 : y1 - y0;
        const int a = rnd_half(y0), b = rnd_half(y1), hw = (a < b ? a : b) - 6;
        for (int i = 0; i < n; i++) {
            card(gfx_w / 2 - hw, y0 + i * (h + g), 2 * hw, h, show[i], ep);
        }
    } else {
        const int h = n == 1 ? CARD_H * 2 + CARD_GAP : CARD_H;
        for (int i = 0; i < n; i++) {
            card(4, CARD_Y + i * (CARD_H + CARD_GAP), gfx_w - 8, h, show[i], ep);
        }
    }
#endif
    status_line(ep);
    if (s_back >= 0) {  // the plan is back: a banner over the cards (a tap takes it away)
        const int bw = gfx_w * 3 / 4, bh = gfx_h * 11 / 20;
        const int bx = (gfx_w - bw) / 2, by = (gfx_h - bh) / 2;
        ui_rrect(bx - 2, by - 2, bw + 4, bh + 4, 16, accent_of(&s_d.s[s_back]));
        ui_rrect(bx, by, bw, bh, 14, C_CARD);
        char b[48];
        snprintf(b, sizeof b, "%s IS BACK", s_d.s[s_back].title);
        centre_text(&SF_N34, gfx_w / 2, by + bh / 2 + 6, b, bw - 16, C_TXT);
        centre_text(&SF_T13, gfx_w / 2, by + bh - 10, "THE LIMIT IS RESET: BACK TO WORK  -  TAP", bw - 16, C_DIM);
    }
}

static bool al_keep_on(void)
{
    return s_keep_on;
}

// The screen off with a chime that waits: main.c asks this each 0.1 s. Until 30 s before the reset the board
// is in the light sleep of STANDBY (the speaker off, the WiFi saves power, no update(), the worker waits;
// app_standby_hold: no power off); then update() and the sound run until the server says that the plan is
// back, and while the chime plays.
static int64_t alarm_wake_ep(void)
{
    int64_t w = -1;  // -1 = no chime; 0 = now (a reset time that is not known)
    for (int ac = 0; ac < AL_SRC; ac++) {
        if (!(s_alarm >> ac & 1)) {
            continue;
        }
        const al_meter_t *e = s_d.s[ac].conn == 1 ? limit_end(&s_d.s[ac]) : NULL;
        const int64_t at = e && e->resets ? e->resets - 30 : 0;
        if (w < 0 || at < w) {
            w = at;
        }
    }
    return w;
}

static bool al_background(void)
{
    if (s_chime_end && now_ms() < s_chime_end) {
        return true;
    }
    const int64_t w = alarm_wake_ep();
    if (w < 0) {
        return false;
    }
    const int64_t ep = epoch_now();
    return !w || !ep || !s_live || ep >= w;
}

static bool al_awake(void)
{
    return s_setup;
}  // (the QR code stays while the user signs in on the phone)

#include "tficon/tficon.h"
// the menu icon: two gauges of use fill and go back (one for each plan); a spark of AI shines in the middle
static void ai_icon_star(float cx, float cy, float r, uint16_t c)
{
    float v[8] = {cx, cy - r, cx + r * 0.24f, cy, cx, cy + r, cx - r * 0.24f, cy};
    float h[8] = {cx - r, cy, cx, cy - r * 0.24f, cx + r, cy, cx, cy + r * 0.24f};
    tfi_convex(v, 4, c, 256);
    tfi_convex(h, 4, c, 256);
}
static void al_icon(int x, int y, int s)
{
    tfi_begin(x, y, s);
    tfi_store();
    tfi_tile(x, y, s, tfi_hex(0x5b47c8), tfi_hex(0x140b40));
    float u = s / 100.0f, ph = tfi_ph(2);
    float cx = x + 50 * u, cy = y + 50 * u;
    float f1 = 0.2f + 0.65f * (0.5f - 0.5f * fcos(ph * 6.2831853f)),
          f2 = 0.15f + 0.5f * (0.5f - 0.5f * fcos(ph * 6.2831853f + 1.4f));
    tfi_ring(cx, cy, 33 * u, 7 * u, tfi_hex(0x2c2268), 256);
    tfi_ring(cx, cy, 23 * u, 7 * u, tfi_hex(0x2c2268), 256);
    tfi_arc(cx, cy, 33 * u, 7 * u, -1.5708f, -1.5708f + f1 * 6.2831853f, tfi_hex(0xff8a66), 256);
    tfi_arc(cx, cy, 23 * u, 7 * u, -1.5708f, -1.5708f + f2 * 6.2831853f, tfi_hex(0x3de0a8), 256);
    float tw = 0.5f + 0.5f * fsin(ph * 12.566f);
    tfi_glow(cx, cy, 15 * u, tfi_hex(0xfff3c0), 170);
    ai_icon_star(cx, cy, (9 + 2 * tw) * u, rgb(255, 255, 255));
    tfi_end();
}

const app_t app_ai_limits = {
        .name = "AI LIMITS",
        .landscape = true,  // 640 x 172 on the 3.49, 320 x 240 on the other boards
        .enter = al_enter,
        .leave = al_leave,
        .input = al_input,
        .update = al_update,
        .render = al_render,
        .draw_icon = al_icon,
        .awake = al_awake,
        .keep_on = al_keep_on,
        .background = al_background,
        .round = APP_ROUND_HI,  // (the round boards: the cards in the circle)
};
