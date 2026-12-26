#pragma once
// THE LCD FACES of the home (watchface_face.c includes this file, after clockfaces.h): both are drawn as a dark LCD, with
// 7-segment figures whose unlit segments show faintly, in the colours of the active theme.
// - DIGITAL of the theme LCD NIGHT: the time, the seconds, and the rows of the other DIGITAL.
// - COMPUTER, in each theme: the load of the computer that is linked to the board (media_hub.h: media_pc_load()). Four
//   scales on the rim: the processor and a GPU at the top, the memory and a second GPU at the bottom; the thin scale inside
//   is the memory of a GPU. In the middle: the disks.
#include "media_hub.h"
#include "tfn/theme.h"

#define WFL_SEGS      20    // the segments of a scale
#define WFL_HOT_C     95    // degrees C: a warning (the processor, a GPU; a laptop works at 90)
#define WFL_DISK_C    70    // the same for a disk
#define WFL_FULL_PCT  90    // a memory or a disk that is nearly full: a warning
#define WFL_DISK_ROWS 2     // the disks at the same time
#define WFL_DISK_MS   6000  // more disks: the next ones after this time

static uint16_t wfl_col(int role)
{
    return cwf_nc(theme_role(role));
}
static uint16_t wfl_warn(bool warn, uint16_t c)
{
    return warn ? wfl_col(THEME_R_WARN) : c;
}

// a part of a ring from the angle a0 to a1 (from 12, clockwise), between the radii r0 and r1
static void wfl_seg(float a0, float a1, float r0, float r1, uint16_t c)
{
    const float p[8] = {cwf_x(a0, r0), cwf_y(a0, r0), cwf_x(a1, r0), cwf_y(a1, r0),
                        cwf_x(a1, r1), cwf_y(a1, r1), cwf_x(a0, r1), cwf_y(a0, r1)};
    tfd_poly(p, 4, c, 256);
}

// a number in a field of n digits that ends at x1, with its unlit segments (v < 0: only these)
static void wfl_num(float x1, float y, float w, float h, int n, int v, uint16_t ink)
{
    for (int i = 0; i < n; i++, v = v >= 10 ? v / 10 : -1) {
        const float x = x1 - w - (float)i * w * 1.28f;
        seg7(x, y, w, h, w * 0.2f, 0x7F, wfl_col(THEME_R_TRACK), 256);
        seg7(x, y, w, h, w * 0.2f, SEG7[v < 0 ? 10 : v % 10], ink, 256);
    }
}

// ---------------------------------------------------------------- DIGITAL of LCD NIGHT
static void wfl_digital(const cwf_in_t *f)
{
    cwf__begin(f);
    const float R = (float)cwf_R, w = R * 0.24f, h = R * 0.48f, top = cwf_cy - R * 0.26f, t = w * 0.2f;
    const uint16_t bg = wfl_col(THEME_R_BG), ink = wfl_col(THEME_R_TEXT), dim = wfl_col(THEME_R_TEXT_2);
    const uint16_t ghost = wfl_col(THEME_R_TRACK), acc = cwf_nc(f->accent);
    gfx_fill(bg);
    for (int i = 0; i < 60 && f->secs; i++) {  // (with no time of day yet: only the mark of the second now)
        const float a = (float)i * CWF_TAU / 60;
        wfl_seg(a - 0.036f, a + 0.036f, R * 0.965f, R * (i % 5 ? 0.92f : 0.89f),
                (f->ok ? i <= f->s : i == f->s) ? acc : ghost);
    }
    cwf_status(f, cwf_cx, cwf_cy - R * 0.62f, dim, bg, true);
    tfd_text_c(&KF_NAME, cwf_cx, (int)(cwf_cy - R * 0.38f), f->date, dim, (int)(R * 1.5f));
    const int hh = f->h24 ? f->h : (f->h + 11) % 12 + 1;
    const int dg[4] = {hh >= 10 || f->h24 ? hh / 10 : 10, hh % 10, f->mi / 10, f->mi % 10};
    for (int i = 0; i < 4; i++) {
        const float x = cwf_cx + (i < 2 ? -R * 0.67f : R * 0.12f) + (float)(i % 2) * w * 1.28f;
        seg7(x, top, w, h, t, 0x7F, ghost, 256);
        seg7(x, top, w, h, t, f->ok ? SEG7[dg[i]] : 0x40, ink, 256);
    }
    for (int i = 0; i < 2; i++) {
        const float y = top + h * (i ? 0.66f : 0.27f);
        tfd_rect((int)(cwf_cx - t / 2 + (top + h - y) * SEG_SLANT), (int)y, (int)t, (int)t, ink, 256);
    }
    if (f->ok && !f->h24) {
        tfd_text_l(&KF_LABEL, (int)(cwf_cx + R * 0.14f), (int)(cwf_cy + R * 0.40f), f->h < 12 ? "AM" : "PM", dim,
                   (int)R);
    }
    if (f->secs) {
        const float sw = R * 0.085f;
        wfl_num(cwf_cx + sw * 1.14f, cwf_cy + R * 0.29f, sw, sw * 1.9f, 2, f->ok ? f->s : -1, acc);
        if (f->ok && f->s < 10) {
            seg7(cwf_cx - sw * 1.14f, cwf_cy + R * 0.29f, sw, sw * 1.9f, sw * 0.2f, SEG7[0], acc, 256);
        }
    }
    if (f->alarm[0]) {
        const int in = 24 * gfx_w / 466, lw = ui_text_w(&KF_LABEL, f->alarm) + in;
        cwf_bell(cwf_cx - lw / 2 + in / 3, (int)(cwf_cy + R * 0.55f), R / 233, f->armed ? acc : dim);
        tfd_text_l(&KF_LABEL, cwf_cx - lw / 2 + in, (int)(cwf_cy + R * 0.59f), f->alarm, f->armed ? ink : dim,
                   (int)(R * 1.5f));
    }
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(cwf_cy + R * 0.72f), f->foot, dim, (int)R);
}

// ---------------------------------------------------------------- COMPUTER
// the scale of the place q (0, 1 = the top, 2, 3 = the bottom; an odd place is at the right): from the side to the top or
// the bottom
static void wfl_scale(int q, float r0, float r1, int pct, uint16_t c)
{
    const float side = q % 2 ? CWF_PI / 2 : -CWF_PI / 2, way = (q % 2) == (q / 2) ? 1.0f : -1.0f;
    const float gap = 0.085f, step = (CWF_PI / 2 - 2 * gap) / WFL_SEGS;
    const int lit = pct <= 0 ? 0 : 1 + pct * (WFL_SEGS - 1) / 100;
    for (int i = 0; i < WFL_SEGS; i++) {
        const float a = gap + (float)i * step;
        wfl_seg(side + way * a, side + way * (a + step * 0.72f), r0, r1, i < lit ? c : wfl_col(THEME_R_TRACK));
    }
}
static void wfl_gauge(int q, const pc_gauge_t *g, uint16_t acc)
{
    const float R = (float)cwf_R, x = cwf_cx + (q % 2 ? R : -R) * 0.36f;
    const bool here = g->name[0] != 0, gpu = q % 2, hot = g->temp >= WFL_HOT_C;
    const bool full = gpu ? g->mem >= WFL_FULL_PCT : q == 2 && g->pct >= WFL_FULL_PCT;
    const uint16_t ink = wfl_col(THEME_R_TEXT), dim = wfl_col(THEME_R_TEXT_2);
    wfl_scale(q, R * 0.965f, R * 0.85f, here ? g->pct : 0, wfl_warn(full && !gpu, acc));
    if (gpu) {
        wfl_scale(q, R * 0.82f, R * 0.785f, here ? g->mem : 0, wfl_warn(full, dim));
    }
    // the name is at the rim, the line with the details at the middle
    const float w = R * 0.115f, h = R * 0.225f, y = cwf_cy + (q / 2 ? R * 0.27f : -R * 0.495f);
    const float cap = KF_LABEL.asc, rim = q / 2 ? cwf_cy + R * 0.56f + cap : cwf_cy - R * 0.56f;
    const float mid = q / 2 ? cwf_cy + R * 0.21f : cwf_cy - R * 0.21f + cap;
    wfl_num(x + w * 1.5f, y, w, h, 3, here ? g->pct : -1, ink);
    if (!here) {
        return;
    }
    tfd_text_l(&KF_LABEL, (int)(x + w * 1.95f), (int)(y + h), "%", dim, (int)R);
    tfd_text_c(&KF_LABEL, (int)(x + (q % 2 ? -R : R) * 0.03f), (int)rim, g->name, dim, (int)(R * 0.5f));
    char t[12] = "";
    if (g->temp >= 0) {
        snprintf(t, sizeof t, "%d C", g->temp);
    }
    const int gap = t[0] && g->text[0] ? (int)(R * 0.07f) : 0;
    const int wt = ui_text_w(&KF_LABEL, t), left = (int)x - (wt + gap + ui_text_w(&KF_LABEL, g->text)) / 2;
    tfd_text_l(&KF_LABEL, left, (int)mid, t, wfl_warn(hot, ink), (int)R);
    tfd_text_l(&KF_LABEL, left + wt + gap, (int)mid, g->text, wfl_warn(full, dim), (int)R);
}
static void wfl_disk(const pc_disk_t *d, float y, uint16_t acc)
{
    const float R = (float)cwf_R, x0 = cwf_cx - R * 0.34f, w = R * 0.68f, h = R * 0.05f, step = w / WFL_SEGS;
    const uint16_t dim = wfl_col(THEME_R_TEXT_2), ink = wfl_col(THEME_R_TEXT);
    const bool full = d->pct >= WFL_FULL_PCT;
    const int base = (int)(y + KF_LABEL.asc / 2.0f), lit = d->pct <= 0 ? 0 : 1 + d->pct * (WFL_SEGS - 1) / 100;
    tfd_text_r(&KF_LABEL, (int)(x0 - R * 0.05f), base, d->name, dim, (int)(R * 0.44f));
    for (int i = 0; i < WFL_SEGS; i++) {
        tfd_rect((int)(x0 + (float)i * step), (int)(y - h / 2), (int)(step * 0.72f), (int)h,
                 i < lit ? wfl_warn(full, acc) : wfl_col(THEME_R_TRACK), 256);
    }
    char t[16];
    snprintf(t, sizeof t, "%d%%", d->pct);
    tfd_text_l(&KF_LABEL, (int)(x0 + w + R * 0.03f), base, t, wfl_warn(full, ink), (int)R);
    if (d->temp >= 0) {
        snprintf(t, sizeof t, "%d C", d->temp);
        tfd_text_l(&KF_LABEL, (int)(x0 + w + R * 0.22f), base, t, wfl_warn(d->temp >= WFL_DISK_C, dim), (int)R);
    }
}
static void wfl_computer(const cwf_in_t *f, int64_t now)
{
    cwf__begin(f);
    const float R = (float)cwf_R;
    const uint16_t acc = cwf_nc(f->accent);
    pc_load_t l;
    const bool ok = media_pc_load(&l, now);
    gfx_fill(wfl_col(THEME_R_BG));
    static const pc_gauge_t NONE = {.pct = -1, .mem = -1, .temp = -1};
    for (int q = 0; q < PC_GAUGES; q++) {
        wfl_gauge(q, ok ? &l.gauge[q] : &NONE, acc);
    }
    if (!ok) {
        tfd_text_c(&KF_NAME, cwf_cx, (int)(cwf_cy + KF_NAME.asc / 2), "NO COMPUTER", wfl_col(THEME_R_TEXT_2),
                   (int)(R * 1.4f));
        return;
    }
    const int pages = (l.disks + WFL_DISK_ROWS - 1) / WFL_DISK_ROWS;
    const int from = pages ? (int)(now / WFL_DISK_MS % pages) * WFL_DISK_ROWS : 0;
    const int rows = l.disks - from < WFL_DISK_ROWS ? l.disks - from : WFL_DISK_ROWS;
    for (int i = 0; i < rows; i++) {
        wfl_disk(&l.disk[from + i], cwf_cy + ((float)i - (float)(rows - 1) / 2) * R * 0.115f, acc);
    }
}
