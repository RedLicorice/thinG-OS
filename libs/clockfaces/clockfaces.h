#pragma once
// clockfaces: the watch faces of a round panel, for the home of the watch (main/watchface.c) and for the FACE page of
// the CLOCK app. One header with static functions: each source file that includes it has its own copy (no ABI names).
// Include tfdraw/tfdraw.h and interfont/ck_fonts.inc before it. The task: the task that draws the frame. The memory:
// the caller gives the target (g_fb and tfd_screen(): gfx_w x gfx_h).
//
// - DIGITAL: the big time, the date, the next alarm, a line under it, the seconds on the rim.
// - RETRO LCD: an 80s digital watch of our own design: a dark resin case with the names of its four keys, a plate with
//   two stripes, a grey-green reflective LCD with 7-segment digits (the unlit segments show faintly), the day, the
//   date, the seconds, a bell when an alarm is armed, CHR while the stopwatch runs.
// - CHRONOGRAPH: an analog chronograph: a black bezel with a tachymeter scale, batons, the hour and minute hands, three
//   small dials (the running seconds at 9, a 30-minute counter at 3, a 12-hour counter at 6), a date window at 4:30.
//   The central seconds hand and the two counters show the stopwatch of the CLOCK app.
//
// Use: fill cwf_in_t, then cwf_still() (the case, the dial: slow, about 1 s; the caller keeps the picture) and
// cwf_moving() over it (the hands, the lit segments); DIGITAL has no still part: cwf_digital().
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tfn/gfx.h"
#include "tfn/kfont.h"
#include "tfn/mfont.h"
#include "tfn/uikit.h"

#define CWF_PI  3.14159265f
#define CWF_TAU 6.2831853f
// the colours of the faces as their designs have them (cwf_in_t.accent)
#define CWF_ACC_DIGITAL rgb(255, 150, 90)
#define CWF_ACC_RETRO   rgb(214, 52, 40)
#define CWF_ACC_CHRONO  rgb(240, 74, 45)

// what a face shows (the caller fills all of it for each frame)
typedef struct {
    int h, mi, s, mo, d, wd;  // the local time (wd: 0 = Sunday)
    float frac;               // the part of the second, 0 .. 1
    bool ok;                  // the time is known
    bool h24, night;          // the hours; the dim red of NIGHT MODE
    bool armed;               // an alarm is armed
    bool sw_run;              // the stopwatch runs
    uint32_t sw_ms;           // its time (ms)
    int light_ms;             // RETRO LCD: the light goes off after this time (0 = off)
    uint16_t accent;          // the colour of the stripes, the chrono hands, the lit seconds
    bool secs;                // DIGITAL: the seconds
    char date[96];            // DIGITAL: the line over the time
    char alarm[96];           // DIGITAL: the next alarm ("" = no line)
    char foot[64];            // DIGITAL: the line under it ("" = none)
    bool status;              // the icons: the notices, the phone, the WiFi, the battery
    int unread, kept;         // the notices that are not read, all of them
    bool phone, charging;     // the iPhone is linked; the battery charges
    int wifi, batt;           // the bars of the WiFi (0 = none), the battery in % (-1 = none)
} cwf_in_t;

static int cwf_R, cwf_cx, cwf_cy;  // the radius and the middle of the frame
static bool cwf_night;             // NIGHT MODE for the colours of this frame

// a colour of the frame (NIGHT MODE: a dim red of the same light, no blue light at night)
static uint16_t cwf_nc(uint16_t c)
{
    if (!cwf_night) {
        return c;
    }
    int r, g, b;
    tfd_unrgb(c, &r, &g, &b);
    const int l = (r * 3 + g * 6 + b) / 10;
    return tfd_rgb(l * 62 / 100, l * 12 / 100, l * 6 / 100);
}
#define CWF_BG    cwf_nc(rgb(0, 0, 0))  // (true black: the AMOLED pixels are off)
#define CWF_TEXT  cwf_nc(rgb(236, 240, 246))
#define CWF_DIM   cwf_nc(rgb(124, 138, 158))
#define CWF_FAINT cwf_nc(rgb(66, 78, 96))
#define CWF_TRACK cwf_nc(rgb(18, 20, 26))
#define CWF_TICK  cwf_nc(rgb(64, 66, 72))  // (a mark that is not lit yet)
#define CWF_WARN  cwf_nc(rgb(255, 120, 90))

static void cwf__begin(const cwf_in_t *f)
{
    cwf_R = cwf_cx = gfx_w / 2;
    cwf_cy = gfx_h / 2;
    cwf_night = f->night;
}
static inline float cwf_x(float a, float r)  // a = the angle from 12, clockwise
{
    return cwf_cx + fsin(a) * r;
}
static inline float cwf_y(float a, float r)
{
    return cwf_cy - fcos(a) * r;
}
static void cwf_tick(float cx, float cy, float a, float r0, float r1, float w, uint16_t c, int al)
{
    tfd_line(cx + fsin(a) * r0, cy - fcos(a) * r0, cx + fsin(a) * r1, cy - fcos(a) * r1, w, c, al);
}
// a band from r0 (out) to r1 (in) in steps from the colour c0 to c1 (a soft relief)
static void cwf_metal(float r0, float r1, uint16_t c0, uint16_t c1)
{
    int n = (int)(r0 - r1);
    n = n < 1 ? 1 : n;
    for (int i = 0; i < n; i++) {
        tfd_ring(cwf_cx, cwf_cy, r0 - i, 1.4f, tfd_mix(c0, c1, i * 256 / n), 256);
    }
}
static void cwf_bell(int cx, int cy, float s, uint16_t c)
{
    tfd_disc((float)cx, cy - 1 * s, 5.5f * s, c, 256);
    tfd_rect(cx - (int)(5.5f * s), cy - (int)s, (int)(11 * s), (int)(5 * s), c, 256);
    tfd_rect(cx - (int)(7 * s), cy + (int)(4 * s), (int)(14 * s), (int)(2 * s), c, 256);
    tfd_disc((float)cx, cy + 7.5f * s, 1.6f * s, c, 256);
}

// ---------------------------------------------------------------- the icons of the status
// the icons in one row round cx, their middle at y: the notices (with the count of the unread ones), the phone, the
// WiFi and the battery with its number (all: a face with room) or the notices, the phone and the battery. A state that
// is not there takes no room.
static void cwf_status(const cwf_in_t *f, float cx, float y, uint16_t ink, uint16_t back, bool all)
{
    if (!f->status) {
        return;
    }
    const float u = cwf_R / 233.0f, gap = 13 * u;
    char cnt[16] = "", pct[16] = "";
    if (f->unread) {
        snprintf(cnt, sizeof cnt, "%d", f->unread > 99 ? 99 : f->unread);
    }
    if (all && f->batt >= 0) {
        snprintf(pct, sizeof pct, "%d%%", f->batt);
    }
    const float wn = f->kept ? 20 * u + (cnt[0] ? 5 * u + ui_text_w(&KF_LABEL, cnt) : 0) : 0,
                wp = f->phone ? 11 * u : 0;
    const float ww = all && f->wifi ? 22 * u : 0, bi = f->batt >= 0 ? 28 * u : 0;
    const float wb = bi + (pct[0] ? 5 * u + ui_text_w(&KF_LABEL, pct) : 0);
    const int n = (wn > 0) + (wp > 0) + (ww > 0) + (wb > 0);
    float x = cx - (wn + wp + ww + wb + gap * (n > 0 ? n - 1 : 0)) / 2;
    const int base = (int)(y + KF_LABEL.asc / 2.0f);
    if (wn > 0) {  // a speech bubble
        const uint16_t c = f->unread ? cwf_nc(f->accent) : ink;
        tfd_rrect((int)x, (int)(y - 9 * u), (int)(20 * u), (int)(14 * u), (int)(5 * u), c, 256);
        const float p[6] = {x + 4 * u, y + 3 * u, x + 11 * u, y + 3 * u, x + 4 * u, y + 10 * u};
        tfd_poly(p, 3, c, 256);
        if (!f->unread) {
            tfd_rrect((int)(x + 2 * u), (int)(y - 7 * u), (int)(16 * u), (int)(10 * u), (int)(3 * u), back, 256);
        }
        tfd_text_l(&KF_LABEL, (int)(x + 25 * u), base, cnt, c, 60);
        x += wn + gap;
    }
    if (wp > 0) {  // a phone
        tfd_rrect((int)x, (int)(y - 9 * u), (int)(11 * u), (int)(19 * u), (int)(3 * u), ink, 256);
        tfd_rect((int)(x + 2 * u), (int)(y - 6 * u), (int)(7 * u), (int)(12 * u), back, 256);
        x += wp + gap;
    }
    if (ww > 0) {  // the bars of the WiFi
        for (int i = 0; i < 4; i++) {
            const float h = (5 + 4 * i) * u;
            tfd_rect((int)(x + i * 6 * u), (int)(y + 9 * u - h), (int)(4 * u), (int)h, ink, i < f->wifi ? 256 : 70);
        }
        x += ww + gap;
    }
    if (wb > 0) {
        const uint16_t c = f->batt <= 15 && !f->charging ? CWF_WARN : ink;
        tfd_rrect((int)x, (int)(y - 7 * u), (int)(25 * u), (int)(14 * u), (int)(4 * u), c, 256);
        tfd_rect((int)(x + 26 * u), (int)(y - 3 * u), (int)(2 * u), (int)(6 * u), c, 256);
        tfd_rrect((int)(x + 2 * u), (int)(y - 5 * u), (int)(21 * u), (int)(10 * u), (int)(2 * u), back, 256);
        tfd_rect((int)(x + 4 * u), (int)(y - 3 * u), (int)(17 * u * f->batt / 100), (int)(6 * u),
                 f->charging ? cwf_nc(f->accent) : c, 256);  // (it charges: the level in the colour of the face)
        tfd_text_l(&KF_LABEL, (int)(x + 33 * u), base, pct, c, 80);
    }
}

// ---------------------------------------------------------------- the 7 segments
// the segments of each digit: a = 1 (top), b = 2, c = 4, d = 8 (bottom), e = 16, f = 32, g = 64 (middle); 10 = blank
static const uint8_t SEG7[11] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x00};
#define SEG_SLANT 0.09f  // (the digits lean to the right, as on an LCD)
// one segment from (x0, y0) to (x1, y1), thickness t: a hexagon with pointed ends. x: from the left of the box at bx;
// y: on the screen; the lean of the digits turns about the bottom of the box (bb).
static void seg_bar(float bx, float bb, float x0, float y0, float x1, float y1, float t, uint16_t c, int al)
{
    const float h = t / 2;
    float p[12];
    if (y0 == y1) {  // (across)
        const float q[12] = {x0, y0, x0 + h, y0 - h, x1 - h, y1 - h, x1, y1, x1 - h, y1 + h, x0 + h, y0 + h};
        memcpy(p, q, sizeof p);
    } else {  // (up and down)
        const float q[12] = {x0, y0, x0 + h, y0 + h, x1 + h, y1 - h, x1, y1, x1 - h, y1 - h, x0 - h, y0 + h};
        memcpy(p, q, sizeof p);
    }
    for (int i = 0; i < 6; i++) {
        p[2 * i] = bx + p[2 * i] + (bb - p[2 * i + 1]) * SEG_SLANT;
    }
    tfd_poly(p, 6, c, al);
}
// the segments of mask (SEG7[d] for a digit, 0x7F = all) in the box x, y, w, h, thickness t, in the colour c
static void seg7(float x, float y, float w, float h, float t, uint8_t mask, uint16_t c, int al)
{
    const float g = t * 0.18f, m = y + h / 2, b = y + h;  // (a small gap between the segments)
    const float l = t / 2, r = w - t / 2;
    if (mask & 1) {
        seg_bar(x, b, l + g, y + t / 2, r - g, y + t / 2, t, c, al);
    }
    if (mask & 2) {
        seg_bar(x, b, r, y + t / 2 + g, r, m - g, t, c, al);
    }
    if (mask & 4) {
        seg_bar(x, b, r, m + g, r, b - t / 2 - g, t, c, al);
    }
    if (mask & 8) {
        seg_bar(x, b, l + g, b - t / 2, r - g, b - t / 2, t, c, al);
    }
    if (mask & 16) {
        seg_bar(x, b, l, m + g, l, b - t / 2 - g, t, c, al);
    }
    if (mask & 32) {
        seg_bar(x, b, l, y + t / 2 + g, l, m - g, t, c, al);
    }
    if (mask & 64) {
        seg_bar(x, b, l + g, m, r - g, m, t, c, al);
    }
}

// ---------------------------------------------------------------- RETRO LCD
// the LCD window and its fields (parts of R from the middle)
typedef struct {
    float x, y, w, h;  // a box (px)
} rbox_t;
static rbox_t lcd_box(void)
{
    const float R = (float)cwf_R;
    return (rbox_t){cwf_cx - R * 0.70f, cwf_cy - R * 0.40f, R * 1.40f, R * 0.84f};
}
// the fields of the LCD: the 4 big digits, the 2 seconds, the 4 small digits of the date
static void lcd_fields(rbox_t *big, rbox_t *sec, rbox_t *date)
{
    const rbox_t L = lcd_box();
    const float R = (float)cwf_R;
    *big = (rbox_t){L.x + R * 0.06f, L.y + R * 0.27f, R * 0.18f, R * 0.40f};  // (one digit; big_x() gives each place)
    *sec = (rbox_t){L.x + L.w - R * 0.30f, L.y + R * 0.47f, R * 0.105f, R * 0.20f};
    *date = (rbox_t){L.x + L.w - R * 0.50f, L.y + R * 0.07f, R * 0.085f, R * 0.15f};
}
static float big_x(const rbox_t *b, int i)  // (the colon is between the second and the third digit)
{
    return b->x + i * (float)cwf_R * 0.235f + (i >= 2 ? (float)cwf_R * 0.07f : 0);
}
#define LCD_INK   cwf_nc(rgb(22, 28, 20))
#define LCD_GHOST 16  // (the alpha of an unlit segment)
static void retro_still(const cwf_in_t *f)
{
    const float R = (float)cwf_R;
    tfd_rect(0, 0, gfx_w, gfx_h, CWF_BG, 256);
    // the case: a matte resin ring, four screws, the names of the keys at their places
    cwf_metal(R, R * 0.80f, cwf_nc(rgb(70, 72, 78)), cwf_nc(rgb(16, 17, 20)));
    tfd_ring(cwf_cx, cwf_cy, R * 0.80f, 2.0f, cwf_nc(rgb(8, 8, 9)), 256);
    for (int i = 0; i < 4; i++) {
        const float a = CWF_PI / 4 + i * CWF_PI / 2;
        tfd_disc(cwf_x(a, R * 0.905f), cwf_y(a, R * 0.905f), R * 0.035f, cwf_nc(rgb(120, 124, 132)), 256);
        cwf_tick(cwf_x(a, R * 0.905f), cwf_y(a, R * 0.905f), a + 0.6f, -R * 0.025f, R * 0.025f, 2.0f,
                 cwf_nc(rgb(40, 42, 46)), 256);
    }
    static const char *const KEYS[4] = {"LIGHT", "START", "MODE", "RESET"};
    static const float KA[4] = {-1.2f, 1.2f, -1.95f, 1.95f};  // (10, 2, 8 and 4 o'clock)
    for (int i = 0; i < 4; i++) {
        const float a = KA[i], x = cwf_x(a, R * 0.885f), y = cwf_y(a, R * 0.885f);
        tfd_text_c(&KF_LABEL, (int)x, (int)(y + KF_LABEL.asc * 0.4f), KEYS[i], cwf_nc(rgb(230, 232, 236)),
                   (int)(R * 0.4f));
        cwf_tick(cwf_cx, cwf_cy, a, R * 0.955f, R, 4.0f, cwf_nc(rgb(200, 60, 40)), 256);  // (the mark of the key)
    }
    // the plate: dark metal, two stripes, the legends over and under the LCD
    tfd_disc(cwf_cx, cwf_cy, R * 0.79f, cwf_nc(rgb(30, 32, 37)), 256);
    tfd_glow(cwf_cx, cwf_cy - R * 0.3f, R * 0.7f, cwf_nc(rgb(60, 64, 72)), 50);
    const rbox_t L = lcd_box();
    const float sy = L.y - R * 0.08f;
    tfd_rect((int)(cwf_cx - R * 0.62f), (int)sy, (int)(R * 1.24f), (int)(R * 0.022f), cwf_nc(rgb(40, 110, 210)), 256);
    tfd_rect((int)(cwf_cx - R * 0.56f), (int)(sy - R * 0.045f), (int)(R * 1.12f), (int)(R * 0.022f), cwf_nc(f->accent),
             256);
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(sy - R * 0.08f), "ALARM CHRONOGRAPH", cwf_nc(rgb(226, 228, 232)), (int)R);
    if (!f->status) {  // (the icons of the status take the place of the legend)
        tfd_text_c(&KF_LABEL, cwf_cx, (int)(L.y + L.h + R * 0.13f), "WATER RESIST", cwf_nc(rgb(150, 154, 162)), (int)R);
    }
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(L.y + L.h + R * 0.25f), "TFN", cwf_nc(f->accent), (int)R);
    // the LCD: a dark bevel, the grey-green glass a little lighter at the top, a soft shine
    const int rr = (int)(R * 0.11f);
    tfd_rrect((int)L.x - 6, (int)L.y - 6, (int)L.w + 12, (int)L.h + 12, rr + 6, cwf_nc(rgb(6, 6, 7)), 256);
    tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)L.h, rr, cwf_nc(rgb(150, 162, 136)), 256);
    for (int i = 0; i < 12; i++) {
        tfd_rrect((int)L.x + 2, (int)(L.y + 2 + i * L.h / 24), (int)L.w - 4, (int)(L.h / 2 - i * L.h / 24), rr,
                  cwf_nc(rgb(196, 206, 182)), 10);
    }
    tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)(R * 0.03f), rr / 2, cwf_nc(rgb(60, 66, 56)), 70);  // (the shadow)
    // the unlit segments of all the fields, and the colon
    rbox_t big, sec, date;
    lcd_fields(&big, &sec, &date);
    const uint16_t ghost = LCD_INK;
    for (int i = 0; i < 4; i++) {
        seg7(big_x(&big, i), big.y, big.w, big.h, big.w * 0.22f, 0x7F, ghost, LCD_GHOST);
    }
    for (int i = 0; i < 2; i++) {
        seg7(sec.x + i * sec.w * 1.25f, sec.y, sec.w, sec.h, sec.w * 0.24f, 0x7F, ghost, LCD_GHOST);
    }
    for (int i = 0; i < 4; i++) {
        seg7(date.x + i * date.w * 1.3f + (i >= 2 ? date.w * 0.4f : 0), date.y, date.w, date.h, date.w * 0.24f, 0x7F,
             ghost, LCD_GHOST);
    }
}
// the lit parts of RETRO LCD (h, mi, s: the local time; light: the light is on)
static void retro_dynamic(const cwf_in_t *f)
{
    const float R = (float)cwf_R;
    const rbox_t L = lcd_box();
    const int h = f->h, mi = f->mi, ss = f->s, mo = f->mo, d = f->d;
    if (f->light_ms > 0) {  // (the light: a blue-green glow of the glass; the last 0.5 s fade)
        const int al = f->light_ms > 500 ? 150 : 150 * f->light_ms / 500;
        tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)L.h, (int)(R * 0.11f), cwf_nc(rgb(80, 210, 200)), al);
    }
    cwf_status(f, cwf_cx, L.y + L.h + R * 0.11f, cwf_nc(rgb(190, 194, 202)), cwf_nc(rgb(30, 32, 37)), false);
    const uint16_t ink = LCD_INK;
    rbox_t big, sec, date;
    lcd_fields(&big, &sec, &date);
    int hh = h;
    if (!f->h24) {
        hh = h % 12 ? h % 12 : 12;
    }
    const int dg[4] = {hh / 10 ? hh / 10 : (f->h24 ? 0 : 10), hh % 10, mi / 10, mi % 10};
    for (int i = 0; i < 4; i++) {
        seg7(big_x(&big, i), big.y, big.w, big.h, big.w * 0.22f, f->ok ? SEG7[dg[i]] : 0x40, ink, 256);
    }
    if (f->frac < 0.5f || !f->ok) {  // (the colon blinks: on in the first half of each second)
        const float sz = big.w * 0.22f, cx = (big_x(&big, 1) + big.w + big_x(&big, 2)) / 2 - sz / 2;
        const float lean = big.h * 0.25f * SEG_SLANT;
        tfd_rrect((int)(cx + lean), (int)(big.y + big.h * 0.30f), (int)sz, (int)sz, (int)(sz / 4), ink, 256);
        tfd_rrect((int)(cx - lean), (int)(big.y + big.h * 0.66f), (int)sz, (int)sz, (int)(sz / 4), ink, 256);
    }
    const int sd[2] = {ss / 10, ss % 10};
    for (int i = 0; i < 2; i++) {
        seg7(sec.x + i * sec.w * 1.25f, sec.y, sec.w, sec.h, sec.w * 0.24f, f->ok ? SEG7[sd[i]] : 0x40, ink, 256);
    }
    const int dd[4] = {mo / 10 ? mo / 10 : 10, mo % 10, d / 10, d % 10};
    for (int i = 0; i < 4; i++) {
        seg7(date.x + i * date.w * 1.3f + (i >= 2 ? date.w * 0.4f : 0), date.y, date.w, date.h, date.w * 0.24f,
             f->ok ? SEG7[dd[i]] : 0, ink, 256);
    }
    tfd_rect((int)(date.x + 2 * date.w * 1.3f - date.w * 0.05f), (int)(date.y + date.h / 2 - 1), (int)(date.w * 0.3f),
             3, ink, 256);  // (the dash between the month and the day)
    // the day, the indicators
    static const char *const D2[7] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    const int ty = (int)(date.y + date.h);
    tfd_text_l(&KF_BIG, (int)(L.x + R * 0.08f), ty, f->ok ? D2[f->wd % 7] : "", ink, (int)(R * 0.3f));
    if (!f->h24 && f->ok) {
        tfd_text_l(&KF_LABEL, (int)(big.x), (int)(big.y - R * 0.02f), h < 12 ? "AM" : "PM", ink, 40);
    }
    if (f->armed) {  // (an armed alarm: the bell)
        cwf_bell((int)(L.x + R * 0.44f), (int)(L.y + R * 0.13f), 1.2f * R / 233, ink);
    }
    if (f->sw_run) {
        tfd_text_l(&KF_LABEL, (int)(sec.x), (int)(big.y - R * 0.02f), "CHR", ink, 40);
    }
    if (f->h24) {
        tfd_text_l(&KF_LABEL, (int)(sec.x), (int)(sec.y + sec.h + R * 0.09f), "24H", ink, 40);
    }
}

// ---------------------------------------------------------------- CHRONOGRAPH
#define CH_SUB_D 0.40f  // the small dials: their distance from the middle (parts of R)
#define CH_SUB_R 0.20f  // their radius
static void ch_subdial(float x, float y, float r, int n, int big, const char *const *nums, int nn)
{
    const uint16_t ink = cwf_nc(rgb(214, 218, 226));
    tfd_disc(x, y, r, cwf_nc(rgb(28, 30, 34)), 256);
    for (int i = 1; i < 8; i++) {
        tfd_ring(x, y, r * i / 8.0f, 0.8f, cwf_nc(rgb(44, 46, 52)), 160);  // (the fine rings of the small dial)
    }
    tfd_ring(x, y, r, 2.0f, cwf_nc(rgb(150, 156, 168)), 256);
    for (int i = 0; i < n; i++) {
        cwf_tick(x, y, i * CWF_TAU / n, r * 0.94f, r * (i % big ? 0.84f : 0.74f), i % big ? 1.0f : 2.0f, ink, 240);
    }
    for (int i = 0; i < nn; i++) {
        const float a = (i + 1) * CWF_TAU / nn;
        tfd_text_c(&KF_LABEL, (int)(x + fsin(a) * r * 0.52f), (int)(y - fcos(a) * r * 0.52f + KF_LABEL.asc * 0.4f),
                   nums[i], ink, (int)r);
    }
}
static void chrono_still(const cwf_in_t *f)
{
    const float R = (float)cwf_R;
    tfd_rect(0, 0, gfx_w, gfx_h, CWF_BG, 256);
    // the bezel: black, a tachymeter scale (the speed for a time from 12: 3600 / the seconds)
    cwf_metal(R, R * 0.84f, cwf_nc(rgb(44, 46, 52)), cwf_nc(rgb(10, 10, 12)));
    static const int TACHY[] = {500, 400, 300, 250, 200, 175, 150, 125, 110, 100, 90, 80, 70, 65};
    const uint16_t w = cwf_nc(rgb(236, 238, 242));
    for (int i = 0; i < (int)(sizeof TACHY / sizeof TACHY[0]); i++) {
        const float a = 3600.0f / TACHY[i] * CWF_TAU / 60;
        char t[8];
        snprintf(t, sizeof t, "%d", TACHY[i]);
        cwf_tick(cwf_cx, cwf_cy, a, R * 0.845f, R * 0.875f, 2.0f, w, 256);
        tfd_text_c(&KF_LABEL, (int)cwf_x(a, R * 0.925f), (int)(cwf_y(a, R * 0.925f) + KF_LABEL.asc * 0.4f), t, w, 40);
    }
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(cwf_cy - R * 0.925f + KF_LABEL.asc * 0.4f), "TACHYMETER", cwf_nc(f->accent),
               (int)(R * 0.5f));
    // the rehaut, the dial, the minute track with the fifths of a second
    tfd_ring(cwf_cx, cwf_cy, R * 0.835f, 3.0f, cwf_nc(rgb(120, 124, 132)), 256);
    tfd_disc(cwf_cx, cwf_cy, R * 0.82f, cwf_nc(rgb(12, 12, 14)), 256);
    for (int i = 0; i < 300; i++) {
        const bool s = i % 5 == 0, m5 = i % 25 == 0;
        cwf_tick(cwf_cx, cwf_cy, i * CWF_TAU / 300, R * 0.81f,
                 R * (m5  ? 0.74f
                      : s ? 0.77f
                          : 0.79f),
                 m5  ? 2.6f
                 : s ? 1.4f
                     : 0.7f,
                 w, s ? 256 : 150);
    }
    // the batons (not at 3, 6 and 9: the small dials); two at 12
    for (int i = 0; i < 12; i++) {
        if (i % 3 == 0 && i) {
            continue;
        }
        const float a = i * CWF_TAU / 12;
        const float off = i ? 0 : 0.035f;
        for (int k = 0; k < (i ? 1 : 2); k++) {
            const float b = a + (k ? off : -off) * (i ? 0 : 1);
            cwf_tick(cwf_cx, cwf_cy, b, R * 0.71f, R * 0.58f, R * 0.045f, cwf_nc(rgb(150, 154, 162)), 256);
            cwf_tick(cwf_cx, cwf_cy, b, R * 0.705f, R * 0.585f, R * 0.032f, cwf_nc(rgb(246, 246, 240)), 256);
        }
    }
    // the name and the word
    tfd_text_c(&KF_NAME, cwf_cx, (int)(cwf_cy - R * 0.38f), "TFN", w, (int)R);
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(cwf_cy - R * 0.27f), "CHRONOGRAPH", cwf_nc(f->accent), (int)R);
    // the small dials: the running seconds at 9, the 30 minutes at 3, the 12 hours at 6
    static const char *const S60[3] = {"20", "40", "60"};
    static const char *const M30[3] = {"10", "20", "30"};
    static const char *const H12[4] = {"3", "6", "9", "12"};
    const float d = R * CH_SUB_D, r = R * CH_SUB_R;
    ch_subdial(cwf_cx - d, cwf_cy, r, 60, 5, S60, 3);
    ch_subdial(cwf_cx + d, cwf_cy, r, 30, 5, M30, 3);
    ch_subdial(cwf_cx, cwf_cy + d, r, 12, 3, H12, 4);
    // the date window at 4:30
    const float a = 0.75f * CWF_PI, bx = cwf_x(a, R * 0.63f), by = cwf_y(a, R * 0.63f);
    const int bw = (int)(R * 0.15f), bh = (int)(R * 0.12f);
    tfd_rrect((int)bx - bw / 2 - 3, (int)by - bh / 2 - 3, bw + 6, bh + 6, 4, cwf_nc(rgb(150, 156, 168)), 256);
    tfd_rrect((int)bx - bw / 2, (int)by - bh / 2, bw, bh, 3, cwf_nc(rgb(240, 240, 236)), 256);
}
// a straight bar from (x0, y0) to (x1, y1) of width w as a polygon (a long hand: the scanlines of tfd_poly cost much
// less than the distance of each pixel of the box of tfd_line)
static void hbar(float x0, float y0, float x1, float y1, float w, uint16_t c)
{
    const float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.5f) {
        return;
    }
    const float nx = -dy / l * w / 2, ny = dx / l * w / 2;
    const float p[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    tfd_poly(p, 4, c, 256);
}
// a sword hand: from a tail back to the tip at len, its widest width w; a line of lume (lume == c: none, a shadow)
static void sword(float a, float len, float w, uint16_t c, uint16_t lume)
{
    const float sa = fsin(a), ca = fcos(a);
    const float U[5] = {-len * 0.12f, len * 0.18f, len, len * 0.18f, -len * 0.12f};
    const float V[5] = {w * 0.3f, w * 0.5f, 0, -w * 0.5f, -w * 0.3f};
    float p[10];
    for (int i = 0; i < 5; i++) {
        p[2 * i] = cwf_cx + sa * U[i] + ca * V[i];
        p[2 * i + 1] = cwf_cy - ca * U[i] + sa * V[i];
    }
    tfd_poly(p, 5, c, 256);
    if (lume != c) {
        hbar(cwf_cx + sa * len * 0.3f, cwf_cy - ca * len * 0.3f, cwf_cx + sa * len * 0.86f, cwf_cy - ca * len * 0.86f,
             w * 0.28f, lume);
    }
}
// a thin needle on a small dial at (x, y)
static void needle(float x, float y, float a, float len, float w, uint16_t c)
{
    hbar(x - fsin(a) * len * 0.2f, y + fcos(a) * len * 0.2f, x + fsin(a) * len, y - fcos(a) * len, w, c);
    tfd_disc(x, y, w * 1.6f, c, 256);
}
static void chrono_dynamic(const cwf_in_t *f)
{
    const float R = (float)cwf_R, d = R * CH_SUB_D, r = R * CH_SUB_R;
    // (no time yet: the hands rest at 10:10, as in a shop)
    const int h = f->ok ? f->h : 10, mi = f->ok ? f->mi : 10;
    const float sec = f->ok ? f->s + f->frac : 0;
    char t[8];
    const float a = 0.75f * CWF_PI, bx = cwf_x(a, R * 0.63f), by = cwf_y(a, R * 0.63f);
    snprintf(t, sizeof t, "%d", f->d);
    tfd_text_c(&KF_NAME, (int)bx, (int)(by + KF_NAME.asc / 2 - 1), t, cwf_nc(rgb(16, 16, 18)), (int)(R * 0.15f));
    // the stopwatch: the central seconds, the 30 minutes, the 12 hours
    const uint32_t ms = f->sw_ms;
    const float cs = (float)(ms % 60000) / 60000.0f * CWF_TAU;
    const float cm = (float)(ms % 1800000) / 1800000.0f * CWF_TAU, chh = (float)(ms % 43200000) / 43200000.0f * CWF_TAU;
    cwf_status(f, cwf_cx, cwf_cy - R * 0.17f, cwf_nc(rgb(170, 174, 184)), cwf_nc(rgb(12, 12, 14)), false);
    const uint16_t red = cwf_nc(f->accent), wh = cwf_nc(rgb(240, 242, 246));
    needle(cwf_cx - d, cwf_cy, sec * CWF_TAU / 60, r * 0.86f, 1.6f, wh);
    needle(cwf_cx + d, cwf_cy, cm, r * 0.86f, 2.0f, red);
    needle(cwf_cx, cwf_cy + d, chh, r * 0.80f, 2.0f, red);
    // the hour and the minute (a soft shadow first)
    const float am = (mi + sec / 60.0f) * CWF_TAU / 60, ah = ((h % 12) + mi / 60.0f + sec / 3600.0f) * CWF_TAU / 12;
    const uint16_t sh = cwf_nc(rgb(0, 0, 0)), lume = cwf_nc(rgb(200, 236, 210)), edge = cwf_nc(rgb(170, 174, 184));
    cwf_cx += 3;
    cwf_cy += 4;
    sword(ah, R * 0.50f, R * 0.075f, sh, sh);
    sword(am, R * 0.76f, R * 0.06f, sh, sh);
    cwf_cx -= 3;
    cwf_cy -= 4;
    sword(ah, R * 0.50f, R * 0.075f, edge, lume);
    sword(am, R * 0.76f, R * 0.06f, edge, lume);
    // the central chrono seconds (red, a counterweight)
    hbar(cwf_x(cs + CWF_PI, R * 0.22f), cwf_y(cs + CWF_PI, R * 0.22f), cwf_x(cs, R * 0.80f), cwf_y(cs, R * 0.80f), 2.4f,
         red);
    tfd_disc(cwf_x(cs + CWF_PI, R * 0.17f), cwf_y(cs + CWF_PI, R * 0.17f), R * 0.03f, red, 256);
    tfd_disc(cwf_cx, cwf_cy, R * 0.035f, red, 256);
    tfd_disc(cwf_cx, cwf_cy, R * 0.014f, cwf_nc(rgb(30, 30, 34)), 256);
}

// ---------------------------------------------------------------- DIGITAL
static __attribute__((unused)) void cwf_digital(const cwf_in_t *f)
{
    cwf__begin(f);
    const float R = (float)cwf_R;
    const uint16_t acc = cwf_nc(f->accent);
    gfx_fill(CWF_BG);
    // the seconds on the rim: 60 grey marks that take the colour of the face up to the second now (with no time of day
    // yet: only the mark of the second now, so the face shows that it waits)
    for (int i = 0; i < 60 && f->secs; i++) {
        const bool on = f->ok ? i <= f->s : i == f->s;
        cwf_tick(cwf_cx, cwf_cy, i * CWF_TAU / 60, R * 0.955f, R * (i % 5 ? 0.92f : 0.89f), i % 5 ? 2.0f : 3.5f,
                 on ? acc : CWF_TICK, 256);
    }
    cwf_status(f, cwf_cx, cwf_cy - R * 0.60f, CWF_DIM, CWF_BG, true);
    tfd_text_c(&KF_NAME, cwf_cx, (int)(cwf_cy - R * 0.36f), f->date, CWF_DIM, (int)(R * 1.5f));
    char t[16] = "--:--";
    if (f->ok) {
        snprintf(t, sizeof t, f->h24 ? "%02d:%02d" : "%d:%02d", f->h24 ? f->h : (f->h + 11) % 12 + 1, f->mi);
    }
    const int w = mf_width(&CK_XL, t, 0), base = (int)(cwf_cy + R * 0.14f);
    mf_text(&CK_XL, cwf_cx - w / 2, base, t, f->ok ? CWF_TEXT : CWF_FAINT, 255, 0);
    if (f->ok && !f->h24) {
        mf_text(&CK_S, cwf_cx + w / 2 + 6, base - CK_XL.asc + CK_S.asc, f->h < 12 ? "AM" : "PM", CWF_DIM, 255, 0);
    }
    if (f->secs && f->ok) {
        snprintf(t, sizeof t, "%02d", f->s);
        mf_text(&CK_M, cwf_cx - mf_width(&CK_M, t, 0) / 2, (int)(cwf_cy + R * 0.33f), t, acc, 255, 0);
    }
    if (f->alarm[0]) {
        const int in = 24 * gfx_w / 466, lw = ui_text_w(&KF_LABEL, f->alarm) + in;
        cwf_bell(cwf_cx - lw / 2 + in / 3, (int)(cwf_cy + R * 0.49f), 1.0f, f->armed ? acc : CWF_FAINT);
        tfd_text_l(&KF_LABEL, cwf_cx - lw / 2 + in, (int)(cwf_cy + R * 0.53f), f->alarm, f->armed ? CWF_TEXT : CWF_DIM,
                   (int)(R * 1.5f));
    }
    tfd_text_c(&KF_LABEL, cwf_cx, (int)(cwf_cy + R * 0.66f), f->foot, CWF_DIM, (int)R);
}

// ---------------------------------------------------------------- the faces with a still part
// the still part of RETRO LCD or CHRONOGRAPH into the whole frame
static __attribute__((unused)) void cwf_still(bool chrono, const cwf_in_t *f)
{
    cwf__begin(f);
    (chrono ? chrono_still : retro_still)(f);
}
// the hands or the lit segments over the still part
static __attribute__((unused)) void cwf_moving(bool chrono, const cwf_in_t *f)
{
    cwf__begin(f);
    (chrono ? chrono_dynamic : retro_dynamic)(f);
}
