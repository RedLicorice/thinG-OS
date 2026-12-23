// SETTINGS > NOTIFICATIONS (notify_page.h): the switches of the notices. A list in the shared momentum scroll
// (libs/kscroll); each switch is a pill that a tap moves to its next value (36 px high: 4.6 mm or more on each board).
#include "notify_page.h"
#include "tfn/theme.h"
#include "tfn/theme_text.h"  // (AMOLED NERO: the text in Lato)
#include <stdio.h>
#include <string.h>
#include "alarm.h"
#include "audio.h"
#include "board.h"
#include "gfx.h"
#include "notify.h"
#include "tfn_speech.h"
#include "watch.h"
#include "../libs/kscroll/kscroll.h"
#include "set_round.h"

// THE ROUND FRAME (gfx_round()): the title on the top cap, the rows in the middle box (the name, then the pills under
// it), BACK on the bottom cap.
#if BOARD_ROUND
#define NP_RND gfx_round()
#else
#define NP_RND false
#endif
#define BACK_W   56
#define PILL_H   (NP_RND ? RS(42) : 36)
#define NAPPS    (NT_MAX)
#define ROW_NAME 64  // the name of a row (a bundle id: NF_ID)

enum {
    RW_ALL,
    RW_DND,
#if CONFIG_TFN_NOTIFY_FILTER
    RW_FROM,  // the DO NOT DISTURB window: its start, then its end (the time, -15 MIN, +15 MIN)
    RW_TO,
#endif
    RW_GAME,
    RW_BG,
#if BOARD_TTS
    RW_READ,   // READ NOTICES ALOUD (tfn_speech.h: the app VOICE)
    RW_ALARM,  // SPEAK AT AN ALARM (alarm.c: the time, the label and the weather)
#endif
    RW_APP
};
static char s_apps[NAPPS][NT_NAME];
// the rows of the background services (watch.h): after the rows of the board, before the apps
static int s_svc[WATCH_SVC_MAX], s_nsvc;
static char s_svcn[WATCH_SVC_MAX][NT_NAME + 12];
#define APP0 (RW_APP + s_nsvc)
static int s_napps, s_y0, s_x0, s_press = -1;
static bool s_drag, s_back;
static kscroll_t s_ks;
#if CONFIG_TFN_NOTIFY_FILTER
// IPHONE APPS: a head row (why the list is empty), then a row for each app of the phone (notify_filter_core.h)
static nf_app_t s_ph[NF_MAX];
static int s_nph, s_arm = -1;    // s_arm: the app whose REMOVE got its first tap
static int64_t s_ph_t, s_arm_t;  // the last look at the list; the first tap
#define PH_HEAD (APP0 + s_napps)
#define PH0     (PH_HEAD + 1)
#define ARM_MS  3000
#endif

static bool wide(void)
{
    return gfx_w >= 480;
}
static int row_h(void)
{
#if BOARD_ROUND
    if (NP_RND) {
        return RS(94);
    }
#endif
    return wide() ? 48 : 70;
}
static int head_h(void)
{
#if BOARD_ROUND
    if (NP_RND) {
        return RB_Y;
    }
#endif
    return 30;
}
// the height of the list on the screen
static int list_h(void)
{
#if BOARD_ROUND
    if (NP_RND) {
        return RB_B - RB_Y;
    }
#endif
    return gfx_h - head_h();
}
static int nrows(void)
{
#if CONFIG_TFN_NOTIFY_FILTER
    return PH0 + s_nph;
#else
    return APP0 + s_napps;
#endif
}

#if CONFIG_TFN_NOTIFY_FILTER
// The list of the phone while the page shows: a new app comes at the end, so no row moves under a finger; an app that
// the web took out goes, and each filter is the one of the board.
static void phone_sync(void)
{
    static nf_app_t now[NF_MAX];
    const int n = notify_phone_apps(now);
    int k = 0;
    for (int i = 0; i < s_nph; i++) {
        for (int j = 0; j < n; j++) {
            if (now[j].id[0] && !strcmp(now[j].id, s_ph[i].id)) {
                s_ph[k++] = now[j];
                now[j].id[0] = 0;
                break;
            }
        }
    }
    for (int j = 0; j < n; j++) {
        if (now[j].id[0]) {
            s_ph[k++] = now[j];
        }
    }
    if (k != s_nph) {
        s_arm = -1;
    }
    s_nph = k;
}
#endif

void notify_page_open(void)
{
#if CONFIG_TFN_NOTIFY_FILTER
    s_nph = 0;
    s_arm = -1;
    phone_sync();
#endif
    s_napps = notify_apps(s_apps, NAPPS);
    bool sys = false;
    for (int i = 0; i < s_napps; i++) {
        sys |= !strcmp(s_apps[i], NT_SYSTEM);
    }
    if (!sys && s_napps < NAPPS) {
        snprintf(s_apps[s_napps++], NT_NAME, "%s", NT_SYSTEM);  // (the firmware updates)
    }
    s_nsvc = 0;
    for (int i = 0; i < WATCH_SVC_MAX; i++) {
        if (watch_svc_tab[i].on) {
            snprintf(s_svcn[s_nsvc], sizeof s_svcn[0], "%.20s SERVICE", watch_svc_tab[i].name);
            s_svc[s_nsvc++] = i;
        }
    }
    ks_init(&s_ks, (float)list_h(), 0);
    s_press = -1;
    s_drag = s_back = false;
}

// a row of the DO NOT DISTURB window (three pills, as the row of an app)
static bool win_row(int r)
{
#if CONFIG_TFN_NOTIFY_FILTER
    return r == RW_FROM || r == RW_TO;
#else
    (void)r;
    return false;
#endif
}

// the pills of a row: k = 0 .. 2; x, w of the pill; the row top y (on the screen)
static int pills(int r, int k, int *x, int *w)
{
#if CONFIG_TFN_NOTIFY_FILTER
    if (r == PH_HEAD) {
        return 0;
    }
    if (r > PH_HEAD) {  // (an app of the phone: its filter, REMOVE)
        const int g = NP_RND ? RS(8) : 8, x0 = NP_RND ? RB_X : BACK_W + 8, all = NP_RND ? RB_W : gfx_w - BACK_W - 16;
        *w = NP_RND || !wide() ? (all - g) / 2 : 150;
        *x = NP_RND || !wide() ? x0 + k * (*w + g) : x0 + all - (2 - k) * *w - (1 - k) * g;
        return 2;
    }
#endif
#if BOARD_ROUND
    if (NP_RND) {
        // (the round frame: one pill at the right, or three across the middle box)
        if (r < APP0 && !win_row(r)) {
            *w = k ? 0 : RS(180);
            *x = RB_X + RB_W - RS(180);
            return 1;
        }
        const int W[3] = {RS(138), RS(106), RS(106)};
        int xx = RB_X;
        for (int i = 0; i < k; i++) {
            xx += W[i] + RS(8);
        }
        *x = xx;
        *w = W[k];
        return 3;
    }
#endif
    const int x0 = BACK_W + 8, x1 = gfx_w - 8;
    if (r < APP0 && !win_row(r)) {
        if (k) {
            return 0;
        }
        *w = wide() ? 200 : 128;  // (the 320 x 240 frame: the name at its left needs 110 px: NOTIFICATIONS)
        *x = x1 - *w;
        return 1;
    }
    if (wide()) {
        static const int W[3] = {140, 110, 110};
        int xx = x1 - (W[0] + W[1] + W[2] + 16);
        for (int i = 0; i < k; i++) {
            xx += W[i] + 8;
        }
        *x = xx;
        *w = W[k];
    } else {
        static const int W[3] = {104, 72, 72};
        int xx = x0;
        for (int i = 0; i < k; i++) {
            xx += W[i] + 6;
        }
        *x = xx;
        *w = W[k];
    }
    return 3;
}
static int pill_y(int top)
{
    if (NP_RND) {
        return top + RS(38);
    }
    return wide() ? top + (row_h() - PILL_H) / 2 : top + 28;
}

static void value(int r, int k, char *b, int n, bool *on)
{
    *on = true;
    if (r == RW_ALL) {
        *on = notify_all_on();
        snprintf(b, n, "%s", *on ? "ON" : "OFF");
        return;
    }
#if CONFIG_TFN_NOTIFY_FILTER
    if (r == RW_DND || win_row(r)) {
        nf_dnd_t w;
        notify_dnd_get(&w);
        *on = w.on;
        const int m = r == RW_FROM ? w.from : w.to;
        if (r == RW_DND) {
            snprintf(b, n, "%s", w.on ? "ON" : "OFF");
        } else if (k == 0) {
            snprintf(b, n, "%02d:%02d", m / 60, m % 60);
        } else {
            *on = false;
            snprintf(b, n, "%s", k == 1 ? "-15 MIN" : "+15 MIN");
        }
        return;
    }
#else
    if (r == RW_DND) {
        static const char *const D[3] = {"23:00 - 07:00", "22:00 - 08:00", "OFF"};
        int d = notify_dnd();
        *on = d != 2;
        snprintf(b, n, "%s", D[d]);
        return;
    }
#endif
    if (r == RW_GAME) {
        *on = notify_in_games();
        snprintf(b, n, "%s", *on ? "A BANNER" : "NO BANNER");
        return;
    }
#if BOARD_TTS
    if (r == RW_READ) {
        *on = speech_notices_on() && speech_ready();
        snprintf(b, n, "%s", !speech_ready() ? "GET THE APP VOICE" : *on ? "ON" : "OFF");
        return;
    }
    if (r == RW_ALARM) {
        *on = alarm_voice_on() && speech_ready();
        snprintf(b, n, "%s", !speech_ready() ? "GET THE APP VOICE" : *on ? "ON" : "OFF");
        return;
    }
#endif
    if (r == RW_BG) {  // the background checks of the apps (watch.h)
        int e = watch_every();
        *on = e != 0;
        if (e) {
            snprintf(b, n, "EVERY %d MIN", e);
        } else {
            snprintf(b, n, "OFF");
        }
        return;
    }
    if (r < APP0) {  // (a background service: RUNS / STOPPED / OFF after a fault)
        const watch_svc_t *S = &watch_svc_tab[s_svc[r - RW_APP]];
        *on = S->on && !S->user_off && S->tick;
        snprintf(b, n, "%s", S->user_off ? "STOPPED" : S->tick ? "RUNS" : "OFF: A FAULT");
        return;
    }
    static const char *const M[3] = {"ON", "LIST ONLY", "OFF"};
#if CONFIG_TFN_NOTIFY_FILTER
    if (r >= PH0) {
        const int i = r - PH0;
        *on = k ? s_arm == i : s_ph[i].f == NF_ON;
        snprintf(b, n, "%s", !k ? M[s_ph[i].f] : *on ? "TAP AGAIN" : "REMOVE");
        return;
    }
#endif
    const char *a = s_apps[r - APP0];
    if (k == 0) {
        int m = notify_mode(a);
        *on = m == NM_ON;
        snprintf(b, n, "%s", M[m]);
    } else if (k == 1) {
        *on = notify_wake(a);
        snprintf(b, n, "%s", *on ? "WAKE: YES" : "WAKE: NO");
    } else {
        *on = notify_sound(a);
        snprintf(b, n, "%s", *on ? "SOUND: ON" : "SOUND: OFF");
    }
}

// the head row IPHONE APPS, and the line under its name
static bool is_head(int r)
{
#if CONFIG_TFN_NOTIFY_FILTER
    return r == PH_HEAD;
#else
    (void)r;
    return false;
#endif
}
#if CONFIG_TFN_NOTIFY_FILTER
#define HEAD_LINE (s_nph ? "A NEW APP COMES WITH ITS FIRST NOTICE" : "NONE YET: AN APP COMES WITH ITS FIRST NOTICE")
#else
#define HEAD_LINE ""
#endif
static void row_name(int r, char *b, int n)
{
#if CONFIG_TFN_NOTIFY_FILTER
    if (r >= PH0) {
        const nf_app_t *a = &s_ph[r - PH0];
        snprintf(b, n, "%s", a->name[0] ? a->name : a->id);
        return;
    }
#endif
    snprintf(b, n, "%s",
             r == RW_ALL   ? "ALL NOTIFICATIONS"
             : r == RW_DND ? "DO NOT DISTURB"
#if CONFIG_TFN_NOTIFY_FILTER
             : r == RW_FROM ? "QUIET FROM"
             : r == RW_TO   ? "QUIET UNTIL"
             : r == PH_HEAD ? "IPHONE APPS"
#endif
             : r == RW_GAME ? "IN GAMES"
             : r == RW_BG   ? "BACKGROUND CHECKS"
#if BOARD_TTS
             : r == RW_READ  ? "READ NOTICES ALOUD"
             : r == RW_ALARM ? "SPEAK AT AN ALARM"
#endif
             : r < APP0                             ? s_svcn[r - RW_APP]
             : !strcmp(s_apps[r - APP0], NT_SYSTEM) ? "SYSTEM (UPDATES)"
                                                    : s_apps[r - APP0]);
}

#if CONFIG_TFN_NOTIFY_FILTER
static void phone_toggle(int i, int k, int64_t now)
{
    if (!k) {
        s_ph[i].f = (uint8_t)((s_ph[i].f + 1) % (NF_OFF + 1));
        notify_app_set(s_ph[i].id, s_ph[i].f);
    } else if (s_arm == i) {
        notify_app_remove(s_ph[i].id);
        s_arm = -1;
        phone_sync();
        return;
    }
    s_arm = k ? i : -1;
    s_arm_t = now;
}
#endif
static void toggle(int r, int k, int64_t now)
{
    (void)now;
    if (r == RW_ALL) {
        notify_set_all(!notify_all_on());
#if CONFIG_TFN_NOTIFY_FILTER
    } else if (r >= PH0) {
        phone_toggle(r - PH0, k, now);
    } else if (r == RW_DND || win_row(r)) {
        // ON / OFF; the time: + 1 hour; -15 MIN, +15 MIN (around midnight)
        nf_dnd_t w;
        notify_dnd_get(&w);
        int *m = r == RW_FROM ? &w.from : &w.to;
        if (r == RW_DND) {
            w.on = !w.on;
        } else {
            *m = (*m + (k == 0 ? 60 : k == 1 ? -15 : 15) + NF_DAY) % NF_DAY;
        }
        notify_dnd_set(&w);
#else
    } else if (r == RW_DND) {
        notify_set_dnd((notify_dnd() + 1) % 3);
#endif
    } else if (r == RW_GAME) {
        notify_set_in_games(!notify_in_games());
#if BOARD_TTS
    } else if (r == RW_READ) {
        speech_set_notices(!speech_notices_on());
    } else if (r == RW_ALARM) {
        alarm_voice_set(!alarm_voice_on());
#endif
    } else if (r == RW_BG) {
        int e = watch_every();
        watch_set_every(e == 5 ? 10 : e == 10 ? 15 : e == 15 ? 30 : e == 30 ? 0 : 5);
    } else if (r < APP0) {
        const watch_svc_t *S = &watch_svc_tab[s_svc[r - RW_APP]];
        watch_svc_user_set(s_svc[r - RW_APP], S->user_off);
    } else {
        const char *a = s_apps[r - APP0];
        if (k == 0) {
            notify_set_mode(a, (notify_mode(a) + 1) % 3);
        } else if (k == 1) {
            notify_set_wake(a, !notify_wake(a));
        } else {
            notify_set_sound(a, !notify_sound(a));
        }
    }
    sfx_ui(SFX_CLICK);
}

// the pill under (x, y): r * 4 + k, or -1
static int hit(int x, int y)
{
    if (y < head_h() || (NP_RND && y >= head_h() + list_h())) {
        return -1;
    }
    const int sc = ks_ipos(&s_ks);
    for (int r = 0; r < nrows(); r++) {
        const int top = head_h() + r * row_h() - sc, py = pill_y(top);
        for (int k = 0; k < 3; k++) {
            int px, pw;
            if (k >= pills(r, k, &px, &pw)) {
                break;
            }
            if (x >= px - 4 && x < px + pw + 4 && y >= py - 6 && y < py + PILL_H + 6) {
                return r * 4 + k;
            }
        }
    }
    return -1;
}

void notify_page_update(int64_t now)
{
#if CONFIG_TFN_NOTIFY_FILTER
    if (s_arm >= 0 && now - s_arm_t > ARM_MS) {
        s_arm = -1;
    }
    if (now - s_ph_t > 1000 && s_press < 0) {
        s_ph_t = now;
        phone_sync();
    }
#endif
    ks_set_max(&s_ks, (float)(nrows() * row_h() - list_h() + 6));
    ks_update(&s_ks, now);
}

bool notify_page_input(const input_event_t *ev, int64_t now)
{
    switch (ev->kind) {
    case IN_DOWN:
        s_x0 = ev->x;
        s_y0 = ev->y;
        s_drag = false;
#if BOARD_ROUND
        s_back = NP_RND ? rr_back_at(ev->x, ev->y) : ev->x < BACK_W;
#else
        s_back = ev->x < BACK_W;
#endif
        if (!s_back && ks_down(&s_ks, (float)ev->y, ev->t_ms)) {
            s_press = -1;
        } else {
            s_press = s_back ? -1 : hit(ev->x, ev->y);
        }
        break;
    case IN_MOVE:
        if (!s_back && ks_move(&s_ks, (float)ev->y, ev->t_ms)) {
            s_drag = true;
            s_press = -1;
            input_tap_cancel();
        }
        break;
    case IN_UP:
        if (!s_back) {
            ks_up(&s_ks, ev->t_ms);
        }
        break;
    case IN_TAP:
#if BOARD_ROUND
        if (s_back && (NP_RND ? rr_back_at(ev->x, ev->y) : ev->x < BACK_W)) {
#else
        if (s_back && ev->x < BACK_W) {
#endif
            sfx_ui(SFX_BACK);
            return true;
        }
        if (s_back || !ks_tap_ok(&s_ks)) {
            break;
        }
        if (s_press >= 0 && hit(ev->x, ev->y) == s_press) {
            toggle(s_press / 4, s_press % 4, now);
        }
        s_press = -1;
        break;
    default:
        break;
    }
    return false;
}

#if BOARD_ROUND
// the round frame: the rows (the name, the pills under it) between the caps, then the caps
static void render_round(void)
{
    gfx_fill(THEME_NOTE_PAGE_BG);
    const int sc = ks_ipos(&s_ks), rh = row_h(), y0 = head_h(), y1 = y0 + list_h();
    for (int r = 0; r < nrows(); r++) {
        const int top = y0 + r * rh - sc;
        if (top + rh < y0 || top > y1) {
            continue;
        }
        char name[ROW_NAME];
        row_name(r, name, sizeof name);
        const bool head = is_head(r);
        if (!head) {
            ui_rrect(RB_X - RS(6), top + 2, RB_W + RS(12), rh - 6, RS(12), THEME_NOTE_PAGE_LINE);
        }
        char line[ROW_NAME + 4];
        const kfont_t *f = rr_fit(&KF_TEXT, name, RB_W - RS(10));
        notify_fit(f, name, RB_W - RS(10), line, sizeof line);
        ui_text(f, RB_X + RS(4), top + RS(28), line, head ? THEME_NOTE_PAGE_TITLE : THEME_NOTE_PAGE_TEXT);
        if (head) {
            ui_text(&KF_LABEL, RB_X + RS(4), top + RS(58), HEAD_LINE, THEME_NOTE_PAGE_PILL_TEXT);
        }
        for (int k = 0; k < 3; k++) {
            int px, pw;
            if (k >= pills(r, k, &px, &pw)) {
                break;
            }
            char b[24];
            bool on;
            value(r, k, b, sizeof b, &on);
            const bool down = s_press == r * 4 + k;
            rr_btn(px, pill_y(top), pw, PILL_H, b,
                   down ? THEME_NOTE_PAGE_PILL_DOWN
                   : on ? THEME_NOTE_PAGE_PILL_ON
                        : THEME_NOTE_PAGE_PILL,
                   on ? THEME_NOTE_PAGE_PILL_TEXT_ON : THEME_NOTE_PAGE_PILL_TEXT);
        }
    }
    int at, sz, al;
    if (ks_bar(&s_ks, list_h() - 8, &at, &sz, &al) && al > 64) {
        ui_rrect(RB_X + RB_W + RS(10), y0 + 4 + at, 4, sz, 2, THEME_NOTE_PAGE_SCROLL);
    }
    gfx_fill_rect(0, 0, gfx_w, y0, THEME_NOTE_PAGE_BG);
    gfx_fill_rect(0, y1, gfx_w, gfx_h - y1, THEME_NOTE_PAGE_BG);
    rr_head("NOTIFICATIONS", "", THEME_NOTE_PAGE_TITLE, THEME_NOTE_PAGE_TEXT);
    rr_back("< BACK", false, THEME_NOTE_PAGE_BACK, THEME_NOTE_PAGE_BACK, THEME_NOTE_PAGE_BACK_TEXT,
            THEME_NOTE_PAGE_BACK_TEXT);
}
#endif

void notify_page_render(int64_t now)
{
    (void)now;
#if BOARD_ROUND
    if (NP_RND) {
        render_round();
        return;
    }
#endif
    gfx_fill(THEME_NOTE_PAGE_BG);
    const int sc = ks_ipos(&s_ks), rh = row_h();
    for (int r = 0; r < nrows(); r++) {
        const int top = head_h() + r * rh - sc;
        if (top + rh < head_h() || top > gfx_h) {
            continue;
        }
        if (r == APP0) {
            gfx_fill_rect(BACK_W + 8, top - 1, gfx_w - BACK_W - 16, 1, THEME_NOTE_PAGE_LINE);
        }
        char name[ROW_NAME];
        row_name(r, name, sizeof name);
        const int ty = wide() || (r < APP0 && !win_row(r)) ? top + (rh - 14) / 2 : top + 8;
        int nx, nw;
        if (r < APP0 && pills(r, 0, &nx, &nw) > 0) {
            // (the name and the pill on one line: the name in the room at the left of the pill)
            set_name_fit(BACK_W + 10, ty, nx - 8 - (BACK_W + 10), name, THEME_NOTE_PAGE_TEXT);
        } else {
            set_name_fit(BACK_W + 10, ty, gfx_w - BACK_W - 20, name,
                         is_head(r) ? THEME_NOTE_PAGE_TITLE : THEME_NOTE_PAGE_TEXT);
            if (is_head(r)) {
                gfx_text(BACK_W + 10, ty + 20, HEAD_LINE, 1, THEME_NOTE_PAGE_PILL_TEXT);
            }
        }
        for (int k = 0; k < 3; k++) {
            int px, pw;
            if (k >= pills(r, k, &px, &pw)) {
                break;
            }
            char b[24];
            bool on;
            value(r, k, b, sizeof b, &on);
            const int py = pill_y(top);
            const bool down = s_press == r * 4 + k;
            const uint16_t fill = down ? THEME_NOTE_PAGE_PILL_DOWN
                                  : on ? THEME_NOTE_PAGE_PILL_ON
                                       : THEME_NOTE_PAGE_PILL;
            gfx_fill_rect(px, py, pw, PILL_H, fill);
            gfx_fill_rect(px, py, pw, 1, THEME_NOTE_PAGE_PILL_EDGE);
            gfx_fill_rect(px, py + PILL_H - 1, pw, 1, THEME_NOTE_PAGE_PILL_EDGE);
            gfx_text_center_in(px, pw, py + PILL_H / 2 - 4, b, 1,
                               on ? THEME_NOTE_PAGE_PILL_TEXT_ON : THEME_NOTE_PAGE_PILL_TEXT);
        }
    }
    int at, sz, al;
    if (ks_bar(&s_ks, list_h() - 8, &at, &sz, &al) && al > 64) {
        gfx_fill_rect(gfx_w - 4, head_h() + 4 + at, 2, sz, THEME_NOTE_PAGE_SCROLL);
    }
    // the head and BACK over the list
    gfx_fill_rect(BACK_W, 0, gfx_w - BACK_W, head_h(), THEME_NOTE_PAGE_BG);
    gfx_text(BACK_W + 8, 8, "NOTIFICATIONS", 2, THEME_NOTE_PAGE_TITLE);
    gfx_fill_rect(0, 0, BACK_W, gfx_h, THEME_NOTE_PAGE_BACK);
    gfx_text_center_in(0, BACK_W, gfx_h / 2 - 4, "BACK", 1, THEME_NOTE_PAGE_BACK_TEXT);
}
