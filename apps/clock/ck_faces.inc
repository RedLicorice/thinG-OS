// CLOCK ON A ROUND PANEL: THE WATCH FACES and the DIGITAL view (a part of ck_round.inc).
// The task: the app task (render). The memory: s_dial of ck_round.inc (the still part of a face).
//
// - RETRO LCD: an 80s digital watch of our own design: a dark resin case with the names of its four keys, a plate with
//   two stripes, a grey-green reflective LCD with 7-segment digits (the unlit segments show faintly), the day, the
//   date, the seconds, a bell when an alarm is armed, CHR while the stopwatch runs. A tap lights the LCD (3 s).
// - CHRONOGRAPH: an analog chronograph: a black bezel with a tachymeter scale, batons, the hour and minute hands, three
//   small dials (the running seconds at 9, a 30-minute counter at 3, a 12-hour counter at 6), a date window at 4:30.
//   The central seconds hand and the two counters show the STOPWATCH of the app (run, pause, reset).
// - DIGITAL (a long press on a face): the big time, the date, the next alarm, the seconds on the rim.
// The still part of a face (the case, the dial, the unlit segments) is drawn once into s_dial (about 1 s) and kept in
// a file in /data; each frame copies it and draws the hands or the lit segments.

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
    const float R = (float)s_R;
    return (rbox_t){s_cx - R * 0.70f, s_cy - R * 0.40f, R * 1.40f, R * 0.84f};
}
// the fields of the LCD: the 4 big digits, the 2 seconds, the 4 small digits of the date
static void lcd_fields(rbox_t *big, rbox_t *sec, rbox_t *date)
{
    const rbox_t L = lcd_box();
    const float R = (float)s_R;
    *big = (rbox_t){L.x + R * 0.06f, L.y + R * 0.27f, R * 0.18f, R * 0.40f};  // (one digit; big_x() gives each place)
    *sec = (rbox_t){L.x + L.w - R * 0.30f, L.y + R * 0.47f, R * 0.105f, R * 0.20f};
    *date = (rbox_t){L.x + L.w - R * 0.50f, L.y + R * 0.07f, R * 0.085f, R * 0.15f};
}
static float big_x(const rbox_t *b, int i)  // (the colon is between the second and the third digit)
{
    return b->x + i * (float)s_R * 0.235f + (i >= 2 ? (float)s_R * 0.07f : 0);
}
#define LCD_INK   nc(rgb(22, 28, 20))
#define LCD_GHOST 16  // (the alpha of an unlit segment)
static void retro_still(void)
{
    const float R = (float)s_R;
    tfd_rect(0, 0, gfx_w, gfx_h, R_BG, 256);
    // the case: a matte resin ring, four screws, the names of the keys at their places
    metal(R, R * 0.80f, nc(rgb(70, 72, 78)), nc(rgb(16, 17, 20)));
    tfd_ring(s_cx, s_cy, R * 0.80f, 2.0f, nc(rgb(8, 8, 9)), 256);
    for (int i = 0; i < 4; i++) {
        const float a = PI_CK / 4 + i * PI_CK / 2;
        tfd_disc(fx_(a, R * 0.905f), fy_(a, R * 0.905f), R * 0.035f, nc(rgb(120, 124, 132)), 256);
        tick(fx_(a, R * 0.905f), fy_(a, R * 0.905f), a + 0.6f, -R * 0.025f, R * 0.025f, 2.0f, nc(rgb(40, 42, 46)), 256);
    }
    static const char *const KEYS[4] = {"LIGHT", "START", "MODE", "RESET"};
    static const float KA[4] = {-1.2f, 1.2f, -1.95f, 1.95f};  // (10, 2, 8 and 4 o'clock)
    for (int i = 0; i < 4; i++) {
        const float a = KA[i], x = fx_(a, R * 0.885f), y = fy_(a, R * 0.885f);
        tfd_text_c(&KF_LABEL, (int)x, (int)(y + KF_LABEL.asc * 0.4f), KEYS[i], nc(rgb(230, 232, 236)), (int)(R * 0.4f));
        tick(s_cx, s_cy, a, R * 0.955f, R, 4.0f, nc(rgb(200, 60, 40)), 256);  // (the mark of the key)
    }
    // the plate: dark metal, two stripes, the legends over and under the LCD
    tfd_disc(s_cx, s_cy, R * 0.79f, nc(rgb(30, 32, 37)), 256);
    tfd_glow(s_cx, s_cy - R * 0.3f, R * 0.7f, nc(rgb(60, 64, 72)), 50);
    const rbox_t L = lcd_box();
    const float sy = L.y - R * 0.08f;
    tfd_rect((int)(s_cx - R * 0.62f), (int)sy, (int)(R * 1.24f), (int)(R * 0.022f), nc(rgb(40, 110, 210)), 256);
    tfd_rect((int)(s_cx - R * 0.56f), (int)(sy - R * 0.045f), (int)(R * 1.12f), (int)(R * 0.022f), nc(rgb(214, 52, 40)),
             256);
    tfd_text_c(&KF_LABEL, s_cx, (int)(sy - R * 0.08f), "ALARM CHRONOGRAPH", nc(rgb(226, 228, 232)), (int)R);
    tfd_text_c(&KF_LABEL, s_cx, (int)(L.y + L.h + R * 0.13f), "WATER RESIST", nc(rgb(150, 154, 162)), (int)R);
    tfd_text_c(&KF_LABEL, s_cx, (int)(L.y + L.h + R * 0.25f), "TFN", nc(rgb(214, 52, 40)), (int)R);
    // the LCD: a dark bevel, the grey-green glass a little lighter at the top, a soft shine
    const int rr = (int)(R * 0.11f);
    tfd_rrect((int)L.x - 6, (int)L.y - 6, (int)L.w + 12, (int)L.h + 12, rr + 6, nc(rgb(6, 6, 7)), 256);
    tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)L.h, rr, nc(rgb(150, 162, 136)), 256);
    for (int i = 0; i < 12; i++) {
        tfd_rrect((int)L.x + 2, (int)(L.y + 2 + i * L.h / 24), (int)L.w - 4, (int)(L.h / 2 - i * L.h / 24), rr,
                  nc(rgb(196, 206, 182)), 10);
    }
    tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)(R * 0.03f), rr / 2, nc(rgb(60, 66, 56)), 70);  // (the shadow)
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
static void retro_dynamic(int h, int mi, int ss, int mo, int d, int wd, float frac)
{
    const float R = (float)s_R;
    const rbox_t L = lcd_box();
    const bool light = s_now < s_light_t;
    if (light) {  // (the light: a blue-green glow of the glass; the last 0.5 s fade)
        const int64_t left = s_light_t - s_now;
        const int al = left > 500 ? 150 : (int)(150 * left / 500);
        tfd_rrect((int)L.x, (int)L.y, (int)L.w, (int)L.h, (int)(R * 0.11f), nc(rgb(80, 210, 200)), al);
    }
    const uint16_t ink = LCD_INK;
    rbox_t big, sec, date;
    lcd_fields(&big, &sec, &date);
    int hh = h;
    if (!s_h24) {
        hh = h % 12 ? h % 12 : 12;
    }
    const int dg[4] = {hh / 10 ? hh / 10 : (s_h24 ? 0 : 10), hh % 10, mi / 10, mi % 10};
    for (int i = 0; i < 4; i++) {
        seg7(big_x(&big, i), big.y, big.w, big.h, big.w * 0.22f, s_time_ok ? SEG7[dg[i]] : 0x40, ink, 256);
    }
    if (frac < 0.5f || !s_time_ok) {  // (the colon blinks: on in the first half of each second)
        const float sz = big.w * 0.22f, cx = (big_x(&big, 1) + big.w + big_x(&big, 2)) / 2 - sz / 2;
        const float lean = big.h * 0.25f * SEG_SLANT;
        tfd_rrect((int)(cx + lean), (int)(big.y + big.h * 0.30f), (int)sz, (int)sz, (int)(sz / 4), ink, 256);
        tfd_rrect((int)(cx - lean), (int)(big.y + big.h * 0.66f), (int)sz, (int)sz, (int)(sz / 4), ink, 256);
    }
    const int sd[2] = {ss / 10, ss % 10};
    for (int i = 0; i < 2; i++) {
        seg7(sec.x + i * sec.w * 1.25f, sec.y, sec.w, sec.h, sec.w * 0.24f, s_time_ok ? SEG7[sd[i]] : 0x40, ink, 256);
    }
    const int dd[4] = {mo / 10 ? mo / 10 : 10, mo % 10, d / 10, d % 10};
    for (int i = 0; i < 4; i++) {
        seg7(date.x + i * date.w * 1.3f + (i >= 2 ? date.w * 0.4f : 0), date.y, date.w, date.h, date.w * 0.24f,
             s_time_ok ? SEG7[dd[i]] : 0, ink, 256);
    }
    tfd_rect((int)(date.x + 2 * date.w * 1.3f - date.w * 0.05f), (int)(date.y + date.h / 2 - 1), (int)(date.w * 0.3f),
             3, ink, 256);  // (the dash between the month and the day)
    // the day, the indicators
    static const char *const D2[7] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    const int ty = (int)(date.y + date.h);
    tfd_text_l(&KF_BIG, (int)(L.x + R * 0.08f), ty, s_time_ok ? D2[wd % 7] : "", ink, (int)(R * 0.3f));
    if (!s_h24 && s_time_ok) {
        tfd_text_l(&KF_LABEL, (int)(big.x), (int)(big.y - R * 0.02f), h < 12 ? "AM" : "PM", ink, 40);
    }
    int idx;
    if (alarm_next(&idx)) {  // (an armed alarm: the bell)
        bell((int)(L.x + R * 0.44f), (int)(L.y + R * 0.13f), 1.2f * R / 233, ink);
    }
    if (s_sw.run) {
        tfd_text_l(&KF_LABEL, (int)(sec.x), (int)(big.y - R * 0.02f), "CHR", ink, 40);
    }
    if (s_h24) {
        tfd_text_l(&KF_LABEL, (int)(sec.x), (int)(sec.y + sec.h + R * 0.09f), "24H", ink, 40);
    }
}

// ---------------------------------------------------------------- CHRONOGRAPH
#define CH_SUB_D 0.40f  // the small dials: their distance from the middle (parts of R)
#define CH_SUB_R 0.20f  // their radius
static void ch_subdial(float x, float y, float r, int n, int big, const char *const *nums, int nn)
{
    const uint16_t ink = nc(rgb(214, 218, 226));
    tfd_disc(x, y, r, nc(rgb(28, 30, 34)), 256);
    for (int i = 1; i < 8; i++) {
        tfd_ring(x, y, r * i / 8.0f, 0.8f, nc(rgb(44, 46, 52)), 160);  // (the fine rings of the small dial)
    }
    tfd_ring(x, y, r, 2.0f, nc(rgb(150, 156, 168)), 256);
    for (int i = 0; i < n; i++) {
        tick(x, y, i * TAU_CK / n, r * 0.94f, r * (i % big ? 0.84f : 0.74f), i % big ? 1.0f : 2.0f, ink, 240);
    }
    for (int i = 0; i < nn; i++) {
        const float a = (i + 1) * TAU_CK / nn;
        tfd_text_c(&KF_LABEL, (int)(x + fsin(a) * r * 0.52f), (int)(y - fcos(a) * r * 0.52f + KF_LABEL.asc * 0.4f),
                   nums[i], ink, (int)r);
    }
}
static void chrono_still(void)
{
    const float R = (float)s_R;
    tfd_rect(0, 0, gfx_w, gfx_h, R_BG, 256);
    // the bezel: black, a tachymeter scale (the speed for a time from 12: 3600 / the seconds)
    metal(R, R * 0.84f, nc(rgb(44, 46, 52)), nc(rgb(10, 10, 12)));
    static const int TACHY[] = {500, 400, 300, 250, 200, 175, 150, 125, 110, 100, 90, 80, 70, 65};
    const uint16_t w = nc(rgb(236, 238, 242));
    for (int i = 0; i < (int)(sizeof TACHY / sizeof TACHY[0]); i++) {
        const float a = 3600.0f / TACHY[i] * TAU_CK / 60;
        char t[8];
        snprintf(t, sizeof t, "%d", TACHY[i]);
        tick(s_cx, s_cy, a, R * 0.845f, R * 0.875f, 2.0f, w, 256);
        tfd_text_c(&KF_LABEL, (int)fx_(a, R * 0.925f), (int)(fy_(a, R * 0.925f) + KF_LABEL.asc * 0.4f), t, w, 40);
    }
    tfd_text_c(&KF_LABEL, s_cx, (int)(s_cy - R * 0.925f + KF_LABEL.asc * 0.4f), "TACHYMETER", nc(rgb(240, 80, 50)),
               (int)(R * 0.5f));
    // the rehaut, the dial, the minute track with the fifths of a second
    tfd_ring(s_cx, s_cy, R * 0.835f, 3.0f, nc(rgb(120, 124, 132)), 256);
    tfd_disc(s_cx, s_cy, R * 0.82f, nc(rgb(12, 12, 14)), 256);
    for (int i = 0; i < 300; i++) {
        const bool s = i % 5 == 0, m5 = i % 25 == 0;
        tick(s_cx, s_cy, i * TAU_CK / 300, R * 0.81f,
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
        const float a = i * TAU_CK / 12;
        const float off = i ? 0 : 0.035f;
        for (int k = 0; k < (i ? 1 : 2); k++) {
            const float b = a + (k ? off : -off) * (i ? 0 : 1);
            tick(s_cx, s_cy, b, R * 0.71f, R * 0.58f, R * 0.045f, nc(rgb(150, 154, 162)), 256);
            tick(s_cx, s_cy, b, R * 0.705f, R * 0.585f, R * 0.032f, nc(rgb(246, 246, 240)), 256);
        }
    }
    // the name and the word
    tfd_text_c(&KF_NAME, s_cx, (int)(s_cy - R * 0.38f), "TFN", w, (int)R);
    tfd_text_c(&KF_LABEL, s_cx, (int)(s_cy - R * 0.27f), "CHRONOGRAPH", nc(rgb(240, 80, 50)), (int)R);
    // the small dials: the running seconds at 9, the 30 minutes at 3, the 12 hours at 6
    static const char *const S60[3] = {"20", "40", "60"};
    static const char *const M30[3] = {"10", "20", "30"};
    static const char *const H12[4] = {"3", "6", "9", "12"};
    const float d = R * CH_SUB_D, r = R * CH_SUB_R;
    ch_subdial(s_cx - d, s_cy, r, 60, 5, S60, 3);
    ch_subdial(s_cx + d, s_cy, r, 30, 5, M30, 3);
    ch_subdial(s_cx, s_cy + d, r, 12, 3, H12, 4);
    // the date window at 4:30
    const float a = 0.75f * PI_CK, bx = fx_(a, R * 0.63f), by = fy_(a, R * 0.63f);
    const int bw = (int)(R * 0.15f), bh = (int)(R * 0.12f);
    tfd_rrect((int)bx - bw / 2 - 3, (int)by - bh / 2 - 3, bw + 6, bh + 6, 4, nc(rgb(150, 156, 168)), 256);
    tfd_rrect((int)bx - bw / 2, (int)by - bh / 2, bw, bh, 3, nc(rgb(240, 240, 236)), 256);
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
        p[2 * i] = s_cx + sa * U[i] + ca * V[i];
        p[2 * i + 1] = s_cy - ca * U[i] + sa * V[i];
    }
    tfd_poly(p, 5, c, 256);
    if (lume != c) {
        hbar(s_cx + sa * len * 0.3f, s_cy - ca * len * 0.3f, s_cx + sa * len * 0.86f, s_cy - ca * len * 0.86f,
             w * 0.28f, lume);
    }
}
// a thin needle on a small dial at (x, y)
static void needle(float x, float y, float a, float len, float w, uint16_t c)
{
    hbar(x - fsin(a) * len * 0.2f, y + fcos(a) * len * 0.2f, x + fsin(a) * len, y - fcos(a) * len, w, c);
    tfd_disc(x, y, w * 1.6f, c, 256);
}
static void chrono_dynamic(int h, int mi, float sec, int dnum)
{
    const float R = (float)s_R, d = R * CH_SUB_D, r = R * CH_SUB_R;
    char t[8];
    const float a = 0.75f * PI_CK, bx = fx_(a, R * 0.63f), by = fy_(a, R * 0.63f);
    snprintf(t, sizeof t, "%d", dnum);
    tfd_text_c(&KF_NAME, (int)bx, (int)(by + KF_NAME.asc / 2 - 1), t, nc(rgb(16, 16, 18)), (int)(R * 0.15f));
    // the stopwatch: the central seconds, the 30 minutes, the 12 hours
    const uint32_t ms = sw_ms();
    const float cs = (float)(ms % 60000) / 60000.0f * TAU_CK;
    const float cm = (float)(ms % 1800000) / 1800000.0f * TAU_CK, chh = (float)(ms % 43200000) / 43200000.0f * TAU_CK;
    const uint16_t red = nc(rgb(240, 70, 40)), wh = nc(rgb(240, 242, 246));
    needle(s_cx - d, s_cy, sec * TAU_CK / 60, r * 0.86f, 1.6f, wh);
    needle(s_cx + d, s_cy, cm, r * 0.86f, 2.0f, red);
    needle(s_cx, s_cy + d, chh, r * 0.80f, 2.0f, red);
    // the hour and the minute (a soft shadow first)
    const float am = (mi + sec / 60.0f) * TAU_CK / 60, ah = ((h % 12) + mi / 60.0f + sec / 3600.0f) * TAU_CK / 12;
    const uint16_t sh = nc(rgb(0, 0, 0)), lume = nc(rgb(200, 236, 210)), edge = nc(rgb(170, 174, 184));
    s_cx += 3;
    s_cy += 4;
    sword(ah, R * 0.50f, R * 0.075f, sh, sh);
    sword(am, R * 0.76f, R * 0.06f, sh, sh);
    s_cx -= 3;
    s_cy -= 4;
    sword(ah, R * 0.50f, R * 0.075f, edge, lume);
    sword(am, R * 0.76f, R * 0.06f, edge, lume);
    // the central chrono seconds (red, a counterweight)
    hbar(fx_(cs + PI_CK, R * 0.22f), fy_(cs + PI_CK, R * 0.22f), fx_(cs, R * 0.80f), fy_(cs, R * 0.80f), 2.4f, red);
    tfd_disc(fx_(cs + PI_CK, R * 0.17f), fy_(cs + PI_CK, R * 0.17f), R * 0.03f, red, 256);
    tfd_disc(s_cx, s_cy, R * 0.035f, red, 256);
    tfd_disc(s_cx, s_cy, R * 0.014f, nc(rgb(30, 30, 34)), 256);
}

// ---------------------------------------------------------------- DIGITAL
static void digital_draw(const tz_tm_t *m, float sec)
{
    const float R = (float)s_R;
    gfx_fill(R_BG);
    // the seconds on the rim: 60 marks, lit up to the second now (the last one grows)
    for (int i = 0; i < 60; i++) {
        const float a = i * TAU_CK / 60;
        const bool on = s_time_ok && i <= (int)sec;
        tick(s_cx, s_cy, a, R * 0.955f, R * (i % 5 ? 0.92f : 0.89f), i % 5 ? 2.0f : 3.5f, on ? C_ACC : R_CARD, 256);
    }
    char hm[16], date[96], at[32], in[48];
    const char *ap = "";
    if (s_time_ok) {
        hm_text(hm, sizeof hm, m->h, m->mi, &ap);
        snprintf(date, sizeof date, "%s %d %s", DAY_LONG[m->wd][s_he ? 1 : 0], m->d, MONTHS[m->mo - 1][s_he ? 1 : 0]);
    } else {
        snprintf(hm, sizeof hm, "--:--");
        snprintf(date, sizeof date, "%s", TX(T_NOTSET));
    }
    tfd_text_c(&KF_NAME, s_cx, (int)(s_cy - R * 0.36f), date, s_time_ok ? C_DIM : C_WARN, (int)(R * 1.5f));
    const mfont_t *f = &CK_XL;
    const int w = tw(f, hm), base = (int)(s_cy + R * 0.14f);
    mf_text(f, s_cx - w / 2, base, hm, s_time_ok ? C_TEXT : C_FAINT, 255, 0);
    if (ap[0]) {
        mf_text(&CK_S, s_cx + w / 2 + 6, base - f->asc + CK_S.asc, ap, C_DIM, 255, 0);
    }
    if (s_secs && s_time_ok) {
        char ss[4];
        snprintf(ss, sizeof ss, "%02d", m->s);
        mf_text(&CK_M, s_cx - tw(&CK_M, ss) / 2, (int)(s_cy + R * 0.33f), ss, C_ACC, 255, 0);
    }
    next_alarm_text(at, sizeof at, in, sizeof in);
    char line[96];
    snprintf(line, sizeof line, in[0] ? "%s   %s" : "%s", at, in);
    const int lw = ui_text_w(&KF_LABEL, line) + RS(26);
    bell(s_cx - lw / 2 + RS(8), (int)(s_cy + R * 0.49f), 1.0f, in[0] ? C_ACC : C_FAINT);
    tfd_text_l(&KF_LABEL, s_cx - lw / 2 + RS(24), (int)(s_cy + R * 0.53f), line, in[0] ? C_TEXT : C_DIM, lw);
    tfd_text_c(&KF_LABEL, s_cx, (int)(s_cy + R * 0.66f), CITIES[s_home].name[s_he ? 1 : 0], C_FAINT, (int)R);
}

// ---------------------------------------------------------------- the frame of the face page
static void face_render(void)
{
    const int64_t lt = city_local(s_home, NULL, NULL);
    if (lt != s_lt_prev) {
        s_lt_prev = lt;
        s_lt_t = s_now;
    }
    tz_tm_t m;
    tz_split(lt, &m);
    const float frac = clampf((float)(s_now - s_lt_t) / 1000.0f, 0, 0.999f);
    float sec = m.s + frac;
    if ((s_facev & CCF_DIGITAL) || !s_dial) {
        digital_draw(&m, sec);  // (no memory for the still part: the DIGITAL view)
        return;
    }
    int h = m.h, mi = m.mi;
    if (!s_time_ok) {  // (no time yet: the hands rest at 10:10, as in a shop)
        h = 10;
        mi = 10;
        sec = 0;
    }
    // the still part: from its file in /data, or drawn and kept in the file, when the face, the night mode or the
    // language changes
    const int face = (int)(s_facev & 7);
    const int key = face | (s_night ? 8 : 0) | (s_he ? 16 : 0);
    if (key != s_dial_key) {
        char path[48];
        dial_path(path, sizeof path, DIAL_VER, key);
        const size_t bytes = (size_t)gfx_w * gfx_h * 2;
        FILE *f = fopen(path, "rb");
        const bool got = f && fread(s_dial, 1, bytes, f) == bytes;
        if (f) {
            fclose(f);
        }
        if (!got) {
            uint16_t *keep = g_fb;
            g_fb = s_dial;
            tfd_screen();
            tfd_noclip();
            (face == CCF_CHRONO ? chrono_still : retro_still)();
            g_fb = keep;
            tfd_screen();
            f = fopen(path, "wb");
            if (f) {
                const size_t wn = fwrite(s_dial, 1, bytes, f);
                fclose(f);
                if (wn != bytes) {
                    remove(path);  // (no room: no file; the next open draws it again)
                }
            }
        }
        s_dial_key = key;
    }
    memcpy(g_fb, s_dial, (size_t)gfx_w * gfx_h * 2);
    if (face == CCF_CHRONO) {
        chrono_dynamic(h, mi, sec, m.d);
    } else {
        retro_dynamic(m.h, m.mi, m.s, m.mo, m.d, m.wd, frac);
    }
}
