// SETUP > CLOCK: the clock of the board. The rows (the list of app_settings.c draws them with the texts of
// set_clock_row()): TIME and DATE (now, and SET: a page with keys up and down), TIME ZONE (a page with the cities of
// libs/clockcore: the same list as the CLOCK app), AUTO DST, 24-HOUR, WATCH FACE (a round panel: the face of CLOCK).
// THE ONE SOURCE OF TRUTH: the home city ("ck_home") and AUTO DST ("tz_dst") give the system zone (alarm_tz_set; see
// libs/clockcore/clockcore.h); the CLOCK app reads and writes the same values. SET TIME and SET DATE set the system
// clock and the clock chip (clock_set_time of alarm.h); the time of the network replaces them when the board is online.
// The task: the app task of SETUP. The memory: the statics of this file (no heap).
#include "app_settings_priv.h"
#include <time.h>
#include "alarm.h"
#include "theme.h"
#include "tz.h"
#include "clockcore/tzpick.h"

static tzp_t s_zone;  // PAGE_CZONE: the list of the cities
static bool s_date;   // PAGE_CSET: false = the time (hour, minute), true = the date (day, month, year)
static int s_v[3];    // PAGE_CSET: the values
static int s_sx0;     // PAGE_CSET: the x of the touch (a swipe to the right is BACK)
static int s_press;   // PAGE_CSET: the key under the finger (-1 = none)

static const char *const MON3[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
static const char *const DAY3[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

// the local time now (the system zone)
static void local_now(tz_tm_t *m)
{
    char z[64];
    alarm_tz_get(z, sizeof z);
    tz_rule_t r;
    const int64_t u = (int64_t)time(NULL);
    tz_split(u + (tz_parse(z, &r) ? tz_offset(&r, u, NULL) : 0), m);
}

// 24-HOUR: the bit 0 of "ck_opts" of CLOCK (STANDBY reads it too); bit 7 = saved (the other bits: the defaults of CLOCK,
// SECONDS and SCREEN ALWAYS ON)
static bool h24(void)
{
    const uint32_t o = store_get("ck_opts", 0);
    return !(o & 0x80) || (o & 1);
}
static void h24_set(bool on)
{
    uint32_t o = store_get("ck_opts", 0);
    o = o & 0x80 ? o : 0x80 | 2 | 8 | 1;
    store_set("ck_opts", on ? o | 1 : o & ~1u);
}

bool set_clock_row(int r, const char **name, char *l1, char *l2, int n, const char **btn, bool *on)
{
    tz_tm_t m;
    local_now(&m);
    const bool ok = clock_time_ok();
    *btn = NULL;
    *on = false;
    l1[0] = l2[0] = 0;
    switch (r) {
    case R_CTIME:
        *name = "TIME";
        if (ok && h24()) {
            snprintf(l1, (size_t)n, "%02d:%02d:%02d", m.h, m.mi, m.s);
        } else if (ok) {
            snprintf(l1, (size_t)n, "%d:%02d:%02d %s", m.h % 12 ? m.h % 12 : 12, m.mi, m.s, m.h < 12 ? "AM" : "PM");
        } else {
            snprintf(l1, (size_t)n, "NOT SET");
        }
        snprintf(l2, (size_t)n, "%s",
                 clock_source() == 2 ? "FROM THE NETWORK"
                 : ok                ? "SET ON THE BOARD"
                                     : "NO NETWORK");
        *btn = "SET";
        return true;
    case R_CDATE:
        *name = "DATE";
        if (ok) {
            snprintf(l1, (size_t)n, "%s %d %s %d", DAY3[m.wd % 7], m.d, MON3[(m.mo + 11) % 12], m.y);
        } else {
            snprintf(l1, (size_t)n, "NOT SET");
        }
        snprintf(l2, (size_t)n, "NETWORK TIME WINS");
        *btn = "SET";
        return true;
    case R_CZONE: {
        const int c = ccz_home();
        char z[64], u[16];
        alarm_tz_get(z, sizeof z);
        ccz_utc_text(z, (int64_t)time(NULL), u, sizeof u);
        *name = "TIME ZONE";
        snprintf(l1, (size_t)n, "%s", CITIES[c].name[0]);
        snprintf(l2, (size_t)n, "%s", u);
        *btn = "CHANGE";
        return true;
    }
    case R_CDST: {
        const bool has = ccz_has_dst(CITIES[ccz_home()].tz);
        *name = "AUTO DST";
        *on = ccz_dst();
        snprintf(l1, (size_t)n, "%s", !has ? "NO SUMMER TIME" : *on ? "SUMMER TIME BY" : "STANDARD TIME");
        snprintf(l2, (size_t)n, "%s", !has ? "IN THIS ZONE" : *on ? "THE ZONE RULES" : "ALL YEAR");
        return true;
    }
    case R_CH24:
        *name = "24-HOUR";
        *on = h24();
        snprintf(l1, (size_t)n, "%s", *on ? "14:05" : "2:05 PM");
        snprintf(l2, (size_t)n, "CLOCK, STANDBY");
        return true;
    case R_CFACE: {
        const uint32_t v = ccf_migrate(store_get("ck_face", 0), store_get("clock_face", 0xFF));
        *name = "WATCH FACE";
#if CONFIG_TFN_WATCHFACE
        snprintf(l1, (size_t)n, "THE HOME SCREEN");
        snprintf(l2, (size_t)n, "HOLD IT: EDIT");
#else
        snprintf(l1, (size_t)n, "OF THE CLOCK APP");
        snprintf(l2, (size_t)n, "LONG PRESS: DIGITAL");
#endif
        *btn = ccf_name(v);
        return true;
    }
    default:
        return false;
    }
}

// ---------------------------------------------------------------- the pages
void set_czone_open(void)
{
    tzp_open(&s_zone, ccz_home(), false);
    set_page = PAGE_CZONE;
}
static bool zone_pick(int c)
{
    if (c >= 0) {
        ccz_apply(c, ccz_dst());
        sfx_ui(SFX_CLICK);
        return true;
    }
    if (c == TZP_BACK) {
        sfx_ui(SFX_BACK);
        return true;
    }
    return false;
}
bool set_czone_input(const input_event_t *ev)
{
    return zone_pick(tzp_input(&s_zone, ev));
}
bool set_czone_wheel(int steps, int pushes)
{
    if (steps) {
        ks_nudge(&s_zone.l.ks, (float)(steps * s_zone.l.rh));
        sfx_ui(SFX_TICK);
    }
    return pushes && zone_pick(ccl_focus(&s_zone.l));
}
void set_czone_update(int64_t now)
{
    tzp_update(&s_zone, now);
}
void set_czone_render(void)
{
    const tzp_style_t st = {THEME_SETUP_BG, set_c_card, set_c_card2, set_c_text, set_c_dim, set_c_accent};
    tzp_render(&s_zone, "TIME ZONE", (int64_t)time(NULL), &st);
}

// SET TIME / SET DATE: the columns (hour, minute / day, month, year), each with a key up and down, and SET
static int cset_cols(void)
{
    return s_date ? 3 : 2;
}
void set_cset_open(bool date)
{
    s_date = date;
    tz_tm_t m;
    local_now(&m);
    if (!clock_time_ok()) {
        m = (tz_tm_t){2026, 1, 1, 12, 0, 0, 4};
    }
    s_v[0] = date ? m.d : m.h;
    s_v[1] = date ? m.mo : m.mi;
    s_v[2] = m.y;
    s_press = -1;
    set_page = PAGE_CSET;
}
// the geometry: the middle of column i, the rows of the keys and the value, SET (a round panel: SET under the columns;
// a flat frame: SET at the right), the font of the values
typedef struct {
    int cx[3], up, val, dn, r, sx, sy, sr;
    const kfont_t *vf;
} cset_geo_t;
static cset_geo_t cset_geo(void)
{
    cset_geo_t g;
    const bool rnd = gfx_round();
    g.r = rnd ? gfx_h * 7 / 100 : gfx_h / 10;
    g.sr = g.r + 4;
    g.sx = rnd ? gfx_w / 2 : gfx_w - g.sr - 10;
    const int area = rnd ? gfx_w : g.sx - g.sr - 6, n = cset_cols(), step = area * (n == 3 ? 30 : 36) / 100;
    for (int i = 0; i < n; i++) {
        g.cx[i] = area / 2 + (i - (n - 1) / 2) * step - (n == 2 ? step / 2 : 0);
    }
    g.vf = step < 96 ? &KF_BIG : &KF_TITLE;  // (a narrow column: "2026" in the smaller face)
    g.val = gfx_h * (rnd ? 47 : 54) / 100;
    g.up = g.val - g.vf->asc / 2 - g.r - 12;
    g.dn = g.val + g.vf->asc / 2 + g.r + 8;
    g.sy = rnd ? gfx_h * 83 / 100 : g.val;
    return g;
}
// the days of a month
static int month_days(int y, int mo)
{
    return (int)(mo == 12 ? tz_days(y + 1, 1, 1) - tz_days(y, 12, 1) : tz_days(y, mo + 1, 1) - tz_days(y, mo, 1));
}
static void cset_step(int col, int d)
{
    static const int LO[2][3] = {{0, 0, 0}, {1, 1, 2025}}, HI[2][3] = {{23, 59, 0}, {31, 12, 2060}};
    const int k = s_date ? 1 : 0;
    int lo = LO[k][col], hi = HI[k][col];
    if (s_date && col == 0) {
        hi = month_days(s_v[2], s_v[1]);
    }
    s_v[col] = s_v[col] + d > hi ? lo : s_v[col] + d < lo ? hi : s_v[col] + d;
    if (s_date && s_v[0] > month_days(s_v[2], s_v[1])) {
        s_v[0] = month_days(s_v[2], s_v[1]);
    }
}
// SET: the local time of the columns (the date keeps the time of day, the time keeps the date) into UTC
static void cset_apply(void)
{
    tz_tm_t m;
    local_now(&m);
    if (!clock_time_ok()) {
        m = (tz_tm_t){2026, 1, 1, 12, 0, 0, 4};
    }
    if (s_date) {
        m.d = s_v[0];
        m.mo = s_v[1];
        m.y = s_v[2];
    } else {
        m.h = s_v[0];
        m.mi = s_v[1];
        m.s = 0;
    }
    char z[64];
    alarm_tz_get(z, sizeof z);
    tz_rule_t r;
    if (!tz_parse(z, &r)) {
        memset(&r, 0, sizeof r);
    }
    const int64_t local = tz_days(m.y, m.mo, m.d) * 86400 + m.h * 3600 + m.mi * 60 + m.s;
    clock_set_time(ccz_utc_of_local(&r, local));
    sysui_message(s_date ? "THE DATE IS SET" : "THE TIME IS SET", 2);
}
// the key at (x, y): column * 2 + (0 up, 1 down), 6 = SET, 7 = BACK (the title), -1 = none
static int cset_at(int x, int y)
{
    const cset_geo_t g = cset_geo();
    for (int i = 0; i < cset_cols(); i++) {
        if (rl_hit(x, y, g.cx[i], g.up, g.r)) {
            return 2 * i;
        }
        if (rl_hit(x, y, g.cx[i], g.dn, g.r)) {
            return 2 * i + 1;
        }
    }
    if (rl_hit(x, y, g.sx, g.sy, g.sr)) {
        return 6;
    }
    return y < g.up - g.r - 4 ? 7 : -1;
}
bool set_cset_input(const input_event_t *ev)
{
    switch (ev->kind) {
    case IN_DOWN:
        s_sx0 = ev->x;
        s_press = cset_at(ev->x, ev->y);
        break;
    case IN_UP:
        s_press = -1;
        if (ev->x - s_sx0 > gfx_w / 4) {
            sfx_ui(SFX_BACK);
            return true;  // (a swipe to the right: BACK)
        }
        break;
    case IN_TAP: {
        const int k = cset_at(ev->x, ev->y);
        if (k == 7) {
            sfx_ui(SFX_BACK);
            return true;
        }
        if (k == 6) {
            cset_apply();
            sfx_ui(SFX_CLICK);
            return true;
        }
        if (k >= 0) {
            cset_step(k / 2, k & 1 ? -1 : 1);
            sfx_ui(SFX_TICK);
        }
        break;
    }
    case IN_LONG: {  // (a long press on a key: ten steps)
        const int k = cset_at(ev->x, ev->y);
        for (int i = 0; k >= 0 && k < 6 && i < 10; i++) {
            cset_step(k / 2, k & 1 ? -1 : 1);
        }
        break;
    }
    default:
        break;
    }
    return false;
}
void set_cset_render(void)
{
    const cset_geo_t g = cset_geo();
    gfx_fill(THEME_SETUP_BG);
    ui_text_c(&KF_NAME, gfx_w / 2, g.up - g.r - (gfx_round() ? 34 : 12), s_date ? "< SET DATE" : "< SET TIME",
              set_c_accent);
    static const char *const NAMES[2][3] = {{"HOUR", "MINUTE", ""}, {"DAY", "MONTH", "YEAR"}};
    char b[8];
    for (int i = 0; i < cset_cols(); i++) {
        rl_btn(g.cx[i], g.up, g.r, &KF_BIG, "+", s_press == 2 * i ? set_c_accent : set_c_card2, set_c_line, set_c_text);
        rl_btn(g.cx[i], g.dn, g.r, &KF_BIG, "-", s_press == 2 * i + 1 ? set_c_accent : set_c_card2, set_c_line,
               set_c_text);
        if (s_date && i == 1) {
            snprintf(b, sizeof b, "%s", MON3[(s_v[1] + 11) % 12]);
        } else {
            snprintf(b, sizeof b, s_date && i == 2 ? "%d" : "%02d", s_v[i]);
        }
        ui_text_c(g.vf, g.cx[i], g.val + g.vf->asc / 2, b, set_c_text);
        if (g.dn + g.r + 18 <= gfx_h - 2) {  // (the bar screen: no room for the names under the keys)
            ui_text_c(&KF_LABEL, g.cx[i], g.dn + g.r + 18, NAMES[s_date][i], set_c_dim);
        }
    }
    if (!s_date) {
        ui_text_c(g.vf, (g.cx[0] + g.cx[1]) / 2, g.val + g.vf->asc / 2 - 3, ":", set_c_dim);
    }
    rl_btn(g.sx, g.sy, g.sr, &KF_NAME, "SET", s_press == 6 ? set_c_text : set_c_accent, set_c_accent,
           THEME_SETUP_TEXT_HOT);
}

// ---------------------------------------------------------------- the controls of the rows
void set_clock_ctrl(int c)
{
    switch (c) {
    case CTRL_CTIME:
    case CTRL_CDATE:
        set_cset_open(c == CTRL_CDATE);
        break;
    case CTRL_CZONE:
        set_czone_open();
        break;
    case CTRL_CDST:
        ccz_apply(ccz_home(), !ccz_dst());
        break;
    case CTRL_CH24:
        h24_set(!h24());
        break;
    case CTRL_CFACE:
        store_set("ck_face", ccf_next(ccf_migrate(store_get("ck_face", 0), store_get("clock_face", 0xFF))));
        break;
    default:
        return;
    }
    sfx_ui(SFX_CLICK);
}
