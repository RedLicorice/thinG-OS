// WEATHER ON A ROUND PANEL (included by app_weather.c, after wx_draw.inc): the pages of a place fill the circle.
// THE PAGES, one under the other (a swipe up or down):
// - NOW: the live sky, the place, the temperature; the rim is a clock dial with the colours of the next 12 hours;
// - HOURS, DAYS, MORE: one dial for all three. The items stand on a ring (the hours at their places on a clock), the
//   chosen one is large in the middle, and the rim shows its scale.
// THE TOUCH: a finger along the ring turns the choice, a tap takes an item, a tap in the middle goes back to the first
// one (the hours: to the other 12 hours). A swipe to the side goes to the next place, a pull down on NOW updates.
// THE LISTS (the places, the cities to add) are the round list of the system (libs/clockcore/cclist.h); a swipe to the
// right goes back.
// The task: the hooks of the app task. The memory: the file statics; the two pictures of a slide (PSRAM) go at its end.
#include "clockcore/cclist.h"
#include "tfn/page_slide.h"

enum {
    RP_NOW,
    RP_HOURS,
    RP_DAYS,
    RP_MORE,
    RP_N
};
// the items of MORE
enum {
    RM_RAIN,
    RM_WIND,
    RM_HUMID,
    RM_UV,
    RM_AIR,
    RM_PRESS,
    RM_VIS,
    RM_SUN,
    RM_MOON,
    RM_N
};
// what the finger does
enum {
    RT_NONE,
    RT_WAIT,   // down, no way yet
    RT_TURN,   // along the ring
    RT_SLIDE,  // the pages or the places move
    RT_PULL,   // down on NOW: the update
    RT_DEAD    // a move with no use
};

// the radii (px of the 466 frame)
#define RD_SKY    203  // the sky of NOW
#define RD_RIM    214  // the middle of the rim, and its width
#define RD_RIM_W  12
#define RD_ICON   170    // the pictures of the items
#define RD_LABEL  125    // their values
#define RD_INNER  104    // the middle: a touch out of it is on the ring
#define RD_PULL   70     // a pull of this way updates
#define RD_REST   20000  // ms with no touch: the choice goes back to the first item
#define RD_LIST_H 74

static struct {
    int page;
    int sel[RP_N];
    float mark;  // the angle of the mark of the choice: it glides
    int touch;
    int x0, y0, lx, ly;
    int64_t lt;
    float turn;  // the way along the ring since the last item (degrees)
    float pull;
    // the slide: off = 0 is this page, lim is the other one
    bool slide, vert;
    int to_page, to_place;
    float off, to, lim, vel;
    uint16_t *first, *second;
    ccl_t list;
    int list_sc;  // the screen of the list that is open
    bool list_results;
} s_rd;

static float rd_norm(float d)
{
    d = fmodf(d, 360);
    return d < 0 ? d + 360 : d;
}
// the way from the angle a to b, -180..180
static float rd_way(float a, float b)
{
    const float d = rd_norm(b - a);
    return d > 180 ? d - 360 : d;
}
// the point at the angle d (degrees from 12 o'clock, with the clock) and the radius r
static float rd_x(float d, float r)
{
    return X(233) + sinf(d * 0.0174533f) * r * s_k;
}
static float rd_y(float d, float r)
{
    return Y(233) - cosf(d * 0.0174533f) * r * s_k;
}
static float rd_deg(int x, int y)
{
    return rd_norm(atan2f((float)(x - X(233)), (float)(Y(233) - y)) * 57.29578f);
}
static bool rd_on_ring(int x, int y)
{
    const int dx = x - X(233), dy = y - Y(233), r = px(RD_INNER);
    return dx * dx + dy * dy > r * r;
}

// ---------------------------------------------------------------- the rim: a colour for each half degree, one pass
static uint16_t s_rim_c[720];
static uint8_t s_rim_a[720];
static void rim_clear(void)
{
    memset(s_rim_a, 0, sizeof s_rim_a);
}
static void rim_seg(float d0, float d1, uint16_t c, int a)
{
    for (int i = (int)ceilf(d0 * 2); i < d1 * 2; i++) {
        const int k = ((i % 720) + 720) % 720;
        s_rim_c[k] = c;
        s_rim_a[k] = (uint8_t)a;
    }
}
static void rim_draw(float radius, float width)
{
    const float cx = X(233), cy = Y(233), ro = (radius + width / 2) * s_k, ri = (radius - width / 2) * s_k;
    for (int y = tfd_fl(cy - ro - 1); y <= tfd_ce(cy + ro + 1); y++) {
        const float dy = y + 0.5f - cy, o2 = (ro + 1) * (ro + 1) - dy * dy, i2 = (ri - 1) * (ri - 1) - dy * dy;
        if (o2 <= 0) {
            continue;
        }
        const int ho = tfd_ce(sqrtf(o2)), hi = i2 > 0 ? tfd_fl(sqrtf(i2)) : 0;
        for (int side = -1; side <= 1; side += 2) {
            for (int k = hi; k <= ho; k++) {
                const int x = (int)cx + (side < 0 ? -1 - k : k);
                const float dx = x + 0.5f - cx, d = sqrtf(dx * dx + dy * dy);
                const float cov = tfd_min(ro + 0.5f - d, d - ri + 0.5f);
                if (cov <= 0) {
                    continue;
                }
                const int i = (int)(rd_norm(atan2f(dx, -dy) * 57.29578f) * 2) % 720;
                tfd_px(x, y, s_rim_c[i], cov >= 1 ? s_rim_a[i] + 1 : (int)(s_rim_a[i] * cov));
            }
        }
    }
}
static void rim_knob(float d, float r, uint16_t c)
{
    tfd_disc(rd_x(d, RD_RIM), rd_y(d, RD_RIM), (r + 4) * s_k, theme_role(THEME_R_BG), 256);
    tfd_disc(rd_x(d, RD_RIM), rd_y(d, RD_RIM), r * s_k, c, 256);
}

// ---------------------------------------------------------------- the text (centred, in the rows of the 466 frame)
static void rd_text(const kfont_t *f, int y, const char *s, uint16_t c, int w)
{
    tfd_text_c(f, X(233), Y(y), s, c, px(w));
}
static void rd_num(const mfont_t *f, int y, const char *s, uint16_t c)
{
    mf_text_c(f, X(233), Y(y), s, c, 255, 0);
}
static const char *rd_cond(int code, bool day)
{
    const cond_t *c = cond_of(code);
    return day ? c->en : c->en_n;
}
// the day of the month (1..31) and the month (1..12) of a unix time in a place
static void rd_date(int64_t t, int off, int *day, int *month)
{
    const int64_t z = (t + off) / 86400 + 719468;  // (the days from 0000-03-01; the times are after 1970)
    const int doe = (int)(z % 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *day = doy - (153 * mp + 2) / 5 + 1;
    *month = mp < 10 ? mp + 3 : mp - 9;
}

// the rain soon in words: the minutes in the next hour, else the time; a rain that lasts and no rain: "" when !all
static void rd_rain_text(const wx_t *w, int64_t now, char *b, int n, bool all)
{
    int m, hh, mm;
    const int rs = rain_soon(w, now, &m);
    b[0] = 0;
    if ((rs == 1 || rs == 2) && m > 60) {
        hm_of((now + (int64_t)m * 60 + 450) / 900 * 900, w->off, &hh, &mm);  // (a quarter of an hour)
        snprintf(b, n, rs == 1 ? T_RAINAT : T_RAINTO, hh, mm);
    } else if (rs == 1 || rs == 2) {
        snprintf(b, n, rs == 1 ? T_RAININ : T_RAINSTOP, m);
    } else if (all) {
        snprintf(b, n, "%s", rs ? T_RAINLONG : T_NORAIN);
    }
}

// ---------------------------------------------------------------- the items of a dial
static int rd_hour0(const wx_t *w, int64_t now)
{
    int i = 0;
    while (i < w->nh - 1 && w->h0 + (int64_t)(i + 1) * 3600 <= now) {
        i++;
    }
    return i;
}
static int rd_count(int page, const wx_t *w, int64_t now)
{
    int ev;
    return page == RP_HOURS ? hours_rows(w, now, &ev) : page == RP_DAYS ? w->nd : page == RP_MORE ? RM_N : 0;
}
static float rd_step(int page, const wx_t *w)
{
    return page == RP_HOURS ? 30.0f : page == RP_DAYS ? 360.0f / (w->nd > 0 ? w->nd : 1) : 360.0f / RM_N;
}
// the hour of the day at the hour i of the forecast
static int rd_hour_of(const wx_t *w, int i)
{
    int h, m;
    hm_of(w->h0 + (int64_t)i * 3600, w->off, &h, &m);
    return h;
}
static float rd_item_deg(int page, const wx_t *w, int64_t now, int i)
{
    return page == RP_HOURS ? rd_hour_of(w, rd_hour0(w, now) + i) % 12 * 30.0f : i * rd_step(page, w);
}
// the first item that shows, and the end (the hours: 12 of the 24)
static void rd_window(int page, const wx_t *w, int64_t now, int *a, int *b)
{
    const int n = rd_count(page, w, now);
    *a = page == RP_HOURS && s_rd.sel[page] >= 12 ? 12 : 0;
    *b = page == RP_HOURS && n > *a + 12 ? *a + 12 : n;
}

// ---------------------------------------------------------------- the rims
// the next hours on a clock dial: the colour of the temperature, blue inside it for the rain, gold for the sunrise and
// the sunset, a white knob for the time now
static void rim_hours(const wx_t *w, int64_t now, int from)
{
    const int i0 = rd_hour0(w, now), n = w->nh - i0 - from < 12 ? w->nh - i0 - from : 12;
    int hh, mm;
    hm_of(now, w->off, &hh, &mm);
    const float at = hh % 12 * 30.0f + mm * 0.5f;
    rim_clear();
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < n; k++) {
            const int i = i0 + from + k;
            const float d = rd_hour_of(w, i) * 30.0f, d0 = from + k == 0 ? d + mm * 0.5f : d + 0.8f;
            if (!pass) {
                rim_seg(d0, d + 29.2f, temp_col(w->ht[i]), 255);
            } else if (!isnan(w->hpop[i]) && w->hpop[i] >= 20) {
                rim_seg(d0, d + 29.2f, C_RAIN, 70 + (int)(w->hpop[i] * 1.8f));
            }
        }
        rim_draw(pass ? RD_RIM - 11 : RD_RIM, pass ? 5 : RD_RIM_W);
        rim_clear();
    }
    const int64_t t0 = from ? w->h0 + (int64_t)(i0 + from) * 3600 : now, t1 = w->h0 + (int64_t)(i0 + from + n) * 3600;
    for (int d = 0; d < 2 * w->nd; d++) {
        const int64_t e = d & 1 ? w->dset[d / 2] : w->drise[d / 2];
        if (e > t0 && e < t1) {
            hm_of(e, w->off, &hh, &mm);
            rim_knob(hh % 12 * 30.0f + mm * 0.5f, 5, C_GOLD);
        }
    }
    if (!from) {
        rim_knob(at, 8, theme_role(THEME_R_WHITE));
    }
}
// the days: from the low to the high of each day in the colours of the temperatures
static void rim_days(const wx_t *w)
{
    const float st = rd_step(RP_DAYS, w);
    rim_clear();
    for (int i = 0; i < w->nd; i++) {
        const float a = i * st - st / 2 + 1.5f, b = i * st + st / 2 - 1.5f;
        for (float d = a; d < b; d += 0.5f) {
            rim_seg(d, d + 0.5f, temp_col(w->dmin[i] + (w->dmax[i] - w->dmin[i]) * (d - a) / (b - a)), 255);
        }
    }
    rim_draw(RD_RIM, RD_RIM_W);
}

// ---------------------------------------------------------------- MORE: the values
typedef struct {
    const char *label, *unit;
    char big[12], small[12], note[64];
    float full;  // the part of the rim, 0..1 (< 0: the rim has its own picture)
    uint16_t c;
} metric_t;
static int rd_today(const wx_t *w, int64_t now)
{
    int d = 0;
    while (d < w->nd - 1 && w->dt[d + 1] <= now) {
        d++;
    }
    return d;
}
static void rd_metric(int m, const wx_t *w, int64_t now, metric_t *o)
{
    static const uint8_t AC[6][3] = {{90, 210, 110}, {240, 210, 70}, {255, 150, 60},
                                     {240, 80, 70},  {170, 90, 200}, {190, 60, 90}};
    memset(o, 0, sizeof *o);
    o->unit = "";
    o->c = theme_role(THEME_R_TEXT);
    float v = NAN;
    const char *pc = "";
    switch (m) {
    case RM_RAIN:
        o->label = T_RAIN;
        o->unit = "%";
        o->full = -1;
        o->c = C_RAIN;
        v = w->hpop[rd_hour0(w, now)];
        pc = "%";
        rd_rain_text(w, now, o->note, sizeof o->note, true);
        break;
    case RM_WIND:
        o->label = T_WIND;
        o->unit = WUNIT_SHORT[s_wunit & 3];
        o->full = -1;
        v = w_disp(w->wind);
        if (!isnan(w->gust) && !isnan(w->wdir)) {
            snprintf(o->note, sizeof o->note, "%s, %s %d", DIRS[(int)(w->wdir / 45 + 0.5f) & 7], T_GUSTS,
                     (int)(w_disp(w->gust) + 0.5f));
        }
        break;
    case RM_HUMID:
        o->label = T_HUMID;
        o->unit = pc = "%";
        o->c = tfd_rgb(90, 200, 220);
        v = w->hum;
        o->full = v / 100;
        if (!isnan(w->dew)) {
            char d[12];
            t_str_u(d, sizeof d, w->dew);
            snprintf(o->note, sizeof o->note, "%s %s", T_DEW, d);
        }
        break;
    case RM_UV: {
        v = w->uv;
        const int lv = v < 3 ? 0 : v < 6 ? 1 : v < 8 ? 2 : v < 11 ? 3 : 4;
        o->label = T_UV;
        o->full = v / 11;
        o->c = tfd_rgb(AC[lv][0], AC[lv][1], AC[lv][2]);
        snprintf(o->note, sizeof o->note, "%s", UVL[lv]);
        break;
    }
    case RM_AIR: {
        o->label = T_AIR;
        if (w->aqi < 0) {
            break;
        }
        const int q = w->aqi, lv = q <= 50 ? 0 : q <= 100 ? 1 : q <= 150 ? 2 : q <= 200 ? 3 : q <= 300 ? 4 : 5;
        v = (float)q;
        o->full = v / 300;
        o->c = tfd_rgb(AC[lv][0], AC[lv][1], AC[lv][2]);
        snprintf(o->note, sizeof o->note, "%s", AQL[lv]);
        break;
    }
    case RM_PRESS:
        o->label = T_PRESS;
        o->unit = "HPA";
        v = w->press;
        o->full = (v - 980) / 60;
        break;
    case RM_VIS:
        o->label = T_VIS;
        o->unit = T_KM;
        v = w->vis / 1000;
        o->full = v / 25;
        break;
    case RM_SUN: {
        int hh, mm;
        const int d = rd_today(w, now);
        o->label = T_SUN;
        o->full = -1;
        o->c = C_GOLD;
        // (the next of the two in the ring)
        hm_of(now < w->drise[d] ? w->drise[d] : w->dset[d], w->off, &hh, &mm);
        snprintf(o->small, sizeof o->small, "%02d:%02d", hh, mm);
        return;
    }
    default: {
        const float age = moon_age(now), lit = (1 - cosf(age * 6.2832f)) / 2;
        o->label = T_MOON;
        o->full = lit;
        o->c = tfd_rgb(240, 236, 214);
        snprintf(o->small, sizeof o->small, "%d%%", (int)(lit * 100 + 0.5f));
        snprintf(o->note, sizeof o->note, "%s", MOONS[moon_phase8(age)]);
        return;
    }
    }
    if (isnan(v)) {
        snprintf(o->small, sizeof o->small, "--");
        snprintf(o->big, sizeof o->big, "-");
        o->full = o->full < 0 ? -1 : 0;
        return;
    }
    snprintf(o->big, sizeof o->big, "%d", (int)(v + 0.5f));
    snprintf(o->small, sizeof o->small, "%s%s", o->big, pc);
}
static void rim_metric(int m, const metric_t *o, const wx_t *w, int64_t now)
{
    const uint16_t track = theme_role(THEME_R_TRACK);
    rim_clear();
    rim_seg(0, 360, track, 255);
    if (m == RM_RAIN && w->nm > 0) {  // the next 4 hours, a part for each quarter of an hour
        const float st = 360.0f / w->nm;
        for (int i = 0; i < w->nm; i++) {
            const float v = isnan(w->mpr[i]) ? 0 : w->mpr[i];
            rim_seg(i * st, i * st + 1.5f, track, 0);
            if (v >= 0.05f) {
                rim_seg(i * st + 1.5f, (i + 1) * st, C_RAIN, 110 + (int)(tfd_min(v, 2) * 72));
            }
        }
    } else if (m == RM_SUN) {  // the 24 hours, noon at the top
        const int d = rd_today(w, now);
        const float a = (float)(((w->drise[d] + w->off) % 86400) / 240.0 - 180);
        rim_seg(a, a + (float)(w->dset[d] - w->drise[d]) / 240, C_GOLD, 255);
    } else if (o->full > 0) {
        rim_seg(0, 360 * tfd_min(o->full, 1), o->c, 255);
    }
    rim_draw(RD_RIM, RD_RIM_W);
    if (m == RM_SUN) {
        rim_knob((float)(((now + w->off) % 86400) / 240.0 - 180), 8, theme_role(THEME_R_WHITE));
    } else if (m == RM_WIND) {
        for (int i = 0; i < 4; i++) {
            const float a = i * 90.0f;
            tfd_disc(rd_x(a, RD_RIM), rd_y(a, RD_RIM), 13 * s_k, theme_role(THEME_R_BG), 256);
            ui_text_c(&KF_LABEL, (int)rd_x(a, RD_RIM), (int)rd_y(a, RD_RIM) + KF_LABEL.asc / 2, DIRS[i * 2],
                      theme_role(THEME_R_TEXT_2));
        }
        if (!isnan(w->wdir)) {
            rim_knob(w->wdir, 9, theme_role(THEME_R_GOLD));  // (where it comes from)
        }
    }
}

// the picture of an item of MORE at (x, y)
static void rd_drop(float x, float y, float r, uint16_t c)
{
    const float p[6] = {x, y - 2.1f * r, x + 0.92f * r, y - 0.4f * r, x - 0.92f * r, y - 0.4f * r};
    tfd_poly(p, 3, c, 256);
    tfd_disc(x, y, r, c, 256);
}
// an arrow through (x, y) to the angle d, l = its half length
static void rd_arrow(float x, float y, float d, float l, float th, uint16_t c)
{
    const float a = d * 0.0174533f, ux = sinf(a), uy = -cosf(a), hx = x + ux * l, hy = y + uy * l, b = l * 0.75f;
    tfd_line(x - ux * l, y - uy * l, hx, hy, th, c, 256);
    tfd_line(hx, hy, hx - (ux - uy * 0.8f) * b, hy - (uy + ux * 0.8f) * b, th, c, 256);
    tfd_line(hx, hy, hx - (ux + uy * 0.8f) * b, hy - (uy - ux * 0.8f) * b, th, c, 256);
}
static void rd_rays(float x, float y, float r0, float r1, int a0, int a1, uint16_t c)
{
    for (int a = a0; a <= a1; a += 45) {
        const float q = a * 0.0174533f;
        tfd_line(x + cosf(q) * r0, y - sinf(q) * r0, x + cosf(q) * r1, y - sinf(q) * r1, 2.6f * s_k, c, 256);
    }
}
static void rd_picture(int m, const metric_t *o, const wx_t *w, int64_t now, float x, float y)
{
    const float k = s_k;
    const uint16_t c = m == RM_VIS || m == RM_PRESS || m == RM_WIND ? theme_role(THEME_R_TEXT) : o->c;
    switch (m) {
    case RM_RAIN:
        rd_drop(x - 8 * k, y + 1 * k, 7 * k, c);
        rd_drop(x + 9 * k, y + 9 * k, 6 * k, c);
        break;
    case RM_WIND:
        rd_arrow(x, y, isnan(w->wdir) ? 90 : w->wdir + 180, 15 * k, 3.4f * k, c);
        break;
    case RM_HUMID:
        rd_drop(x, y + 6 * k, 12 * k, c);
        break;
    case RM_UV:
        tfd_disc(x, y, 9 * k, c, 256);
        rd_rays(x, y, 13 * k, 18 * k, 0, 315, c);
        break;
    case RM_AIR:
        for (int i = 0; i < 3; i++) {
            static const int8_t L[3][2] = {{-15, 9}, {-9, 16}, {-15, 4}};
            tfd_line(x + L[i][0] * k, y + (i - 1) * 9 * k, x + L[i][1] * k, y + (i - 1) * 9 * k, 4 * k, c, 256);
        }
        break;
    case RM_PRESS:
        tfd_arc(x, y + 3 * k, 16 * k, 3.4f * k, 2.6f, 6.82f, c, 256);
        tfd_line(x, y + 3 * k, rd_x(0, 0) - X(233) + x + sinf((o->full - 0.5f) * 4.2f) * 11 * k,
                 y + 3 * k - cosf((o->full - 0.5f) * 4.2f) * 11 * k, 3 * k, c, 256);
        break;
    case RM_VIS:
        tfd_arc(x, y + 13 * k, 22 * k, 3.2f * k, 3.88f, 5.55f, c, 256);
        tfd_arc(x, y - 13 * k, 22 * k, 3.2f * k, 0.74f, 2.41f, c, 256);
        tfd_disc(x, y, 6 * k, c, 256);
        break;
    case RM_SUN:
        tfd_clip(0, 0, W, (int)(y + 7 * k));
        tfd_disc(x, y + 7 * k, 10 * k, c, 256);
        tfd_noclip();
        rd_rays(x, y + 7 * k, 14 * k, 19 * k, 0, 180, c);
        tfd_line(x - 18 * k, y + 11 * k, x + 18 * k, y + 11 * k, 2.6f * k, c, 256);
        break;
    default:
        moon_disc(x, y, 16 * k, moon_age(now), 1);
        break;
    }
}

// ---------------------------------------------------------------- the middle of the dials
static void rd_mid_hour(const wx_t *w, int64_t now, int sel)
{
    const int i = rd_hour0(w, now) + sel;
    const int64_t t = w->h0 + (int64_t)i * 3600;
    const uint16_t dim = theme_role(THEME_R_TEXT_2);
    char b[64];
    if (!sel) {
        snprintf(b, sizeof b, "%s", T_NOW);
    } else if (wday_of(t, w->off) != wday_of(now, w->off)) {
        snprintf(b, sizeof b, "%s %02d:00", DAYS[wday_of(t, w->off)], rd_hour_of(w, i));
    } else {
        snprintf(b, sizeof b, "%02d:00", rd_hour_of(w, i));
    }
    rd_text(&KF_TEXT, 175, b, theme_role(THEME_R_GOLD), 160);
    t_str(b, sizeof b, w->ht[i]);
    rd_num(&WF_BIG, 240, b, theme_role(THEME_R_TEXT));
    rd_text(&KF_NAME, 268, rd_cond(w->hcode[i], w->hday[i]), theme_role(THEME_R_TEXT), 190);
    if (!isnan(w->hpop[i]) && w->hpop[i] >= 5) {
        snprintf(b, sizeof b, "%s %d%%", T_RAIN, (int)(w->hpop[i] + 0.5f));
        rd_text(&KF_NAME, 292, b, C_RAIN, 170);
    } else if (!isnan(w->hf[i])) {
        char f[12];
        t_str_u(f, sizeof f, w->hf[i]);
        snprintf(b, sizeof b, "%s %s", T_FEELS, f);
        rd_text(&WK_COND, 292, b, dim, 170);
    }
    if (!isnan(w->hw[i])) {
        snprintf(b, sizeof b, "%d %s", (int)(w_disp(w->hw[i]) + 0.5f), WUNIT_SHORT[s_wunit & 3]);
        rd_text(&KF_LABEL, 314, b, dim, 130);
    }
}
// the high (large) and the low of a day in one line
static void rd_high_low(const mfont_t *fh, const mfont_t *fl, int y, const wx_t *w, int d, uint16_t ch, uint16_t cl)
{
    char hi[12], lo[12];
    t_str(hi, sizeof hi, w->dmax[d]);
    t_str(lo, sizeof lo, w->dmin[d]);
    const int wh = mf_width(fh, hi, 0), wl = mf_width(fl, lo, 0), g = px(10), x = X(233) - (wh + g + wl) / 2;
    mf_text(fh, x, Y(y), hi, ch, 255, 0);
    mf_text(fl, x + wh + g, Y(y), lo, cl, 255, 0);
}
static void rd_mid_day(const wx_t *w, int d)
{
    char b[64];
    int day, month, h0, m0, h1, m1;
    rd_date(w->dt[d] + 43200, w->off, &day, &month);
    snprintf(b, sizeof b, "%s %d/%d", d ? DAYS[wday_of(w->dt[d] + 43200, w->off)] : T_TODAY, day, month);
    rd_text(&KF_TEXT, 175, b, theme_role(THEME_R_GOLD), 170);
    rd_high_low(&WF_BIG, &WF_MID, 240, w, d, theme_role(THEME_R_TEXT), theme_role(THEME_R_TEXT_2));
    rd_text(&KF_NAME, 268, rd_cond(w->dcode[d], true), theme_role(THEME_R_TEXT), 190);
    if (!isnan(w->dpop[d]) && w->dpop[d] >= 5) {
        const int mm = isnan(w->dpr[d]) ? 0 : (int)(w->dpr[d] * 10 + 0.5f);
        snprintf(b, sizeof b, mm ? "%s %d%%, %d.%d MM" : "%s %d%%", T_RAIN, (int)(w->dpop[d] + 0.5f), mm / 10, mm % 10);
        rd_text(&KF_NAME, 292, b, C_RAIN, 170);
    }
    hm_of(w->drise[d], w->off, &h0, &m0);
    hm_of(w->dset[d], w->off, &h1, &m1);
    snprintf(b, sizeof b, "%02d:%02d - %02d:%02d", h0, m0, h1, m1);
    rd_text(&KF_LABEL, 314, b, C_GOLD, 140);
}
static void rd_mid_metric(int m, const metric_t *o, const wx_t *w, int64_t now)
{
    const uint16_t txt = theme_role(THEME_R_TEXT), dim = theme_role(THEME_R_TEXT_2);
    rd_text(&KF_TEXT, m == RM_MOON ? 162 : 175, o->label, theme_role(THEME_R_GOLD), 160);
    if (m == RM_SUN) {
        const int d = rd_today(w, now);
        for (int i = 0; i < 2; i++) {
            int hh, mm;
            char b[8];
            hm_of(i ? w->dset[d] : w->drise[d], w->off, &hh, &mm);
            snprintf(b, sizeof b, "%02d:%02d", hh, mm);
            rd_num(&WF_MID, 218 + i * 58, b, txt);
            rd_text(&KF_LABEL, 238 + i * 58, i ? T_SET : T_RISE, dim, 170);
        }
        return;
    }
    if (m == RM_MOON) {
        moon_disc(X(233), Y(222), 46 * s_k, moon_age(now), 1);
        rl_para(&KF_NAME, o->note, Y(294), px(21), px(130), Y(320), txt);
        return;
    }
    rd_num(&WF_BIG, 240, o->big, txt);
    rd_text(&KF_NAME, 266, o->unit, dim, 170);
    // (a face with the degree sign for the dew point)
    if (m == RM_HUMID) {
        rd_text(&WK_COND, 294, o->note, txt, 170);
    } else {
        rl_para(&KF_NAME, o->note, Y(o->unit[0] ? 292 : 272), px(20), px(126), Y(320),
                m == RM_UV || m == RM_AIR ? o->c : txt);
    }
}

// ---------------------------------------------------------------- the pages
static void rd_page_dots(void)
{
    for (int i = 0; i < RP_N; i++) {
        const float d = 90 + (i - (RP_N - 1) / 2.0f) * 3.4f;
        tfd_disc(rd_x(d, 227), rd_y(d, 227), (i == s_rd.page ? 4 : 2.6f) * s_k,
                 theme_role(i == s_rd.page ? THEME_R_GOLD : THEME_R_TEXT_2), 256);
    }
}
// the value of an item, inside its picture (a wide one at the side goes nearer to the middle)
static void rd_value(float d, const char *s, uint16_t c)
{
    const float wide = tfd_max(mf_width(&WF_NUM, s, 0) / (2 * s_k) - 18, 0);
    const float r = RD_LABEL - wide * fabsf(sinf(d * 0.0174533f));
    mf_text_c(&WF_NUM, (int)rd_x(d, r), (int)rd_y(d, r) + px(7), s, c, 255, 0);
}
static void rd_dial(int page, const wx_t *w, int64_t now)
{
    const int sel = s_rd.sel[page];
    int a, b;
    metric_t o;
    rd_window(page, w, now, &a, &b);
    if (page == RP_HOURS) {
        rim_hours(w, now, a);
    } else if (page == RP_DAYS) {
        rim_days(w);
    } else {
        rd_metric(sel, w, now, &o);
        rim_metric(sel, &o, w, now);
        rd_mid_metric(sel, &o, w, now);
    }
    if (page == RP_HOURS) {
        rd_mid_hour(w, now, sel);
    } else if (page == RP_DAYS) {
        rd_mid_day(w, sel);
    }
    const int r = px(page == RP_HOURS ? 30 : 33);
    f466_box((int)rd_x(s_rd.mark, RD_ICON) - r, (int)rd_y(s_rd.mark, RD_ICON) - r, 2 * r, 2 * r, r, THEME_GLASS_PRESS);
    for (int i = a; i < b; i++) {
        const float d = rd_item_deg(page, w, now, i), x = rd_x(d, RD_ICON), y = rd_y(d, RD_ICON);
        const uint16_t c = theme_role(i == sel ? THEME_R_GOLD : THEME_R_TEXT);
        char t[16];
        if (page == RP_HOURS) {
            const int k = rd_hour0(w, now) + i;
            wicon(icon_of(w->hcode[k], w->hday[k]), 48, (int)x, (int)y);
            t_str(t, sizeof t, w->ht[k]);
            rd_value(d, t, c);
        } else if (page == RP_DAYS) {
            wicon(icon_of(w->dcode[i], true), 48, (int)x, (int)y);
            tfd_text_c(&KF_LABEL, (int)rd_x(d, RD_LABEL), (int)rd_y(d, RD_LABEL) + px(6),
                       DAYS[wday_of(w->dt[i] + 43200, w->off)], c, px(60));
        } else {
            rd_metric(i, w, now, &o);
            rd_picture(i, &o, w, now, x, y);
            rd_value(d, o.small, c);
        }
    }
}
// the middle of NOW with no data: the state, and a key to try again
static void rd_no_data(int64_t t)
{
    if (!s_wifi) {
        no_wifi(X(233), Y(180), px(300));
        return;
    }
    if (updating(s_cur) || s_ip_need || s_cur >= s_npl) {
        spinner(X(233), Y(215), px(22), t, C_TEXT);
        stext_c(&KF_TEXT, X(233), Y(280), s_cur >= s_npl ? T_FINDING : T_LOADING, C_TEXT, px(330));
        return;
    }
    stext_c(&KF_TEXT, X(233), Y(205), T_NOUPD, C_TEXT, px(330));
    stext_c(&KF_LABEL, X(233), Y(232), tn_err_name(s_err), C_TEXT, px(330));
    f466_box(X(148), Y(262), px(170), px(52), px(26), THEME_GLASS_GOLD);
    ui_text_c(&KF_NAME, X(233), Y(294), T_RETRY, theme_role(theme_glass() ? THEME_R_WHITE : THEME_R_ON_SOLID));
}
// the rows of the sky in the circle, the rim around it from the kept picture
static void rd_sky(int64_t t)
{
    sky_draw(0, 0, H, (float)t / 1000.0f);
    const float r = RD_SKY * s_k, c = Y(233);
    for (int y = 0; y < H; y++) {
        const float dy = y + 0.5f - c, h2 = r * r - dy * dy, hw = h2 > 0 ? sqrtf(h2) : 0;
        const float x0 = X(233) - hw, x1 = X(233) + hw;
        const int a = tfd_fl(x0), b = tfd_fl(x1);
        uint16_t *o = &g_fb[y * W];
        const uint16_t *k = &s_pic[y * W];
        if (hw < 1) {
            memcpy(o, k, (size_t)W * 2);
            continue;
        }
        memcpy(o, k, (size_t)a * 2);
        memcpy(o + b + 1, k + b + 1, (size_t)(W - b - 1) * 2);
        o[a] = tfd_mix(o[a], k[a], (int)((x0 - a) * 256));
        o[b] = tfd_mix(k[b], o[b], (int)((x1 - b) * 256));
    }
}
static void rd_now(const wx_t *w, int64_t now, int64_t t)
{
    if (s_pic) {
        rd_sky(t);
    }
    const place_t *pl = s_cur < s_npl ? &s_pl[s_cur] : NULL;
    if (s_rd.pull > 20) {
        spinner(X(233), Y(66), px(11), s_rd.pull > RD_PULL ? t : 0, C_TEXT);
        stext_c(&KF_NAME, X(233), Y(106), s_rd.pull > RD_PULL ? T_RELEASE : T_PULL, C_TEXT, px(270));
    } else if (pl) {
        if (updating(s_cur)) {
            spinner(X(233), Y(62), px(9), t, C_TEXT);
        }
        const int nw = px(250), tw = ui_text_w(&WK_PLACE, pl->name), hw = (tw < nw ? tw : nw) / 2;
        stext_c(&WK_PLACE, X(233), Y(106), pl->name, C_TEXT, nw);
        if (pl->here) {
            const float x = X(233) + (-1) * (hw + 13 * s_k), y = Y(94);
            tfd_line(x - 4 * s_k, y + 3 * s_k, x, y + 12 * s_k, 2.4f * s_k, C_TEXT, 256);
            tfd_line(x + 4 * s_k, y + 3 * s_k, x, y + 12 * s_k, 2.4f * s_k, C_TEXT, 256);
            tfd_disc(x, y, 6 * s_k, C_TEXT, 256);
            tfd_disc(x, y, 2.4f * s_k, tfd_rgb(40, 60, 90), 256);
        }
        for (int i = 0; i < s_npl && s_npl > 1; i++) {
            const int k = i;
            tfd_disc(X(233) + (k - (s_npl - 1) / 2.0f) * 13 * s_k, Y(124), (i == s_cur ? 4 : 2.8f) * s_k, C_TEXT,
                     i == s_cur ? 256 : 130);
        }
    }
    if (!w || !w->fetched) {
        rd_no_data(t);
        return;
    }
    const uint16_t dark = tfd_rgb(10, 16, 30);
    char b[64], f[12];
    t_str(b, sizeof b, w->t);
    mf_text_c(&WF_HUGE, X(238) + 2, Y(226) + 2, b, dark, 90, 0);
    mf_text_c(&WF_HUGE, X(238), Y(226), b, C_TEXT, 255, 0);
    stext_c(&KF_BIG, X(233), Y(267), rd_cond(w->code, s_sky_to.elev > -0.8f), C_TEXT, px(340));
    if (w->nd) {
        rd_high_low(&WF_MID, &WF_MID, 303, w, 0, C_TEXT, tfd_rgb(200, 212, 230));
    }
    t_str_u(f, sizeof f, w->feels);
    snprintf(b, sizeof b, "%s %s", T_FEELS, f);
    stext_c(&WK_COND, X(233), Y(331), b, C_TEXT, px(300));
    // the rain soon, or the age of old data
    const bool old = now - w->fetched > 3600;
    if (old) {
        int hh, mm;
        hm_of(w->fetched, w->off, &hh, &mm);
        snprintf(b, sizeof b, "%s %02d:%02d", T_UPD, hh, mm);
    } else {
        rd_rain_text(w, now, b, sizeof b, false);
    }
    if (b[0]) {
        const int pw = ui_text_w(&KF_LABEL, b) + px(28);
        tfd_rrect(X(233) - pw / 2, Y(345), pw, px(28), px(14), old ? dark : tfd_rgb(20, 60, 130), 210);
        ui_text_c(&KF_LABEL, X(233), Y(365), b, old ? C_GOLD : tfd_rgb(200, 226, 255));
    }
    stext_c(&WK_TEXT, X(233), Y(392), T_CREDIT, tfd_rgb(214, 224, 238), px(246));
}
static void rd_page(int page, int64_t t)
{
    const int64_t now = unix_now();
    const wx_t *w = s_cur < s_npl ? &s_wx[s_cur] : NULL;
    const bool data = w && w->fetched;
    uint32_t k = kmix(kmix(kmix(kmix(51, page), s_cur), s_data_ver), s_unit * 16 + s_wunit * 2);
    k = kmix(kmix(k, (int)(now / 60)), theme_id());
    if (page != RP_NOW) {
        k = kmix(kmix(k, s_rd.sel[page]), (int)(s_rd.mark * 2));
    }
    if (band(RG_PAGE, k, 0, H)) {
        tfd_rect(0, 0, W, H, theme_role(THEME_R_BG), 256);
        if (page != RP_NOW) {
            rd_dial(page, w, now);
        } else if (data) {
            rim_hours(w, now, 0);
        }
        if (data) {
            rd_page_dots();
        }
        band_end(0, H);
    }
    if (page == RP_NOW) {
        rd_now(w, now, t);
    }
}
static void rd_page_into(uint16_t *buf, int page, int place, int64_t t)
{
    uint16_t *const keep = g_fb;
    const int cur = s_cur, was = s_rd.page;
    const sky_t sky = s_sky, sky_to = s_sky_to;
    g_fb = buf;
    tfd_screen();
    if (place != s_cur) {
        s_cur = place;
        sky_target(&s_wx[place], &s_pl[place], unix_now());
        s_sky = s_sky_to;
    }
    s_rd.page = page;
    rd_page(page, t);
    s_rd.page = was;
    s_cur = cur;
    s_sky = sky;
    s_sky_to = sky_to;
    g_fb = keep;
    tfd_screen();
}

// ---------------------------------------------------------------- the slide to another page or place
static void rd_slide_free(void)
{
    heap_caps_free(s_rd.first);
    heap_caps_free(s_rd.second);
    s_rd.first = s_rd.second = NULL;
    s_rd.slide = false;
    s_rd.off = 0;
}
static void rd_mark_now(void)
{
    if (s_rd.page != RP_NOW && s_cur < s_npl && s_wx[s_cur].fetched) {
        s_rd.mark = rd_item_deg(s_rd.page, &s_wx[s_cur], unix_now(), s_rd.sel[s_rd.page]);
    }
}
static void rd_arrive(void)
{
    const bool there = s_rd.to != 0;
    const int page = s_rd.to_page, place = s_rd.to_place;
    rd_slide_free();
    bands_reset();
    if (!there) {
        return;
    }
    s_rd.page = page;
    if (place != s_cur) {
        go_place(place, 0);
        sky_target(&s_wx[place], &s_pl[place], unix_now());
        s_sky = s_sky_to;
    }
    rd_mark_now();
}
// dir 1 = the page below or the place at the right (the finger goes up or to the left); false = there is none
static bool rd_slide_begin(bool vert, int dir)
{
    const int page = vert ? s_rd.page + dir : s_rd.page;
    const int place = vert ? s_cur : s_cur + (dir);
    if (s_cur >= s_npl || page < 0 || page >= RP_N || place < 0 || place >= s_npl) {
        return false;
    }
    if (page != RP_NOW && !s_wx[place].fetched) {
        return false;
    }
    rd_slide_free();
    const size_t n = (size_t)W * H * 2;
    uint16_t *here = heap_caps_malloc(n, MALLOC_CAP_SPIRAM), *other = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    s_rd.first = dir > 0 ? here : other;
    s_rd.second = dir > 0 ? other : here;
    s_rd.to_page = page;
    s_rd.to_place = place;
    s_rd.vert = vert;
    s_rd.lim = (float)(dir > 0 ? -(vert ? H : W) : vert ? H : W);
    s_rd.to = 0;
    s_rd.vel = 0;
    s_rd.slide = true;
    if (!here || !other) {  // (no memory: the other page at once)
        s_rd.to = s_rd.lim;
        rd_arrive();
        return false;
    }
    const int64_t t = ms_now();
    const float mark = s_rd.mark;
    rd_page_into(here, s_rd.page, s_cur, t);
    if (page != RP_NOW) {
        s_rd.mark = rd_item_deg(page, &s_wx[place], unix_now(), s_rd.sel[page]);
    }
    rd_page_into(other, page, place, t);
    s_rd.mark = mark;
    return true;
}
static void rd_go(int page)  // (to the next page, with no finger)
{
    if (rd_slide_begin(true, page > s_rd.page ? 1 : -1)) {
        s_rd.to = s_rd.lim;
    }
}

// ---------------------------------------------------------------- the touch
static void rd_choose(int i)
{
    const int page = s_rd.page;
    const int n = rd_count(page, &s_wx[s_cur], unix_now());
    i = page == RP_HOURS ? (i < 0 ? 0 : i >= n ? n - 1 : i) : (i % n + n) % n;
    if (i != s_rd.sel[page]) {
        s_rd.sel[page] = i;
        sfx_tone(1400, 1400, 6, W_SINE, 8);
    }
}
static void rd_tap(int x, int y)
{
    if (s_rd.page == RP_NOW) {
        const bool data = s_cur < s_npl && s_wx[s_cur].fetched;
        sfx_play(SFX_CLICK);
        if (y < Y(140)) {
            s_sc = SC_PLACES;
        } else if (data) {
            rd_go(RP_HOURS);
        } else if (s_cur < s_npl) {
            update_now();
        }
        return;
    }
    const int64_t now = unix_now();
    const wx_t *w = &s_wx[s_cur];
    if (!rd_on_ring(x, y)) {
        rd_choose(s_rd.page == RP_HOURS && s_rd.sel[RP_HOURS] < 12 ? 12 : 0);
        return;
    }
    int a, b, best = 0;
    float near = 1e9f;
    rd_window(s_rd.page, w, now, &a, &b);
    for (int i = a; i < b; i++) {
        const float d = fabsf(rd_way(rd_deg(x, y), rd_item_deg(s_rd.page, w, now, i)));
        if (d < near) {
            near = d;
            best = i;
        }
    }
    rd_choose(best);
}
// the first move of a touch: along the ring, to another page or place, or a pull
static int rd_way_of(int dx, int dy)
{
    const float rx = (float)(s_rd.x0 - X(233)), ry = (float)(s_rd.y0 - Y(233));
    if (s_rd.page != RP_NOW && rd_on_ring(s_rd.x0, s_rd.y0) && fabsf(ry * dx - rx * dy) > fabsf(rx * dx + ry * dy)) {
        s_rd.turn = 0;
        return RT_TURN;
    }
    const bool vert = abs(dy) >= abs(dx);
    if (vert && dy > 0 && s_rd.page == RP_NOW) {
        return s_cur < s_npl ? RT_PULL : RT_DEAD;
    }
    return rd_slide_begin(vert, (vert ? dy : dx) < 0 ? 1 : -1) ? RT_SLIDE : RT_DEAD;
}
static void rd_move(const input_event_t *ev)
{
    const int dx = ev->x - s_rd.x0, dy = ev->y - s_rd.y0;
    if (s_rd.touch == RT_WAIT) {
        if (dx * dx + dy * dy < 144) {
            return;
        }
        input_tap_cancel();
        s_rd.touch = rd_way_of(dx, dy);
    }
    if (s_rd.touch == RT_TURN) {
        const float st = rd_step(s_rd.page, &s_wx[s_cur]);
        s_rd.turn += rd_way(rd_deg(s_rd.lx, s_rd.ly), rd_deg(ev->x, ev->y));
        while (fabsf(s_rd.turn) >= st) {
            const int k = s_rd.turn > 0 ? 1 : -1;
            s_rd.turn -= k * st;
            rd_choose(s_rd.sel[s_rd.page] + k);
        }
    } else if (s_rd.touch == RT_SLIDE) {
        const float p = (float)(s_rd.vert ? dy : dx), dt = (float)(ev->t_ms - s_rd.lt);
        const float l = s_rd.lim, o = p * l < 0 ? 0 : fabsf(p) > fabsf(l) ? l : p;
        if (dt > 0) {
            s_rd.vel = 0.6f * s_rd.vel + 0.4f * (o - s_rd.off) / dt;
        }
        s_rd.off = o;
    } else if (s_rd.touch == RT_PULL) {
        s_rd.pull = dy > 0 ? (float)dy : 0;
    }
}
static void rd_input(const input_event_t *ev)
{
    f466_layout();
    if (ev->kind == IN_DOWN) {
        if (s_rd.slide) {  // (the slide ends at once)
            rd_arrive();
        }
        s_rd.touch = RT_WAIT;
        s_rd.x0 = ev->x;
        s_rd.y0 = ev->y;
    } else if (ev->kind == IN_MOVE && s_rd.touch != RT_NONE) {
        rd_move(ev);
    } else if (ev->kind == IN_UP) {
        const int touch = s_rd.touch;
        s_rd.touch = RT_NONE;
        if (touch == RT_WAIT) {
            s_eat_tap = true;
            rd_tap(ev->x, ev->y);
        } else if (touch == RT_SLIDE && s_rd.slide) {
            s_rd.to = page_slide_goes(s_rd.off, 0, s_rd.lim, s_rd.vel) ? s_rd.lim : 0;
        } else if (touch == RT_PULL && s_rd.pull > RD_PULL) {
            update_now();
            sfx_tone(500, 800, 50, W_SINE, 20);
        }
        s_rd.pull = 0;
    }
    s_rd.lx = ev->x;
    s_rd.ly = ev->y;
    s_rd.lt = ev->t_ms;
}

// ---------------------------------------------------------------- the lists
// the rows: the places and ADD A PLACE; or the search and the cities (the answer of a search: only its places)
static int rd_rows(void)
{
    return list_rows() + (s_sc == SC_PLACES ? 1 : 0);
}
static void rd_list_open(void)
{
    ccl_open(&s_rd.list, rd_rows(), px(RD_LIST_H), Y(96), Y(446), s_sc == SC_PLACES ? s_cur : 0);
    s_rd.list_sc = s_sc;
    s_rd.list_results = s_results;
}
static bool rd_list_on(void)
{
    return s_rd.list_sc == s_sc && s_rd.list_results == s_results;
}
static void rd_list_input(const input_event_t *ev)
{
    f466_layout();
    if (!rd_list_on()) {
        return;
    }
    ccl_t *l = &s_rd.list;
    const int r = ccl_input(l, ev);
    if (r == CCL_SWIPE_R || (r == CCL_TAP && l->tap_y < l->top)) {
        sfx_play(SFX_BACK);
        list_back();
    } else if (r == CCL_TAP && l->tap_row >= 0) {
        sfx_play(SFX_CLICK);
        if (s_sc == SC_PLACES && l->tap_row == s_npl) {
            add_open();
        } else {
            list_pick(l->tap_row);
        }
        s_rd.page = s_sc == SC_PLACE ? RP_NOW : s_rd.page;
    } else if (r == CCL_LONG && s_sc == SC_PLACES && l->tap_row >= 0 && l->tap_row < s_npl) {
        place_remove(l->tap_row);
        sfx_tone(600, 300, 90, W_SINE, 26);
    }
}
// a sign at the end of a row of the cities: + or a tick (the place is in the list)
static void rd_sign(float x, float y, bool have)
{
    const float k = s_k;
    const uint16_t c = theme_role(THEME_R_GOLD);
    if (have) {
        tfd_line(x - 8 * k, y, x - 2 * k, y + 6 * k, 3 * k, c, 256);
        tfd_line(x - 2 * k, y + 6 * k, x + 9 * k, y - 7 * k, 3 * k, c, 256);
    } else {
        tfd_line(x - 8 * k, y, x + 8 * k, y, 3 * k, c, 256);
        tfd_line(x, y - 8 * k, x, y + 8 * k, 3 * k, c, 256);
    }
}
static void rd_row(int r)
{
    const ccl_t *l = &s_rd.list;
    const int y = ccl_row_y(l, r), h = l->rh - px(8), cy = y + h / 2;
    if (y + h <= l->top || y >= l->bot) {
        return;
    }
    int x, w;
    ccl_row_box(l, y, h, px(16), &x, &w);
    f466_box(x, y, w, h, h / 2, r == ccl_focus(l) ? THEME_GLASS_KEY : THEME_GLASS_CARD);
    const uint16_t txt = theme_role(THEME_R_TEXT), dim = theme_role(THEME_R_TEXT_2);
    const int in = px(30);
    if (s_sc == SC_PLACES ? r == s_npl : !s_results && r == 0) {  // ADD A PLACE, SEARCH
        const char *t = s_sc == SC_PLACES ? T_ADD : T_SEARCH;
        tfd_text_c(&KF_TEXT, x + w / 2, cy + KF_TEXT.asc / 2, t, theme_role(THEME_R_GOLD), w - 2 * in);
        return;
    }
    const char *name, *sub = "";
    float end = NAN;
    bool have = false;
    if (s_sc == SC_PLACES) {
        const place_t *pl = &s_pl[r];
        const wx_t *d = &s_wx[r];
        name = pl->name;
        sub = pl->here ? T_MYPLACE : pl->sub;
        if (w < px(230)) {  // (at the rim: only the name)
            tfd_text_c(&WK_COND, x + w / 2, cy + px(7), name, dim, w - px(14));
            return;
        }
        end = d->fetched ? d->t : NAN;
        if (d->fetched) {
            wicon(icon_of(d->code, sun_elev(pl->lat, pl->lon, unix_now()) > -0.8f), 48, x + px(38), cy);
        }
    } else if (s_results) {
        name = s_res[r].name;
        sub = s_res[r].sub;
        have = place_find(s_res[r].lat, s_res[r].lon) >= 0;
    } else {
        const preset_t *p = &PRESETS[r - 1];
        name = p->name;
        have = place_find(p->lat, p->lon) >= 0;
    }
    if (w < px(170)) {
        tfd_text_c(&WK_COND, x + w / 2, cy + px(7), name, dim, w - px(14));
        return;
    }
    const int a = s_sc == SC_PLACES ? px(68) : in, b = px(s_sc == SC_PLACES ? 78 : 54);  // (the room at the two sides)
    const int x0 = x + a, x1 = x + w - b;
    const bool two = sub[0] != 0;
    text_at(tfd_pick(&WK_PLACE, &WK_COND, name, x1 - x0), x0, x1, cy + px(two ? 1 : 7), name,
            s_sc == SC_PLACES && r == s_cur ? theme_role(THEME_R_GOLD) : txt);
    if (two) {
        text_at(&WK_TEXT, x0, x1, cy + px(20), sub, dim);
    }
    const int ex = x + w - b / 2;
    if (s_sc != SC_PLACES) {
        rd_sign((float)ex, (float)cy, have);
    } else if (!isnan(end)) {
        char t[12];
        t_str(t, sizeof t, end);
        mf_text_c(&WF_MID, ex, cy + px(11), t, txt, 255, 0);
    }
}
static void rd_lists(int64_t t)
{
    if (!rd_list_on()) {
        rd_list_open();
    }
    ccl_t *l = &s_rd.list;
    if (l->n != rd_rows()) {
        ccl_set_n(l, rd_rows());
    }
    const uint16_t bg = theme_role(THEME_R_BG);
    tfd_rect(0, 0, W, H, bg, 256);
    for (int r = 0; r < l->n; r++) {
        rd_row(r);
    }
    tfd_rect(0, 0, W, l->top, bg, 256);
    tfd_rect(0, l->bot, W, H - l->bot, bg, 256);
    const char *title = s_sc == SC_PLACES ? T_PLACES : s_results ? T_SEARCH : T_ADD;
    rd_text(&KF_TEXT, 62, title, theme_role(THEME_R_GOLD), 230);
    if (s_sc == SC_PLACES && s_npl > 1) {
        rd_text(&KF_LABEL, 84, T_HOLD, theme_role(THEME_R_TEXT_2), 290);
    }
    if (s_sc == SC_ADD && s_searching) {
        spinner(X(233), Y(215), px(22), t, C_TEXT);
        rd_text(&KF_TEXT, 280, T_SEARCHING, theme_role(THEME_R_TEXT_2), 300);
    }
}

// ---------------------------------------------------------------- the hooks
static void rd_enter(void)
{
    memset(&s_rd, 0, sizeof s_rd);
    s_rd.list_sc = -1;
    f466_layout();
    s_skw = W;
    s_skh = H;
}
// true: something moves (update() does not wait)
static bool rd_update(int64_t t, float dt)
{
    f466_layout();
    if (s_sc == SC_PLACES || s_sc == SC_ADD) {
        ccl_update(&s_rd.list, t);
        return s_rd.list.touch || ks_moving(&s_rd.list.ks);
    }
    s_rd.list_sc = -1;
    if (s_rd.slide && s_rd.touch != RT_SLIDE) {
        s_rd.off += (s_rd.to - s_rd.off) * (1 - expf(-16 * dt));
        if (fabsf(s_rd.to - s_rd.off) < 1.5f) {
            rd_arrive();
        }
    }
    const bool data = s_cur < s_npl && s_wx[s_cur].fetched;
    if (!data) {
        s_rd.page = s_rd.slide ? s_rd.page : RP_NOW;
        return s_rd.slide;
    }
    if (t - s_touch_ms > RD_REST) {
        memset(s_rd.sel, 0, sizeof s_rd.sel);
    }
    if (s_rd.page != RP_NOW) {
        const int n = rd_count(s_rd.page, &s_wx[s_cur], unix_now());
        if (s_rd.sel[s_rd.page] >= n) {
            s_rd.sel[s_rd.page] = 0;
        }
        const float want = rd_item_deg(s_rd.page, &s_wx[s_cur], unix_now(), s_rd.sel[s_rd.page]);
        const float d = rd_way(s_rd.mark, want);
        s_rd.mark = fabsf(d) < 1 ? want : rd_norm(s_rd.mark + d * (1 - expf(-18 * dt)));
        return s_rd.slide || s_rd.touch != RT_NONE || s_rd.mark != want;
    }
    return s_rd.slide || s_rd.touch != RT_NONE;
}
static void rd_render(int64_t t)
{
    f466_layout();
    if (s_sc != SC_PLACE) {
        rd_lists(t);
    } else if (s_rd.slide) {
        const int full = s_rd.vert ? H : W, o = (int)s_rd.off + (s_rd.lim < 0 ? full : 0);
        (s_rd.vert ? page_slide_draw_v : page_slide_draw)(s_rd.first, s_rd.second, o);
    } else {
        rd_page(s_rd.page, t);
    }
    draw_toast(Y(s_sc == SC_PLACE ? 356 : 420));
}
