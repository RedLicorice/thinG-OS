// THE NOTICES ON A ROUND PANEL (notify_round.h).
// The task: the app task (the calls of notify.c). The memory: one copy of the list (PSRAM, made at the first open).
//
// THE LIST: the newest notice first, a round list (libs/clockcore/cclist.h). A tap opens the page of the notice; a
// swipe of a row to the right removes it; a swipe to the left is the way back to the watch face (standby.h). The key at
// the bottom clears the list (a second tap within 3 s).
// THE PAGE OF A NOTICE: the app, the age, the title, the text; the buttons of the notice (the answers of the iPhone:
// ANSWER, DECLINE, CLEAR), or OPEN for a notice of an app of the board; the key at the bottom removes the notice. A
// swipe to the right goes back to the list.
#include "sdkconfig.h"
#if CONFIG_TFN_WATCHFACE
#include "notify_round.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "esp_heap_caps.h"
#include "notify.h"
#include "standby.h"
#include "tfn_util.h"
#include "tfn/theme_text.h"
#include "clockcore/cclist.h"

#define ARM_MS 3000
#define OUT_MS 160  // a removed row goes out to the right

static struct {
    notice_t *rows;
    int n;
    ccl_t list;
    uint32_t page;  // the notice of the page (0 = the list)
    int64_t arm_t;  // CLEAR ALL: the first tap
    int out;        // the row that goes out (-1 = none), since out_t
    int64_t out_t;
    int press;  // the page: the button under the finger (-1 = none)
    int x0, y0;
} s = {.out = -1, .press = -1};

static void (*s_left)(const input_event_t *ev);
void nround_host(void (*left)(const input_event_t *ev))
{
    s_left = left;
}

static int top_y(void)
{
    return gfx_h * 19 / 100;
}
static int bot_y(void)
{
    return gfx_h * 83 / 100;
}
static void rows_load(void)
{
    if (!s.rows) {
        s.rows = heap_caps_calloc(NT_MAX, sizeof *s.rows, MALLOC_CAP_SPIRAM);
    }
    s.n = 0;
    while (s.rows && s.n < NT_MAX && notify_get(s.n, &s.rows[s.n])) {
        s.n++;
    }
    ccl_set_n(&s.list, s.n);
}
static const notice_t *page_notice(void)
{
    for (int i = 0; s.page && i < s.n; i++) {
        if (s.rows[i].id == s.page) {
            return &s.rows[i];
        }
    }
    return NULL;
}

void nround_open(uint32_t id)
{
    s.page = id;
    s.arm_t = 0;
    s.out = s.press = -1;
    rows_load();
    ccl_open(&s.list, s.n, gfx_h * 21 / 100, top_y(), bot_y(), s.n > 1);  // (the first two rows fill the circle)
}

bool nround_back(void)
{
    if (!s.page) {
        return false;
    }
    s.page = 0;
    s.press = -1;
    sfx_ui(SFX_BACK);
    return true;
}

// ---------------------------------------------------------------- the texts
// a notice of the iPhone has the name of its app in the title ("WhatsApp: Anna"): the app and the rest
static void split(const notice_t *n, char *app, int na, const char **title)
{
    const char *sep = !strcmp(n->app, "IPHONE") ? strstr(n->title, ": ") : NULL;
    *title = n->title;
    if (sep) {
        snprintf(app, (size_t)na, "%.*s", (int)(sep - n->title), n->title);
        *title = sep + 2;
    } else if (!strcmp(n->app, "IPHONE")) {  // (the title is the app alone)
        snprintf(app, (size_t)na, "%s", n->title);
        *title = "";
    } else {
        snprintf(app, (size_t)na, "%s", n->app);
    }
}
// the mark of an app: its icon in a disc, or the first letter of its name on its own colour
static void avatar(const notice_t *n, const char *name, int cx, int cy, int r)
{
    const app_t *a = strcmp(n->app, "IPHONE") && strcmp(n->app, NT_SYSTEM) ? app_find(n->app) : NULL;
    if (a && a->draw_icon) {
        const int d = r * 14 / 10;  // (a square icon inside the disc)
        ui_circle(cx, cy, r, theme_role(THEME_R_CARD_HI), 255);
        gfx_clip_box(cx - d / 2, cy - d / 2, cx + d / 2, cy + d / 2);
        a->draw_icon(cx - d / 2, cy - d / 2, d);
        gfx_clip_box_off();
        gfx_clip_reset();
        return;
    }
    char ini[4];
    ui_initial(name, ini);
    ui_circle(cx, cy, r, ui_name_colour(name), 255);
    ui_text_c(r > 26 ? &KF_BIG : &KF_TEXT, cx, cy + (r > 26 ? KF_BIG.asc : KF_TEXT.asc) / 2, ini,
              theme_role(THEME_R_WHITE));
}

// ---------------------------------------------------------------- the list
static void key_geo(int *x, int *y, int *r)
{
    *x = gfx_w / 2;
    *y = gfx_h * 915 / 1000;
    *r = gfx_w * 52 / 1000;
}
// the key at the bottom: a bin
static void key_draw(bool armed)
{
    int x, y, r;
    key_geo(&x, &y, &r);
    theme_glass_box(x - r, y - r, 2 * r, 2 * r, r, THEME_GLASS_KEY);
    const uint16_t c = theme_role(armed ? THEME_R_BAD : THEME_R_TEXT);
    const int u = r / 3;
    ui_rrect(x - u, y - u / 2, 2 * u, 2 * u - 1, 3, c);
    ui_rrect(x - u * 13 / 10, y - u - 1, u * 26 / 10, 3, 1, c);
    ui_rrect(x - u / 2, y - u - 4, u, 3, 1, c);
}
static void row_draw(int i, int64_t now)
{
    const ccl_t *l = &s.list;
    const int y = ccl_row_y(l, i), h = l->rh - 8;
    if (y + h <= l->top || y >= l->bot) {
        return;
    }
    int x, w;
    ccl_row_box(l, y, h, 12, &x, &w);
    if (i == s.out) {
        x += (int)(gfx_w * (now - s.out_t) / OUT_MS);
        if (x >= gfx_w) {
            return;
        }
    }
    const notice_t *n = &s.rows[i];
    char app[NT_TITLE], line[NT_TEXT + 8], age[12];
    const char *title;
    split(n, app, sizeof app, &title);
    theme_glass_box(x, y, w, h, h * 2 / 5, i == ccl_focus(l) ? THEME_GLASS_KEY : THEME_GLASS_CARD);
    const int r = h * 27 / 100, tx = x + 2 * r + h / 3, tw = x + w - h / 4 - tx;
    avatar(n, app, x + h / 5 + r, y + h / 2, r);
    notify_age(n->t, age);
    const int aw = age[0] ? ui_text_w(&KF_LABEL, age) + 8 : 0;
    notify_fit(&KF_LABEL, app, tw - aw, line, sizeof line);
    ui_text(&KF_LABEL, tx, y + h * 29 / 100, line, theme_role(THEME_R_TEXT_2));
    ui_text(&KF_LABEL, tx + tw - aw + 8, y + h * 29 / 100, age, theme_role(THEME_R_TEXT_2));
    notify_fit(&KF_NAME, title[0] ? title : n->text, tw, line, sizeof line);
    ui_text(&KF_NAME, tx, y + h * 57 / 100, line, theme_role(THEME_R_TEXT));
    notify_fit(&KF_LABEL, title[0] ? n->text : "", tw, line, sizeof line);
    ui_text(&KF_LABEL, tx, y + h * 82 / 100, line, theme_role(THEME_R_TEXT_2));
}
static void list_draw(int64_t now)
{
    const uint16_t bg = theme_role(THEME_R_BG);
    ccl_update(&s.list, now);
    if (s.out >= 0 && now - s.out_t >= OUT_MS) {
        const uint32_t id = s.out < s.n ? s.rows[s.out].id : 0;
        s.out = -1;
        notify_remove(id);
        rows_load();
    }
    gfx_fill(bg);
    for (int i = 0; i < s.n; i++) {
        row_draw(i, now);
    }
    // the caps over the list
    gfx_fill_rect(0, 0, gfx_w, s.list.top, bg);
    gfx_fill_rect(0, s.list.bot, gfx_w, gfx_h - s.list.bot, bg);
    const bool armed = now - s.arm_t < ARM_MS && s.arm_t;
    ui_text_c(&KF_NAME, gfx_w / 2, s.list.top - gfx_h * 45 / 1000, armed ? "TAP AGAIN: CLEAR ALL" : "NOTIFICATIONS",
              theme_role(armed ? THEME_R_BAD : THEME_R_GOLD));
    if (s.n) {
        key_draw(armed);
    } else {
        ui_text_c(&KF_TEXT, gfx_w / 2, gfx_h / 2, "NOTHING NEW", theme_role(THEME_R_TEXT_2));
    }
}
static void list_tap(int64_t now)
{
    int x, y, r;
    key_geo(&x, &y, &r);
    if (s.n && rl_hit(s.list.tap_x, s.list.tap_y, x, y, r + 6)) {
        if (s.arm_t && now - s.arm_t < ARM_MS) {
            s.arm_t = 0;
            notify_clear();
            rows_load();
            sfx_ui(SFX_BACK);
        } else {
            s.arm_t = now;
            sfx_ui(SFX_CLICK);
        }
    } else if (s.list.tap_row >= 0) {
        s.page = s.rows[s.list.tap_row].id;
        s.press = -1;
        sfx_ui(SFX_CLICK);
    }
}
static void list_input(const input_event_t *ev)
{
    const int row = ccl_row_at(&s.list, s.list.y0);
    const int r = ccl_input(&s.list, ev);
    if (ev->kind == IN_MOVE && s.list.side && ev->x < s.list.x0) {
        s.list.touch = s.list.side = false;
        if (s_left) {
            s_left(ev);
        } else if (!standby_grab(false, ev)) {
            notify_center_close();  // (the notices over an app: the app again)
        }
    } else if (r == CCL_SWIPE_R && row >= 0 && s.out < 0) {
        s.out = row;
        s.out_t = tfn_now_ms();
        sfx_ui(SFX_BACK);
    } else if (r == CCL_TAP) {
        list_tap(tfn_now_ms());
    }
}

// ---------------------------------------------------------------- the page of a notice
// the app that OPEN opens (NULL = none: a notice of the phone or of the system)
static const app_t *page_app(const notice_t *n)
{
    return strcmp(n->app, "IPHONE") && strcmp(n->app, NT_SYSTEM) ? app_find(n->app) : NULL;
}
static int page_buttons(const notice_t *n, const char *label[NT_NACT])
{
    int k = 0;
    while (k < NT_NACT && n->act[k][0]) {
        label[k] = n->act[k];
        k++;
    }
    if (!k && page_app(n)) {
        label[k++] = "OPEN";
    }
    return k;
}
// the button i of n: side by side in the lower part of the circle
static void btn_geo(int i, int n, int *x, int *y, int *w, int *h)
{
    const int gap = gfx_w * 2 / 100;
    *h = gfx_h * 12 / 100;
    *y = gfx_h * 71 / 100;
    int hw = rl_half(*y + *h * 7 / 10, 14);
    hw = n == 1 && hw > gfx_w / 5 ? gfx_w / 5 : hw;
    *w = (2 * hw - gap * (n - 1)) / n;
    *x = gfx_w / 2 - hw + i * (*w + gap);
}
static int page_hit(const notice_t *n, int px, int py)  // a button, 100 = the key at the bottom, -1 = nothing
{
    const char *label[NT_NACT];
    const int k = page_buttons(n, label);
    for (int i = 0; i < k; i++) {
        int x, y, w, h;
        btn_geo(i, k, &x, &y, &w, &h);
        if (ui_hit(px, py, x, y, w, h, 4)) {
            return i;
        }
    }
    int x, y, r;
    key_geo(&x, &y, &r);
    return rl_hit(px, py, x, y, r + 6) ? 100 : -1;
}
static void page_draw(const notice_t *n)
{
    const int cx = gfx_w / 2;
    gfx_fill(theme_role(THEME_R_BG));
    char app[NT_TITLE], age[12], line[NT_TITLE + 16];
    const char *title, *label[NT_NACT];
    split(n, app, sizeof app, &title);
    avatar(n, app, cx, gfx_h * 11 / 100, gfx_w * 7 / 100);
    notify_age(n->t, age);
    snprintf(line, sizeof line, age[0] ? "%s   %s" : "%s", app, age);
    ui_text_c(&KF_LABEL, cx, gfx_h * 235 / 1000, line, theme_role(THEME_R_TEXT_2));
    const int k = page_buttons(n, label), end = gfx_h * (k ? 69 : 82) / 100;
    int y = gfx_h * 30 / 100;
    if (title[0]) {
        y = rl_para(theme_kf_text(&KF_TEXT, title), title, y, KF_TEXT.line + 1, 26, y + KF_TEXT.line + 2,
                    theme_role(THEME_R_TEXT));
        y += 4;
    }
    rl_para(theme_kf_text(&KF_NAME, n->text), n->text, y, KF_NAME.line + 1, 26, end,
            theme_role(title[0] ? THEME_R_TEXT_2 : THEME_R_TEXT));
    for (int i = 0; i < k; i++) {
        int x, by, w, h;
        btn_geo(i, k, &x, &by, &w, &h);
        theme_glass_box(x, by, w, h, h / 2,
                        s.press == i ? THEME_GLASS_PRESS
                        : i == 0     ? THEME_GLASS_GOLD
                                     : THEME_GLASS_KEY);
        notify_fit(&KF_NAME, label[i], w - 16, line, sizeof line);
        ui_text_c(&KF_NAME, x + w / 2, by + h / 2 + KF_NAME.asc / 2, line, theme_role(THEME_R_WHITE));
    }
    key_draw(false);
}
static void page_act(const notice_t *n, int b)
{
    if (b == 100) {
        notify_remove(n->id);
        sfx_ui(SFX_BACK);
    } else if (n->act[0][0]) {
        notify_answer(n, b);
        notify_remove(n->id);
        sfx_ui(SFX_COIN);
    } else {
        const app_t *a = page_app(n);
        char link[NT_LINK];
        snprintf(link, sizeof link, "%s", n->link);
        notify_remove(n->id);
        sfx_ui(SFX_CLICK);
        notify_center_close();
        app_open_arg(a, link);
        return;
    }
    s.page = 0;
    rows_load();
}
static void page_input(const notice_t *n, const input_event_t *ev)
{
    switch (ev->kind) {
    case IN_DOWN:
        s.x0 = ev->x;
        s.y0 = ev->y;
        s.press = page_hit(n, ev->x, ev->y);
        break;
    case IN_UP:
        s.press = -1;
        if (ev->x - s.x0 > gfx_w / 6 && abs(ev->y - s.y0) < ev->x - s.x0) {
            nround_back();
        }
        break;
    case IN_TAP: {
        const int b = page_hit(n, ev->x, ev->y);
        if (b >= 0) {
            page_act(n, b);
        }
        break;
    }
    default:
        break;
    }
}

void nround_input(const input_event_t *ev)
{
    const notice_t *n = page_notice();
    if (n) {
        page_input(n, ev);
    } else {
        list_input(ev);
    }
}

void nround_draw(int64_t now)
{
    if (s.out < 0) {
        rows_load();  // (a new notice comes into the list; while a row goes out, the list stays)
    }
    const notice_t *n = page_notice();
    if (n) {
        page_draw(n);
    } else {
        s.page = 0;  // (the phone took the notice back)
        list_draw(now);
    }
}
#endif
