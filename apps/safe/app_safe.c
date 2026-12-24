// SAFE: crack a combination lock (landscape: 640 x 172 on the 3.49, 320 x 240 on the CoreS3).
//
// Lay the board flat on a table and turn it like the dial of a safe (the gyro reads the turn,
// imu_dial()), or drag a finger around the dial (always possible; the only control on the
// CoreS3-SE), or turn the knob of a board that has one (BOARD_WHEEL). Each number makes a tick. Near the number of the current wheel the tick is a
// deeper "thunk", the stethoscope shows a peak and the dial wobbles. Stop on the number and
// hold still: the wheel catches. Set all the wheels and the door opens.
// - From safe 3: the wheels need a direction (right, left, right ...), a fast turn makes
//   noise, and full noise trips the alarm.
// - From safe 4: a guard walks by: do not turn the dial while he looks.
// - A time limit from safe 2. Three chances; the loot adds up.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "tfn/app.h"
#include "tfn/audio.h"
#include "tfn/board.h"
#include "tfn/gfx.h"
#include "tfn/haptic.h"
#include "tfn/input.h"
#include "tfn/imu.h"
#include "tfn/settings.h"
#include "tfn/sysui.h"
#include "tfn/tunes.h"
#if BOARD_ROUND
#include "tfn/kfont.h"
#include "tfn/mfont.h"
#include "tfn/uikit.h"
#endif

#define TAU 6.2831853f

#if BOARD_ROUND
// THE ROUND LAYOUT: the round frame of the panel (app_t.round = APP_ROUND_HI: D = 466 on the AMOLED-1.75C,
// 412 on the Watcher). The dial is in the middle of the circle (radius 0.33 D); the state of the safe is in the ring
// round it: the safe and the wheels on the top arc, the loot and the time on the upper shoulders, the chances at the
// left, the direction at the right, the stethoscope and the noise on the bottom arc, the control and the hint on the
// lower shoulders. All sizes come from D (RF = D / 345: the CoreS3 sizes in mm); the texts use the smooth fonts.
#define RF        (gfx_w / 345.0f)
#define SCR_W     gfx_w
#define SCR_H     gfx_w
#define DIAL_CX   (gfx_w / 2)
#define DIAL_CY   (gfx_w / 2)
#define DIAL_R    (gfx_w * 33 / 100)
#define LBL_SCALE 2
#elif BOARD_BAR_SCREEN
#define SCR_W     640
#define SCR_H     172
#define DIAL_CX   320
#define DIAL_CY   86
#define DIAL_R    82
#define LBL_SCALE 2
#elif BOARD_UI_TABLET
// The Tab5 (640 x 360): the CoreS3 layout 1.5 times bigger (K), and a wider side panel.
#define SCR_W     640
#define SCR_H     360
#define DIAL_CX   172
#define DIAL_CY   201
#define DIAL_R    150
#define LBL_SCALE 3
#else
#define SCR_W     320
#define SCR_H     240
#define DIAL_CX   112
#define DIAL_CY   135
#define DIAL_R    100
#define LBL_SCALE 2
#endif

// K(v): a CoreS3 length on the Tab5 (1.5 times); TS(s): a CoreS3 text scale on the Tab5. On the other boards they
// do not change the value. LBL_IN: the distance from the edge of the dial to the centre of a number.
#if BOARD_UI_TABLET
#define K(v)    ((v) * 3 / 2)
#define TS(s)   ((s) == 1 ? 2 : (s) * 3 / 2)
#define PANEL_X 348
#define PANEL_W 280
#define LBL_IN  47
#elif BOARD_ROUND
#define K(v)    ((int)((v) * RF))
#define TS(s)   (s)
#define PANEL_X 0
#define PANEL_W 0
#define LBL_IN  ((int)(30 * RF))
#else
#define K(v)    (v)
#define TS(s)   (s)
#define PANEL_X 222
#define PANEL_W 94
#define LBL_IN  30
#endif

#define NUMS        100   // numbers on the dial
#define GEAR        2.0f  // dial turns for each turn of the board (1.8 degrees a number)
#define MAX_WHEELS  5
#define CHANCES     3
#define HOLD_TIME   0.6f   // s of stillness on the number to set a wheel
#define HOLD_SPEED  1.5f   // numbers/s: slower than this counts as still
#define QUIET_SPEED 20.0f  // numbers/s: a faster turn makes noise (with the alarm)
#define FAST_SPEED  35.0f  // numbers/s: a faster turn gives no useful sound
#define NEAR_NUMS   12.0f  // the stethoscope hears the number from this far
#define N_STETH     48
#define N_PART      40
#define TICK_GAP_MS 12

typedef enum {
    ST_TITLE,
    ST_INTRO,
    ST_PLAY,
    ST_OPEN,
    ST_FAIL,
    ST_OVER
} safe_state_t;
typedef enum {
    MODE_TOUCH,
    MODE_GYRO,
    MODE_KNOB
} dial_mode_t;
typedef enum {
    FAIL_ALARM,
    FAIL_TIME
} fail_t;

typedef struct {
    int wheels;
    float window;  // +- numbers that count as the number
    int time_s;    // 0 = no limit
    bool alarm;    // noise trips the alarm
    bool guard;
    bool direction;  // the right, left, right rule
} level_t;

typedef struct {
    float x, y, vx, vy, life;
    uint8_t kind;
} part_t;

static safe_state_t s_state;
static level_t s_L;
static int s_lv, s_wheel, s_chances;
static int s_target[MAX_WHEELS];
static int8_t s_dir[MAX_WHEELS];  // +1 = turn right (clockwise), -1 = left
static float s_pos;               // dial position in numbers (not wrapped)
static float s_speed;             // numbers/s, smoothed
static int8_t s_move_dir;         // the direction of the last move
static float s_hold, s_noise, s_time_left, s_wobble, s_steth_kick, s_set_flash;
static float s_wrong_t, s_fast_t, s_lift_t;
static bool s_clean;
static uint32_t s_loot, s_safe_loot, s_time_bonus, s_best, s_top;
static bool s_new_best;
static int64_t s_last, s_state_at, s_tick_at;
static float s_steth[N_STETH];
static int s_steth_i;
static part_t s_part[N_PART];

// controls
static dial_mode_t s_mode;
static bool s_imu, s_flat;
static float s_imu_prev;
static bool s_touching;
static float s_touch_a, s_touch_acc;
#if BOARD_WHEEL
static float s_knob_acc;  // the numbers that the knob still has to turn
#endif

// the guard: 0 = away, 1 = he comes (steps), 2 = he looks (freeze), 3 = he goes
static int s_guard;
static float s_guard_t, s_step_t, s_guard_x;

// message in the middle
static char s_msg[24];
static uint16_t s_msg_c;
static float s_msg_t;

// colours
#define C_GOLD   rgb(255, 204, 70)
#define C_GOLD_D rgb(170, 120, 30)
#define C_TEXT   rgb(236, 232, 222)
#define C_DIM    rgb(140, 136, 128)
#define C_RED    rgb(255, 80, 70)
#define C_GREEN  rgb(110, 240, 120)
#define C_PANEL  rgb(16, 15, 20)
#define C_EDGE   rgb(70, 66, 60)

// ---------------------------------------------------------------- band drawing
//
// The frame buffer is in PSRAM, and each pass over it costs a cache line read and a write
// back (the CoreS3 has the slower quad PSRAM). So safe_render() draws the screen in bands of
// a few rows into a small buffer in internal RAM (the layers overlap there, at low cost), and
// copies each finished band into the frame once. All drawing uses screen y; the wrappers below
// move it into the band (s_y0 = the screen row of the top of the band) and skip the shapes
// that are not in the band. Outside safe_render() s_y0 is 0 and the wrappers draw normally
// (for example the menu icon).

#ifndef BAND_BYTES
#define BAND_BYTES 10240  // 8 rows of 640 (3.49) or 16 rows of 320 (CoreS3)
#endif

static uint16_t *s_band;
static int s_y0;

static inline bool band_out(int y, int h)
{
    y -= s_y0;
    return y >= gfx_h || y + h <= 0;
}

static void d_rect(int x, int y, int w, int h, uint16_t c)
{
    if (!band_out(y, h)) {
        gfx_fill_rect(x, y - s_y0, w, h, c);
    }
}

static void d_frame(int x, int y, int w, int h, int t, uint16_t c)
{
    if (!band_out(y, h)) {
        gfx_frame_rect(x, y - s_y0, w, h, t, c);
    }
}

static void d_ellipse(int cx, int cy, int rx, int ry, uint16_t c)
{
    if (!band_out(cy - ry, 2 * ry + 1)) {
        gfx_fill_ellipse(cx, cy - s_y0, rx, ry, c);
    }
}

static void d_circle(int cx, int cy, int r, uint16_t c)
{
    d_ellipse(cx, cy, r, r, c);
}

static int isq(int v)
{
    if (v <= 0) {
        return 0;
    }
    int r = (int)sqrtf((float)v);
    while (r * r > v) {
        r--;
    }
    while ((r + 1) * (r + 1) <= v) {
        r++;
    }
    return r;
}

// the same pixels as gfx_ring(), but only the rows of the band
static void d_ring(int cx, int cy, int r_out, int r_in, uint16_t c)
{
    int a = cy - r_out, b = cy + r_out;
    if (a < s_y0) {
        a = s_y0;
    }
    if (b > s_y0 + gfx_h - 1) {
        b = s_y0 + gfx_h - 1;
    }
    for (int y = a; y <= b; y++) {
        int dy = y - cy;
        int xo = isq(r_out * r_out - dy * dy);
        if (dy > -r_in && dy < r_in) {
            int xi = isq(r_in * r_in - dy * dy);
            gfx_fill_rect(cx - xo, y - s_y0, xo - xi, 1, c);
            gfx_fill_rect(cx + xi + 1, y - s_y0, xo - xi, 1, c);
        } else {
            gfx_fill_rect(cx - xo, y - s_y0, 2 * xo + 1, 1, c);
        }
    }
}

// true if the rows y .. y+h-1 are in the band (or on the screen)
static inline bool in_band(int y, int h)
{
    return !band_out(y, h);
}

static void d_text(int x, int y, const char *s, int scale, uint16_t c)
{
    if (!band_out(y, 7 * scale)) {
        gfx_text(x, y - s_y0, s, scale, c);
    }
}

static void d_text_in(int x, int w, int y, const char *s, int scale, uint16_t c)
{
    if (!band_out(y, 7 * scale)) {
        gfx_text_center_in(x, w, y - s_y0, s, scale, c);
    }
}

#if BOARD_ROUND
// the round layout: a text of the smooth fonts (the middle at cx, the base line at base) and a round box, in the band
static void r_text(const kfont_t *f, int cx, int base, const char *t, uint16_t c)
{
    if (band_out(base - f->asc - 2, f->line + 6)) {
        return;
    }
    ui_text_c(f, cx + 1, base + 1 - s_y0, t, rgb(0, 0, 0));
    ui_text_c(f, cx, base - s_y0, t, c);
}
static void r_rbox(int x, int y, int w, int h, int r, uint16_t fill, uint16_t edge, int t)
{
    if (!band_out(y, h)) {
        ui_rbox(x, y - s_y0, w, h, r, fill, edge, t);
    }
}
// the biggest of the smooth fonts (TITLE, BIG, TEXT) that is w wide or less
static const kfont_t *r_fit(const kfont_t *f, const char *t, int w)
{
    if (f == &KF_TITLE && ui_text_w(f, t) > w) {
        f = &KF_BIG;
    }
    if (f == &KF_BIG && ui_text_w(f, t) > w) {
        f = &KF_TEXT;
    }
    if (f == &KF_TEXT && ui_text_w(f, t) > w) {
        f = &KF_LABEL;
    }
    return f;
}
#endif

// ---------------------------------------------------------------- helpers

static float frand(float a, float b)
{
    return a + (b - a) * (float)(esp_random() % 10000) / 10000.0f;
}

// a - b on the dial, in -50 .. 50
static float circ_diff(float a, float b)
{
    float d = fmodf(a - b, (float)NUMS);
    if (d < -NUMS / 2) {
        d += NUMS;
    }
    if (d >= NUMS / 2) {
        d -= NUMS;
    }
    return d;
}

static int wrap_num(float p)
{
    int n = (int)floorf(p + 0.5f) % NUMS;
    return n < 0 ? n + NUMS : n;
}

static float wrap_pi(float a)
{
    while (a > TAU / 2) {
        a -= TAU;
    }
    while (a < -TAU / 2) {
        a += TAU;
    }
    return a;
}

static void pset(int x, int y, uint16_t c)
{
    y -= s_y0;
    if ((unsigned)x < (unsigned)gfx_w && (unsigned)y < (unsigned)gfx_h) {
        g_fb[y * gfx_w + x] = c;
    }
}

static void line(int x0, int y0, int x1, int y1, uint16_t c)
{
    if (band_out(y0 < y1 ? y0 : y1, (y0 < y1 ? y1 - y0 : y0 - y1) + 1)) {
        return;
    }
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int n = 0; n < 400; n++) {
        pset(x0, y0, c);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void fill_tri(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c)
{
    // sort by y
    if (y1 < y0) {
        int t = y0;
        y0 = y1;
        y1 = t;
        t = x0;
        x0 = x1;
        x1 = t;
    }
    if (y2 < y0) {
        int t = y0;
        y0 = y2;
        y2 = t;
        t = x0;
        x0 = x2;
        x2 = t;
    }
    if (y2 < y1) {
        int t = y1;
        y1 = y2;
        y2 = t;
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y2 == y0 || band_out(y0, y2 - y0 + 1)) {
        return;
    }
    for (int y = y0; y <= y2; y++) {
        float xa = x0 + (float)(x2 - x0) * (y - y0) / (y2 - y0);
        float xb;
        if (y < y1) {
            xb = (y1 == y0) ? x1 : x0 + (float)(x1 - x0) * (y - y0) / (y1 - y0);
        } else {
            xb = (y2 == y1) ? x1 : x1 + (float)(x2 - x1) * (y - y1) / (y2 - y1);
        }
        int a = (int)(xa < xb ? xa : xb), b = (int)(xa < xb ? xb : xa);
        d_rect(a, y, b - a + 1, 1, c);
    }
}

// a point on a circle: angle a from the top, clockwise
static void polar(int cx, int cy, float r, float a, int *x, int *y)
{
    *x = cx + (int)lroundf(r * fsin(a));
    *y = cy - (int)lroundf(r * fcos(a));
}

static void voice(float f0, float f1, int ms, uint8_t wave, uint8_t vol, uint8_t lp, int delay_ms)
{
    audio_voice_t v = {
            .delay = (uint32_t)delay_ms * AUDIO_SAMPLE_RATE / 1000,
            .dur = (uint32_t)ms * AUDIO_SAMPLE_RATE / 1000,
            .f0 = f0,
            .f1 = f1,
            .wave = wave,
            .vol = vol,
            .attack_ms = 1,
            .shape = AUDIO_PERC,
            .lp = lp,
    };
    audio_play(&v);
}

static void message(const char *s, uint16_t c, float t)
{
    snprintf(s_msg, sizeof(s_msg), "%s", s);
    s_msg_c = c;
    s_msg_t = t;
}

static void burst(float x, float y, int n, uint8_t kind, float v)
{
    for (int i = 0; i < N_PART && n > 0; i++) {
        if (s_part[i].life <= 0) {
            float a = frand(0, TAU), sp = frand(v * 0.3f, v);
            s_part[i] = (part_t){x, y, sp * fsin(a), -sp * fcos(a) - v * 0.3f, frand(0.6f, 1.3f), kind};
            n--;
        }
    }
}

// ---------------------------------------------------------------- levels

static level_t level_params(int lv)
{
    level_t L;
    L.wheels = lv <= 1 ? 1 : lv <= 2 ? 2 : lv <= 4 ? 3 : lv <= 7 ? 4 : 5;
    L.window = lv <= 2 ? 3.0f : lv <= 4 ? 2.5f : lv <= 6 ? 2.0f : 1.5f;
    int per = 40 - (lv < 10 ? lv : 10);  // s for each wheel: a person listens slower than a bot
    L.time_s = lv <= 1 ? 0 : L.wheels * per + 15;
    L.alarm = lv >= 3;
    L.guard = lv >= 4;
    L.direction = lv >= 3;
    return L;
}

static int pick_target(float away_from)
{
    for (int k = 0; k < 50; k++) {
        int t = (int)(esp_random() % NUMS);
        if (fabsf(circ_diff((float)t, away_from)) > 18) {
            return t;
        }
    }
    return wrap_num(away_from + 50);
}

static void new_safe(int64_t now)
{
    s_L = level_params(s_lv);
    s_wheel = 0;
    float from = s_pos;
    for (int i = 0; i < s_L.wheels; i++) {
        s_target[i] = pick_target(from);
        from = (float)s_target[i];
        s_dir[i] = (i & 1) ? -1 : 1;
    }
    s_hold = s_noise = s_wobble = s_steth_kick = 0;
    s_wrong_t = s_fast_t = s_lift_t = 0;
    s_clean = true;
    s_time_left = (float)s_L.time_s;
    s_guard = 0;
    s_guard_t = frand(8, 14);
    s_state = ST_INTRO;
    s_state_at = now;
    s_imu_prev = imu_dial();
    s_touch_acc = 0;
}

static void new_game(int64_t now)
{
    s_lv = 1;
    s_loot = 0;
    s_chances = CHANCES;
    s_new_best = false;
    memset(s_part, 0, sizeof(s_part));
    new_safe(now);
    tune_play(TUNE_SAFE);
}

static void end_game(int64_t now)
{
    s_state = ST_OVER;
    s_state_at = now;
    s_new_best = s_loot > s_best;
    if (s_new_best) {
        s_best = s_loot;
        store_set("safe_best", s_best);
    }
    if ((uint32_t)s_lv > s_top) {
        s_top = (uint32_t)s_lv;
        store_set("safe_top", s_top);
    }
    sfx_play(SFX_GAME_OVER);
}

static void fail(fail_t why, int64_t now)
{
    s_state = ST_FAIL;
    s_state_at = now;
    s_chances--;
    s_hold = 0;
    if (why == FAIL_ALARM) {
        message("ALARM!", C_RED, 2.5f);
        for (int i = 0; i < 4; i++) {
            voice(700, 1300, 220, W_SQUARE, 20, 0, i * 260);
            voice(1300, 700, 220, W_SQUARE, 20, 0, i * 260 + 130);
        }
    } else {
        message("TIME UP!", C_RED, 2.5f);
        sfx_play(SFX_DIE);
    }
}

static void open_safe(int64_t now)
{
    s_state = ST_OPEN;
    s_state_at = now;
    s_safe_loot = 400 + 300 * (uint32_t)s_lv + (s_clean ? 250 : 0);
    s_time_bonus = s_L.time_s ? (uint32_t)(s_time_left > 0 ? s_time_left : 0) * 5 : 0;
    s_loot += s_safe_loot + s_time_bonus;
    sfx_play(SFX_WIN);
    for (int i = 0; i < 6; i++) {
        voice(1976, 1976, 60, W_PULSE, 18, 0, 500 + i * 110);
        voice(2637, 2637, 160, W_PULSE, 16, 0, 560 + i * 110);
    }
    burst(DIAL_CX, DIAL_CY, 30, 1, 260);
}

static void set_wheel(int64_t now)
{
    // the wheel catches: a heavy clunk and a ring
    voice(150, 70, 140, W_TRI, 80, 0, 0);
    voice(900, 300, 60, W_NOISE, 30, 0, 0);
    voice(1760, 1760, 380, W_SINE, 26, 0, 40);
    s_set_flash = 1;
    s_hold = 0;
    s_wheel++;
    int x, y;
    polar(DIAL_CX, DIAL_CY, DIAL_R - 6, 0, &x, &y);
    burst((float)x, (float)y, 10, 0, 140);
    if (s_wheel >= s_L.wheels) {
        open_safe(now);
    } else {
        char b[24];
        snprintf(b, sizeof(b), "WHEEL %d SET", s_wheel);
        message(b, C_GOLD, 1.2f);
    }
}

// ---------------------------------------------------------------- the dial sounds

static bool dir_ok(void)
{
    return !s_L.direction || s_move_dir == s_dir[s_wheel];
}

static void tick(int n, int64_t now)
{
    if (now < s_tick_at) {
        s_tick_at = now;  // a new clock
    }
    if (now - s_tick_at < TICK_GAP_MS) {
        return;
    }
    s_tick_at = now;
    if (fabsf(s_speed) > FAST_SPEED) {
        voice(1500, 1200, 18, W_NOISE, 5, 120, 0);  // a soft whirr: no useful sound
        s_steth_kick = 0.12f;
        return;
    }
    float d = fabsf(circ_diff((float)n, (float)s_target[s_wheel]));
    if (d <= NEAR_NUMS && dir_ok()) {
        float k = 1.0f - d / NEAR_NUMS;
        if (d <= s_L.window + 0.5f) {
            // the thunk: deep and loud, the deepest on the number
            voice(180 - 50 * k, 90, 70, W_TRI, (uint8_t)(55 + 25 * k), 0, 0);
            voice(700, 300, 25, W_NOISE, 16, 90, 0);
            haptic_play(HAPTIC_BUMP);  // (a board with a motor: the fingers feel it too)
            s_steth_kick = 0.75f + 0.25f * k;
            s_wobble = 1;
        } else {
            voice(2600 - 1200 * k, 1800 - 900 * k, 8, W_PULSE, (uint8_t)(10 + 10 * k), 0, 0);
            s_steth_kick = 0.2f + 0.45f * k * k;
        }
    } else {
        voice(3000, 2200, 6, W_PULSE, 8, 0, 0);
        voice(5000, 5000, 5, W_NOISE, 8, 0, 0);
        s_steth_kick = 0.18f;
    }
}

// ---------------------------------------------------------------- play

#if BOARD_WHEEL
// THE KNOB: a click is one number. A quick spin turns more numbers for a click, as the dial is 100 numbers long: it is
// also the noise and the "too fast to hear". The dial glides to each click, it does not jump. The numbers of this frame:
static float knob_turn(float dt)
{
    const float v = fabsf(s_speed);
    s_knob_acc += (float)input_wheel() * (v < 7 ? 1.0f : v < 16 ? 2.0f : 3.0f);
    const float k = dt * 22, d = fabsf(s_knob_acc) < 0.02f || k > 1 ? s_knob_acc : s_knob_acc * k;
    s_knob_acc -= d;
    if (d != 0) {
        s_mode = MODE_KNOB;
    }
    return d;
}
#endif
// the numbers that the finger and the knob turn in this frame
static float hand_turn(float dt)
{
    float d = 0;
    if (s_touch_acc != 0) {
        s_mode = MODE_TOUCH;
        d = s_touch_acc;
        s_touch_acc = 0;
    }
#if BOARD_WHEEL
    d += knob_turn(dt);
#else
    (void)dt;
#endif
    return d;
}

static void update_play(float dt, int64_t now)
{
    // the dial: the gyro when the board lies flat, and the finger
    float dpos = 0;
    float dial = imu_dial();
    if (s_imu) {
        float gx, gy, gz;
        imu_gravity_phys(&gx, &gy, &gz);
        s_flat = gz > 0.80f;
        if (s_flat) {
            float d = (dial - s_imu_prev) * GEAR * NUMS / TAU;
            if (fabsf(d) > 0.004f) {
                s_mode = MODE_GYRO;
            }
            dpos += d;
        }
    }
    s_imu_prev = dial;
    dpos += hand_turn(dt);
    if (dpos > 25) {
        dpos = 25;
    }
    if (dpos < -25) {
        dpos = -25;
    }

    float prev = s_pos;
    s_pos += dpos;
    float inst = dt > 0 ? dpos / dt : 0;
    float k = dt * 12 > 1 ? 1 : dt * 12;
    s_speed += (inst - s_speed) * k;
    if (fabsf(dpos) > 0.02f) {
        s_move_dir = dpos > 0 ? 1 : -1;
    }

    // a tick for each number that passes the index (3 at most in a frame)
    int n0 = (int)floorf(prev), n1 = (int)floorf(s_pos);
    int cross = n1 - n0;
    for (int i = 0; i < 3 && cross != 0; i++) {
        int n = cross > 0 ? n0 + 1 + i : n0 - i;
        tick(((n % NUMS) + NUMS) % NUMS, now);
        if (cross > 0 && i + 1 >= cross) {
            break;
        }
        if (cross < 0 && i + 1 >= -cross) {
            break;
        }
    }
    if (fabsf(s_speed) > FAST_SPEED) {
        s_fast_t = 1.0f;
    }
    // keep the position small (a float loses its fine steps when it is large)
    if (s_pos >= NUMS || s_pos < 0) {
        s_pos = fmodf(s_pos, (float)NUMS) + (s_pos < 0 ? NUMS : 0);
    }

    // set the wheel: on the number, from the correct side, and still
    float d = fabsf(circ_diff(s_pos, (float)s_target[s_wheel]));
    bool in = d <= s_L.window;
    if (in && dir_ok() && fabsf(s_speed) < FAST_SPEED) {
        s_wobble = 1;
    }
    if (in && fabsf(s_speed) < HOLD_SPEED) {
        if (dir_ok()) {
            s_hold += dt;
            if (s_hold >= HOLD_TIME) {
                set_wheel(now);
                return;
            }
        } else {
            s_wrong_t = 0.8f;
            s_hold = 0;
        }
    } else {
        s_hold -= dt * 3;
        if (s_hold < 0) {
            s_hold = 0;
        }
    }

    // noise and the alarm
    if (s_L.alarm || s_L.guard) {
        float over = fabsf(s_speed) - QUIET_SPEED;
        if (s_L.alarm && over > 0) {
            s_noise += over * 0.035f * dt;  // 30 numbers/s: full in about 4 s
        }
        if (s_L.alarm && s_mode == MODE_GYRO && s_imu) {
            float sh = imu_shake();
            if (sh > 0.35f) {
                s_noise += (sh - 0.35f) * 1.5f * dt;
            }
            // the alarm sensor feels a lifted board
            if (!s_flat) {
                s_lift_t += dt;
                if (s_lift_t > 1.0f) {
                    s_noise += 0.35f * dt;
                }
            } else {
                s_lift_t = 0;
            }
        }
        if (s_guard == 2 && fabsf(s_speed) > HOLD_SPEED) {
            s_noise += 1.1f * dt;  // he looks: any turn makes noise
        }
        s_noise -= 0.12f * dt;
        if (s_noise < 0) {
            s_noise = 0;
        }
        if (s_noise > 0.5f) {
            s_clean = false;
        }
        if (s_noise >= 1.0f) {
            s_noise = 1.0f;
            fail(FAIL_ALARM, now);
            return;
        }
    }

    // the guard
    if (s_L.guard) {
        s_guard_t -= dt;
        switch (s_guard) {
        case 0:
            if (s_guard_t <= 0) {
                s_guard = 1;
                s_guard_t = 2.6f;
                s_step_t = 0;
            }
            break;
        case 1:
            if (s_guard_t <= 0) {
                s_guard = 2;
                s_guard_t = 3.0f;
                message("FREEZE!", C_RED, 3.0f);
                voice(440, 440, 120, W_SQUARE, 14, 0, 0);
            }
            break;
        case 2:
            if (s_guard_t <= 0) {
                s_guard = 3;
                s_guard_t = 2.2f;
                s_step_t = 0;
            }
            break;
        default:
            if (s_guard_t <= 0) {
                s_guard = 0;
                s_guard_t = frand(14, 24);
            }
            break;
        }
        // steps: louder when he comes, softer when he goes
        if (s_guard == 1 || s_guard == 3) {
            s_step_t -= dt;
            if (s_step_t <= 0) {
                s_step_t = 0.45f;
                float t = s_guard == 1 ? 1.0f - s_guard_t / 2.6f : s_guard_t / 2.2f;
                voice(75, 55, 70, W_TRI, (uint8_t)(25 + 50 * t), 0, 0);
            }
        }
        float span = SCR_W + 120.0f;
        if (s_guard == 1) {
            s_guard_x = -60 + span * 0.45f * (1.0f - s_guard_t / 2.6f);
        } else if (s_guard == 2) {
            s_guard_x = -60 + span * 0.45f;
        } else if (s_guard == 3) {
            s_guard_x = -60 + span * (0.45f + 0.55f * (1.0f - s_guard_t / 2.2f));
        }
    }

    // the time
    if (s_L.time_s) {
        float before = s_time_left;
        s_time_left -= dt;
        if (s_time_left < 10 && (int)before != (int)s_time_left && s_time_left > 0) {
            voice(1200, 1200, 40, W_PULSE, 14, 0, 0);
        }
        if (s_time_left <= 0) {
            s_time_left = 0;
            fail(FAIL_TIME, now);
            return;
        }
    }
}

// ---------------------------------------------------------------- app

static void safe_init(void)
{
    s_best = store_get("safe_best", 0);
    s_top = store_get("safe_top", 0);
    s_state = ST_TITLE;
    s_pos = 0;
    s_chances = CHANCES;
    s_L = level_params(1);
}

// the settings panel: RESTART (a hold of 1 s, only in a game: the game is lost)
static const pitem_t SAF_ITEMS[] = {
        {PI_ACT2, 0, 0, 0, {"RESTART", "מחדש"}, NULL, NULL},
};
static bool saf_item_shown(int id)
{
    (void)id;
    return s_state == ST_PLAY;
}
static void saf_item_set(int id, int v)
{
    (void)id;
    (void)v;
    new_game(s_last);
}
static const pitems_t SAF_PANEL = {SAF_ITEMS, 1, saf_item_shown, NULL, saf_item_set, NULL, NULL};

static void safe_enter(int64_t now)
{
    sysui_panel_items(&SAF_PANEL);
    imu_shake_ticks(true);
    if (!s_band && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > BAND_BYTES + 28 * 1024) {
        // internal RAM (fast), only when 28 KB stay free for the system; without it the app draws straight into the
        // frame
        s_band = heap_caps_malloc(BAND_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    s_last = now;
    s_imu = !BOARD_WHEEL && (app_board_caps() & APP_NEEDS_IMU) != 0;  // (a knob: no gyro)
    s_imu_prev = imu_dial();
    s_mode = BOARD_WHEEL ? MODE_KNOB : MODE_TOUCH;
    s_touching = false;
    s_touch_acc = 0;
#if BOARD_WHEEL
    s_knob_acc = 0;
#endif
}

static void safe_leave(void)
{
    heap_caps_free(s_band);
    s_band = NULL;
}

static void touch_angle(int x, int y, float *a, float *r)
{
    float dx = (float)(x - DIAL_CX), dy = (float)(y - DIAL_CY);
    *r = sqrtf(dx * dx + dy * dy);
    *a = atan2f(dx, -dy);  // from the top, clockwise
}

static void safe_input(const input_event_t *ev)
{
    int64_t now = ev->t_ms;
    switch (ev->kind) {
    case IN_DOWN:
        if (s_state == ST_PLAY) {
            float r;
            touch_angle(ev->x, ev->y, &s_touch_a, &r);
            s_touching = r > 14;
        }
        break;
    case IN_MOVE:
        if (s_state == ST_PLAY && s_touching) {
            float a, r;
            touch_angle(ev->x, ev->y, &a, &r);
            if (r > 14) {
                s_touch_acc += wrap_pi(a - s_touch_a) * NUMS / TAU;
                s_touch_a = a;
            }
        } else if (s_state == ST_PLAY) {
            float r;
            touch_angle(ev->x, ev->y, &s_touch_a, &r);
            s_touching = r > 14;
        }
        break;
    case IN_UP:
        s_touching = false;
        break;
    case IN_TAP:
        if (s_state == ST_TITLE) {
            new_game(now);
        } else if (s_state == ST_INTRO) {
            s_state = ST_PLAY;
            s_state_at = now;
        } else if (s_state == ST_OPEN && now - s_state_at > 900) {
            s_lv++;
            new_safe(now);
        } else if (s_state == ST_FAIL && now - s_state_at > 900) {
            if (s_chances > 0) {
                new_safe(now);
            } else {
                end_game(now);
            }
        } else if (s_state == ST_OVER && now - s_state_at > 1000) {
            new_game(now);
        }
        break;
    default:
        break;
    }
}

static void safe_update(int64_t now)
{
    float dt = (now - s_last) / 1000.0f;
    s_last = now;
    if (dt > 0.05f) {
        dt = 0.05f;
    }
    if (dt < 0) {
        dt = 0;
    }

    if (s_state == ST_INTRO && now - s_state_at > 1700) {
        s_state = ST_PLAY;
        s_state_at = now;
        s_imu_prev = imu_dial();
    }
    if (s_state == ST_PLAY) {
        update_play(dt, now);
    } else {
        s_imu_prev = imu_dial();
#if BOARD_WHEEL
        (void)input_wheel();  // (a turn before the start is not a turn of the dial)
        s_knob_acc = 0;
#endif
        s_speed *= 0.8f;
        s_hold = 0;
        if (s_state == ST_TITLE) {
            s_pos = fmodf(s_pos + dt * 3.0f, (float)NUMS);  // the title dial turns slowly
        }
    }
    if (s_state == ST_FAIL && now - s_state_at > 2600) {
        if (s_chances > 0) {
            new_safe(now);
        } else {
            end_game(now);
        }
    }

    // effects
    s_wobble -= dt * 4;
    if (s_wobble < 0) {
        s_wobble = 0;
    }
    s_set_flash -= dt * 2;
    if (s_set_flash < 0) {
        s_set_flash = 0;
    }
    s_wrong_t -= dt;
    s_fast_t -= dt;
    s_msg_t -= dt;
    s_steth[s_steth_i] = s_steth_kick;
    s_steth_i = (s_steth_i + 1) % N_STETH;
    s_steth_kick *= 0.35f;
    for (int i = 0; i < N_PART; i++) {
        part_t *p = &s_part[i];
        if (p->life > 0) {
            p->life -= dt;
            p->vy += 420 * dt;
            p->x += p->vx * dt;
            p->y += p->vy * dt;
        }
    }
}

// ---------------------------------------------------------------- drawing

static void draw_steel(void)
{
    // brushed steel bands, a little lighter in the middle
    int y_end = s_y0 + gfx_h < SCR_H ? s_y0 + gfx_h : SCR_H;
    for (int y = s_y0 / 4 * 4; y < y_end; y += 4) {
        int v = 26 + ((y / 4) & 1) * 3 + (SCR_H / 2 - (y > SCR_H / 2 ? y - SCR_H / 2 : SCR_H / 2 - y)) * 10 / SCR_H;
        d_rect(0, y, SCR_W, 4, rgb((uint8_t)v, (uint8_t)v, (uint8_t)(v + 4)));
    }
#if BOARD_ROUND
    // (the round layout: the rivets near the rim at 45 degrees)
    const int ro = SCR_W * 32 / 100;
    const int RX[4] = {SCR_W / 2 - ro, SCR_W / 2 + ro - 4, SCR_W / 2 - ro, SCR_W / 2 + ro - 4};
    const int RY[4] = {SCR_H / 2 - ro, SCR_H / 2 - ro, SCR_H / 2 + ro - 4, SCR_H / 2 + ro - 4};
#else
    // rivets in the corners
    static const int RX[4] = {6, SCR_W - 10, 6, SCR_W - 10};
    static const int RY[4] = {6, 6, SCR_H - 10, SCR_H - 10};
#endif
    for (int i = 0; i < 4; i++) {
        d_circle(RX[i] + 2, RY[i] + 2, 3, rgb(70, 70, 76));
        d_circle(RX[i] + 1, RY[i] + 1, 1, rgb(140, 140, 150));
    }
}

static void draw_torch(void)
{
    // a warm torch light on the dial
    d_circle(DIAL_CX, DIAL_CY, DIAL_R + K(22), rgb(44, 40, 34));
    d_circle(DIAL_CX, DIAL_CY, DIAL_R + K(12), rgb(58, 52, 42));
}

// The dial points of this frame: safe_render() computes them once, and each band uses them.
typedef struct {
    int16_t x0, y0, x1, y1;
} seg_t;
static struct {
    int cx, cy;
    seg_t tick[NUMS];
    int16_t lx[NUMS / 10], ly[NUMS / 10];
    int16_t kx[24], ky[24];
    seg_t grip;
    int n_hold;
    int16_t hx[41], hy[41];
} s_dg;

static void dial_prepare(int64_t now, bool live)
{
    int cx = DIAL_CX, cy = DIAL_CY;
    if (live && s_wobble > 0) {
        // the dial wobbles a little on the number
        uint32_t h = (uint32_t)(now / 30) * 2654435761u;
        cx += (int)((h >> 8) % 3) - 1;
        cy += (int)((h >> 16) % 3) - 1;
    }
    s_dg.cx = cx;
    s_dg.cy = cy;
    int R = DIAL_R, x0, y0, x1, y1;
    // ticks and numbers: number n is at angle (pos - n) from the top
    float base = s_pos * TAU / NUMS;
    for (int n = 0; n < NUMS; n++) {
        float a = base - n * TAU / NUMS;
        bool major = (n % 10) == 0, mid = (n % 5) == 0;
        polar(cx, cy, R - 6, a, &x0, &y0);
        polar(cx, cy, R - (major ? K(18) : mid ? K(14) : K(11)), a, &x1, &y1);
        s_dg.tick[n] = (seg_t){(int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1};
        if (major) {
            polar(cx, cy, R - LBL_IN, a, &x0, &y0);
            s_dg.lx[n / 10] = (int16_t)x0;
            s_dg.ly[n / 10] = (int16_t)y0;
        }
    }
    int kr = R * 4 / 10;
    for (int i = 0; i < 24; i++) {
        polar(cx, cy, kr - 3, base + i * TAU / 24, &x0, &y0);
        s_dg.kx[i] = (int16_t)x0;
        s_dg.ky[i] = (int16_t)y0;
    }
    polar(cx, cy, kr - 8, base, &x0, &y0);
    polar(cx, cy, 6, base, &x1, &y1);
    s_dg.grip = (seg_t){(int16_t)x0, (int16_t)y0, (int16_t)x1, (int16_t)y1};
    s_dg.n_hold = 0;
    if (live && s_hold > 0) {
        float f = s_hold / HOLD_TIME;
        for (int i = 0; i <= (int)(f * 40) && i < 41; i++) {
            polar(DIAL_CX, DIAL_CY, R - 2, (i - 20) * TAU / 160, &x0, &y0);
            s_dg.hx[i] = (int16_t)x0;
            s_dg.hy[i] = (int16_t)y0;
            s_dg.n_hold = i + 1;
        }
    }
}

static void draw_dial(bool live)
{
    static const char *const LBL[NUMS / 10] = {"0", "10", "20", "30", "40", "50", "60", "70", "80", "90"};
    int cx = s_dg.cx, cy = s_dg.cy;
    int R = DIAL_R;
    // bezel and face
    d_circle(cx, cy, R, rgb(30, 30, 34));
    d_ring(cx, cy, R, R - 4, rgb(120, 118, 112));
    d_circle(cx, cy, R - 5, rgb(64, 64, 70));
    d_circle(cx - 3, cy - 4, R - 12, rgb(84, 84, 92));
    d_circle(cx, cy, R - 12, rgb(74, 74, 82));
    for (int n = 0; n < NUMS; n++) {
        const seg_t *t = &s_dg.tick[n];
        bool major = (n % 10) == 0;
        uint16_t c = major ? rgb(240, 236, 226) : rgb(170, 168, 160);
        line(t->x0, t->y0, t->x1, t->y1, c);
        if (major) {
            line(t->x0 + 1, t->y0, t->x1 + 1, t->y1, c);
            const char *b = LBL[n / 10];
#if BOARD_ROUND
            r_text(&KF_TEXT, s_dg.lx[n / 10], s_dg.ly[n / 10] + 8, b, rgb(240, 236, 226));
            continue;
#endif
            int w = gfx_text_width(b, LBL_SCALE);
            d_text(s_dg.lx[n / 10] - w / 2, s_dg.ly[n / 10] - 7 * LBL_SCALE / 2, b, LBL_SCALE, rgb(240, 236, 226));
        }
    }
    // the knob with a knurled edge that turns with the dial
    int kr = R * 4 / 10;
    d_circle(cx, cy, kr, rgb(40, 40, 46));
    for (int i = 0; i < 24; i++) {
        d_rect(s_dg.kx[i] - 1, s_dg.ky[i] - 1, 3, 3, (i & 1) ? rgb(96, 96, 104) : rgb(24, 24, 28));
    }
    d_circle(cx, cy, kr - 7, rgb(58, 58, 66));
    d_circle(cx - 3, cy - 3, kr / 3, rgb(90, 90, 100));
    // a grip line on the knob, so a turn is easy to see
    line(s_dg.grip.x0, s_dg.grip.y0, s_dg.grip.x1, s_dg.grip.y1, C_GOLD_D);

    // the hold ring on the bezel: it fills while the wheel catches
    for (int i = 0; i < s_dg.n_hold; i++) {
        d_rect(s_dg.hx[i] - 1, s_dg.hy[i] - 1, 3, 3, C_GREEN);
    }
    // the index mark at the top (it does not turn): it points down into the bezel
    int ix = DIAL_CX, tip = DIAL_CY - R + 7, top = tip - K(13);
    if (top < 0) {
        top = 0;
    }
    uint16_t ic = (live && s_set_flash > 0) ? C_TEXT : C_GOLD;
    fill_tri(ix - K(7), top, ix + K(7), top, ix, tip, rgb(20, 16, 10));
    fill_tri(ix - K(5), top, ix + K(5), top, ix, tip - 2, ic);
}

// a round arrow: right (clockwise) or left
static void draw_turn_arrow(int cx, int cy, int r, int dir, uint16_t c)
{
    for (int i = 0; i <= 18; i++) {
        float a = (dir > 0 ? -1.9f : 1.9f) + (dir > 0 ? 1 : -1) * i * 3.6f / 18;
        int x, y;
        polar(cx, cy, (float)r, a, &x, &y);
        d_rect(x - 1, y - 1, 3, 3, c);
    }
    float ae = (dir > 0 ? -1.9f + 3.6f : 1.9f - 3.6f);
    int x0, y0, x1, y1, x2, y2;
    polar(cx, cy, r + 5.0f, ae - dir * 0.15f, &x0, &y0);
    polar(cx, cy, r - 5.0f, ae - dir * 0.15f, &x1, &y1);
    polar(cx, cy, (float)r, ae + dir * 0.45f, &x2, &y2);
    fill_tri(x0, y0, x1, y1, x2, y2, c);
}

static void draw_wheels(int x, int y, int r, int gap)
{
    for (int i = 0; i < s_L.wheels; i++) {
        int cx = x + i * gap;
        if (i < s_wheel) {
            d_circle(cx, y, r, C_GOLD);
            d_circle(cx - r / 3, y - r / 3, r / 3, rgb(255, 240, 180));
        } else if (i == s_wheel && s_state == ST_PLAY) {
            d_circle(cx, y, r, rgb(40, 38, 34));
            d_ring(cx, y, r, r - 2, C_GOLD);
        } else {
            d_circle(cx, y, r, rgb(40, 38, 34));
            d_ring(cx, y, r, r - 1, C_EDGE);
        }
    }
}

static void draw_steth(int x, int y, int w, int h)
{
    d_rect(x, y, w, h, rgb(8, 18, 12));
    d_frame(x, y, w, h, 1, rgb(40, 80, 50));
    int mid = y + h / 2;
    int bw = w / N_STETH;
    if (bw < 1) {
        bw = 1;
    }
    for (int i = 0; i < N_STETH; i++) {
        float v = s_steth[(s_steth_i + i) % N_STETH];
        int a = (int)(v * (h / 2 - 2));
        if (a < 1) {
            a = 1;
        }
        uint16_t c = v > 0.7f ? C_GOLD : v > 0.3f ? C_GREEN : rgb(60, 150, 80);
        d_rect(x + 1 + i * bw, mid - a, bw > 1 ? bw - 1 : 1, 2 * a, c);
    }
}

static void draw_meter(int x, int y, int w, int h, float v, bool on)
{
    d_rect(x, y, w, h, rgb(24, 22, 22));
    d_frame(x, y, w, h, 1, C_EDGE);
    if (!on) {
        return;
    }
    int f = (int)(v * (w - 2));
    uint16_t c = v < 0.5f ? C_GREEN : v < 0.8f ? rgb(255, 200, 60) : C_RED;
    d_rect(x + 1, y + 1, f, h - 2, c);
}

static void draw_chances(int x, int y, int gap)
{
    for (int i = 0; i < CHANCES; i++) {
        uint16_t c = i < s_chances ? C_GOLD : rgb(60, 56, 50);
        // a small padlock
        d_ring(x + i * gap + K(6), y + K(5), K(5), K(3), c);
        d_rect(x + i * gap, y + K(6), K(13), K(9), c);
        d_rect(x + i * gap + K(5), y + K(9), K(3), K(3), rgb(20, 18, 16));
    }
}

// the guard: his torch light on the edges of the screen; red while he looks
static void draw_guard(int64_t now)
{
    if (s_guard == 0) {
        return;
    }
#if BOARD_ROUND
    {
        int cx = SCR_W / 2, cy = SCR_H / 2, r = SCR_W / 2;
        if (s_guard == 2) {
            d_ring(cx, cy, r - 1, r - 6, C_RED);
            int ex = SCR_W * 20 / 100, ey = SCR_H * 31 / 100;
            d_ellipse(ex, ey, K(12), K(7), rgb(240, 236, 226));
            d_circle(ex + (int)((now / 300) % 3) - 1, ey, K(4), rgb(30, 20, 20));
        } else {
            // he comes or goes: the light moves along the bottom arc
            uint16_t c = ((now / 200) & 1) ? rgb(150, 130, 50) : rgb(110, 96, 40);
            d_ring(cx, cy, r - 1, r - 3, c);
            float gx = s_guard_x < 0 ? 0 : s_guard_x > SCR_W ? SCR_W : s_guard_x;
            float a = 3.1416f * (0.75f - 0.5f * gx / SCR_W);
            int x, y;
            polar(cx, cy, (float)(r - 6), a, &x, &y);
            d_circle(x, y, K(8), rgb(220, 200, 90));
        }
        return;
    }
#endif
    if (s_guard == 2) {
        d_frame(0, 0, SCR_W, SCR_H, 4, C_RED);
        // an eye at the side of the dial
        int ex = DIAL_CX - DIAL_R - (BOARD_BAR_SCREEN ? 20 : -14), ey = BOARD_BAR_SCREEN ? 20 : DIAL_CY - DIAL_R + 10;
        d_ellipse(ex, ey, 12, 7, rgb(240, 236, 226));
        d_circle(ex + (int)((now / 300) % 3) - 1, ey, 4, rgb(30, 20, 20));
    } else {
        // he comes or goes: the light moves along the bottom edge
        int gx = (int)s_guard_x;
        uint16_t c = ((now / 200) & 1) ? rgb(150, 130, 50) : rgb(110, 96, 40);
        d_frame(0, 0, SCR_W, SCR_H, 2, c);
        d_rect(gx - 30 < 0 ? 0 : gx - 30, SCR_H - 4, 60, 4, rgb(220, 200, 90));
    }
}

static void draw_msg(int y)
{
    if (s_msg_t <= 0) {
        return;
    }
#if BOARD_ROUND
    {
        const kfont_t *f = r_fit(&KF_TITLE, s_msg, DIAL_R * 16 / 10);
        int w = ui_text_w(f, s_msg);
        r_rbox(DIAL_CX - w / 2 - 10, y - f->asc - 6, w + 20, f->asc + 16, 10, rgb(12, 10, 10), rgb(12, 10, 10), 1);
        r_text(f, DIAL_CX, y, s_msg, s_msg_c);
        return;
    }
#endif
    int sc = TS(3);
    int w = gfx_text_width(s_msg, sc);
    int x = DIAL_CX - w / 2;
    d_rect(x - 6, y - 4, w + 12, 7 * sc + 8, rgb(12, 10, 10));
    d_text(x, y, s_msg, sc, s_msg_c);
}

static void draw_parts(void)
{
    for (int i = 0; i < N_PART; i++) {
        const part_t *p = &s_part[i];
        if (p->life <= 0) {
            continue;
        }
        if (p->kind == 1) {
            d_circle((int)p->x, (int)p->y, 4, C_GOLD);
            d_rect((int)p->x - 1, (int)p->y - 2, 2, 2, rgb(255, 245, 200));
        } else {
            d_rect((int)p->x - 1, (int)p->y - 1, 3, 3, C_GOLD);
        }
    }
}

static void draw_open(int64_t now)
{
    // the inside of the safe: gold bars and coins
    float t = (now - s_state_at) / 900.0f;
    if (t > 1) {
        t = 1;
    }
    int R = DIAL_R + 8;
    int x = DIAL_CX - R, y = DIAL_CY - R, w = 2 * R, h = 2 * R;
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (y + h > SCR_H) {
        h = SCR_H - y;
    }
    d_rect(x, y, w, h, rgb(20, 14, 8));
    for (int row = 0; row < 3; row++) {
        for (int i = 0; i < 4 - row; i++) {
            int bx = DIAL_CX - (4 - row) * K(18) + i * K(36) + 2;
            int by = DIAL_CY + K(30) - row * K(18);
            d_rect(bx, by, K(32), K(14), C_GOLD_D);
            d_rect(bx + 2, by, K(28), K(4), C_GOLD);
        }
    }
    d_circle(DIAL_CX - K(40), DIAL_CY - K(20), K(9), C_GOLD);
    d_circle(DIAL_CX + K(34), DIAL_CY - K(28), K(7), C_GOLD);
    // the door swings to the left: it gets narrow
    int dw = (int)(w * (1.0f - t));
    if (dw > 2) {
        d_rect(x, y, dw, h, rgb(60, 60, 66));
        d_rect(x + dw - 4, y, 4, h, rgb(110, 110, 118));
    }
}

static void fmt_time(char *b, int n, float t)
{
    int s = (int)ceilf(t);
    snprintf(b, (size_t)n, "%d:%02d", s / 60, s % 60);
}

static void fmt_money(char *b, int n, uint32_t v)
{
    snprintf(b, (size_t)n, "$%lu", (unsigned long)v);
}

#if BOARD_ROUND
// the ring round the dial: the safe and the wheels (top), the loot and the time (the upper shoulders), the chances
// (left), the direction (right), the stethoscope and the noise (bottom), the control and the hint (the lower shoulders)
static void hud_round(int64_t now)
{
    char b[24];
    int D = SCR_W, cx = D / 2;
    snprintf(b, sizeof(b), "SAFE %d", s_lv);
    r_text(&KF_LABEL, cx, D * 6 / 100, b, C_GOLD);
    int gap = K(s_L.wheels > 4 ? 17 : 20);
    draw_wheels(cx - (s_L.wheels - 1) * gap / 2, D * 10 / 100, K(7), gap);
    fmt_money(b, sizeof(b), s_loot);
    r_text(&KF_BIG, D * 20 / 100, D * 19 / 100, b, C_GOLD);
    if (s_L.time_s) {
        fmt_time(b, sizeof(b), s_time_left);
        r_text(&KF_BIG, D * 80 / 100, D * 19 / 100, b, s_time_left < 10 && (now / 250) % 2 ? C_RED : C_TEXT);
    } else {
        r_text(&KF_LABEL, D * 80 / 100, D * 18 / 100, "NO TIME", C_DIM);
    }
    // the chances: three padlocks down the left side
    for (int i = 0; i < CHANCES; i++) {
        uint16_t c = i < s_chances ? C_GOLD : rgb(60, 56, 50);
        int x = D * 5 / 100, y = D * 40 / 100 + i * K(26);
        d_ring(x + K(6), y + K(5), K(5), K(3), c);
        d_rect(x, y + K(6), K(13), K(9), c);
        d_rect(x + K(5), y + K(9), K(3), K(3), rgb(20, 18, 16));
    }
    if (s_state == ST_PLAY) {
        int d = s_dir[s_wheel], ax = D * 935 / 1000;
        if (s_L.direction) {
            draw_turn_arrow(ax, D * 45 / 100, K(9), d, C_TEXT);
            r_text(&KF_LABEL, ax - 4, D * 55 / 100, d > 0 ? "RIGHT" : "LEFT", C_TEXT);
        } else {
            r_text(&KF_LABEL, ax - 4, D * 50 / 100, "ANY", C_DIM);
            r_text(&KF_LABEL, ax - 4, D * 54 / 100, "WAY", C_DIM);
        }
    }
    // the stethoscope and the noise on the bottom arc
    int sw = D * 44 / 100;
    draw_steth(cx - sw / 2, D * 845 / 1000, sw, D * 6 / 100);
    if (s_L.alarm) {
        draw_meter(cx - sw * 4 / 10, D * 915 / 1000, sw * 8 / 10, K(7), s_noise, true);
    } else {
        r_text(&KF_LABEL, cx, D * 935 / 1000, "NO ALARM", C_DIM);
    }
    // the control and the hint on the lower shoulders
    int pw = D * 18 / 100, ph = D * 7 / 100;
    r_rbox(D * 12 / 100, D * 76 / 100, pw, ph, ph / 2, s_mode == MODE_TOUCH ? rgb(60, 50, 90) : rgb(40, 90, 60), C_EDGE,
           1);
    r_text(&KF_LABEL, D * 12 / 100 + pw / 2, D * 76 / 100 + ph / 2 + 6,
           s_mode == MODE_GYRO   ? "GYRO"
           : s_mode == MODE_KNOB ? "KNOB"
                                 : "TOUCH",
           C_TEXT);
    const char *hint = s_wrong_t > 0          ? "WRONG WAY!"
                       : s_fast_t > 0         ? "SLOWER"
                       : s_guard == 1         ? "STEPS..."
                       : s_mode != MODE_TOUCH ? "TURN IT"
                                              : (s_imu ? "OR LAY FLAT" : "DRAG IT");
    uint16_t hc = s_wrong_t > 0 ? C_RED : (s_fast_t > 0 || s_guard == 1) ? rgb(255, 200, 60) : C_DIM;
    r_text(&KF_LABEL, D * 79 / 100, D * 80 / 100, hint, hc);
}
// the title over the dial: a round box with the name, the help, the best loot and TAP
static void title_round(int64_t now)
{
    char b[28];
    int D = SCR_W, cx = D / 2, w = D * 60 / 100, h = D * 50 / 100, x = cx - w / 2, y = D / 2 - h / 2;
    r_text(r_fit(&KF_TITLE, "SAFE CRACKER", D * 56 / 100), cx, D * 12 / 100, "SAFE CRACKER", C_GOLD);
    r_rbox(x, y, w, h, D / 14, rgb(14, 12, 10), C_GOLD_D, 2);
    r_text(&KF_TEXT, cx, y + D * 8 / 100, BOARD_WHEEL ? "TURN THE KNOB," : "LAY IT FLAT AND TURN IT,", C_TEXT);
    r_text(&KF_TEXT, cx, y + D * 13 / 100, "OR DRAG THE DIAL", C_DIM);
    r_text(&KF_BIG, cx, y + D * 20 / 100, "CLUNK = NEAR!", C_GOLD);
    r_text(&KF_TEXT, cx, y + D * 26 / 100, "HOLD STILL ON IT", C_TEXT);
    fmt_money(b, sizeof(b), s_best);
    char c[40];
    snprintf(c, sizeof(c), "BEST LOOT %s", b);
    r_text(&KF_TEXT, cx, y + D * 33 / 100, c, C_GOLD);
    if (s_top) {
        snprintf(b, sizeof(b), "TOP SAFE %lu", (unsigned long)s_top);
        r_text(&KF_LABEL, cx, y + D * 37 / 100, b, C_DIM);
    }
    if ((now / 450) % 2 == 0) {
        r_text(&KF_BIG, cx, y + h - D * 4 / 100, "TAP TO START", C_GOLD);
    }
}
// the intro, the result and the game-over card over the dial
static void card_round(int64_t now)
{
    char b[32], c[48];
    int D = SCR_W, cx = D / 2, w = D * 64 / 100, h = D * 48 / 100, x = cx - w / 2, y = D / 2 - h / 2, tw = w - 24;
    r_rbox(x, y, w, h, D / 14, rgb(14, 12, 10), C_GOLD_D, 2);
    int ty = y + D * 9 / 100;
    if (s_state == ST_INTRO) {
        snprintf(b, sizeof(b), "SAFE %d", s_lv);
        r_text(&KF_TITLE, cx, ty, b, C_GOLD);
        snprintf(b, sizeof(b), "%d WHEEL%s", s_L.wheels, s_L.wheels > 1 ? "S" : "");
        r_text(&KF_BIG, cx, ty + D * 7 / 100, b, C_TEXT);
        if (s_L.time_s) {
            fmt_time(b, sizeof(b), (float)s_L.time_s);
            snprintf(c, sizeof(c), "TIME %s", b);
            r_text(&KF_TEXT, cx, ty + D * 12 / 100, c, C_TEXT);
        }
        int ly = ty + D * 18 / 100, ly2 = ty + D * 23 / 100;
        if (s_lv == 1) {
            r_text(&KF_TEXT, cx, ly, "FIND ONE NUMBER", C_DIM);
        }
        if (s_lv == 3) {
            r_text(&KF_TEXT, cx, ly, "NEW: DIRECTION", C_RED);
            r_text(&KF_TEXT, cx, ly2, "AND AN ALARM", C_RED);
        } else if (s_lv == 4) {
            r_text(&KF_TEXT, cx, ly, "NEW: A GUARD", C_RED);
            r_text(&KF_TEXT, cx, ly2, "FREEZE!", C_RED);
        } else if (s_L.alarm) {
            r_text(&KF_TEXT, cx, ly, "ALARM ON:", C_DIM);
            r_text(&KF_TEXT, cx, ly2, "TURN SLOWLY", C_DIM);
        }
        if ((now / 400) % 2 == 0) {
            r_text(&KF_BIG, cx, y + h - D * 3 / 100, "GET READY", C_GOLD);
        }
    } else if (s_state == ST_OPEN) {
        r_text(&KF_TITLE, cx, ty, "OPEN!", C_GOLD);
        fmt_money(b, sizeof(b), s_safe_loot);
        snprintf(c, sizeof(c), "LOOT %s", b);
        r_text(&KF_BIG, cx, ty + D * 8 / 100, c, C_TEXT);
        if (s_time_bonus) {
            snprintf(c, sizeof(c), "TIME +$%lu", (unsigned long)s_time_bonus);
            r_text(&KF_TEXT, cx, ty + D * 14 / 100, c, C_TEXT);
        }
        if (s_clean) {
            r_text(&KF_TEXT, cx, ty + D * 20 / 100, "CLEAN JOB +$250", C_GREEN);
        }
        if (now - s_state_at > 900 && (now / 400) % 2 == 0) {
            r_text(&KF_BIG, cx, y + h - D * 3 / 100, "TAP: NEXT SAFE", C_GOLD);
        }
    } else if (s_state == ST_FAIL) {
        r_text(r_fit(&KF_TITLE, s_msg, tw), cx, ty, s_msg, C_RED);
        snprintf(b, sizeof(b), "%d CHANCE%s LEFT", s_chances, s_chances == 1 ? "" : "S");
        r_text(&KF_BIG, cx, ty + D * 9 / 100, b, s_chances ? C_TEXT : C_RED);
        r_text(&KF_TEXT, cx, ty + D * 16 / 100, "THE NUMBERS WERE", C_DIM);
        c[0] = 0;
        for (int i = 0; i < s_L.wheels; i++) {
            char d[6];
            snprintf(d, sizeof(d), i ? "-%d" : "%d", s_target[i]);
            strncat(c, d, sizeof(c) - strlen(c) - 1);
        }
        r_text(&KF_BIG, cx, ty + D * 23 / 100, c, C_GOLD);
    } else if (s_state == ST_OVER) {
        r_text(&KF_TITLE, cx, ty, "CAUGHT", C_RED);
        fmt_money(b, sizeof(b), s_loot);
        r_text(&KF_TITLE, cx, ty + D * 9 / 100, b, C_GOLD);
        snprintf(b, sizeof(b), "SAFES OPEN: %d", s_lv - 1);
        r_text(&KF_TEXT, cx, ty + D * 15 / 100, b, C_TEXT);
        if (s_new_best) {
            r_text(&KF_BIG, cx, ty + D * 21 / 100, "NEW BEST!", C_GOLD);
        } else {
            fmt_money(b, sizeof(b), s_best);
            snprintf(c, sizeof(c), "BEST %s", b);
            r_text(&KF_TEXT, cx, ty + D * 21 / 100, c, C_DIM);
        }
        if (now - s_state_at > 1000 && (now / 400) % 2 == 0) {
            r_text(&KF_BIG, cx, y + h - D * 3 / 100, "TAP TO PLAY", C_GOLD);
        }
    }
}
#endif

static void draw_hud(int64_t now)
{
    char b[24];
#if BOARD_ROUND
    (void)b;
    hud_round(now);
    return;
#endif
#if BOARD_BAR_SCREEN
    // left panel: the safe, the wheels, the direction, the time, the chances
    d_rect(10, 8, 206, 156, C_PANEL);
    d_frame(10, 8, 206, 156, 1, C_EDGE);
    if (in_band(16, 14)) {
        snprintf(b, sizeof(b), "SAFE %d", s_lv);
        d_text(20, 16, b, 2, C_GOLD);
    }
    draw_wheels(28, 52, 9, 30);
    if (s_state == ST_PLAY) {
        int d = s_dir[s_wheel];
        if (s_L.direction) {
            draw_turn_arrow(36, 88, 11, d, C_TEXT);
            d_text(56, 82, d > 0 ? "TURN RIGHT" : "TURN LEFT", 2, C_TEXT);
        } else {
            d_text(20, 82, "ANY WAY", 2, C_DIM);
        }
    }
    if (s_L.time_s) {
        if (in_band(110, 21)) {
            fmt_time(b, sizeof(b), s_time_left);
            d_text(20, 110, b, 3, s_time_left < 10 && (now / 250) % 2 ? C_RED : C_TEXT);
        }
    } else {
        d_text(20, 116, "NO TIMER", 2, C_DIM);
    }
    draw_chances(140, 116, 22);

    // right panel: the stethoscope, the noise, the loot, the control (all text at scale 2 or more, so it is easy to read)
    d_rect(424, 8, 206, 156, C_PANEL);
    d_frame(424, 8, 206, 156, 1, C_EDGE);
    d_text(434, 14, "STETHOSCOPE", 2, C_DIM);
    draw_steth(434, 32, 186, 34);
    d_text(434, 72, s_L.alarm ? "NOISE" : "NO ALARM", 2, C_DIM);
    if (s_L.alarm) {
        draw_meter(500, 72, 120, 14, s_noise, true);
    }
    if (in_band(94, 21)) {
        fmt_money(b, sizeof(b), s_loot);
        d_text(434, 94, b, 3, C_GOLD);
    }
    d_rect(434, 120, 72, 20, s_mode == MODE_GYRO ? rgb(40, 90, 60) : rgb(60, 50, 90));
    d_text_in(434, 72, 123, s_mode == MODE_GYRO ? "GYRO" : "TOUCH", 2, C_TEXT);
    // the last line: a warning, else the hint of the control
    if (s_wrong_t > 0) {
        d_text(434, 146, "WRONG WAY: BACK", 2, C_RED);
    } else if (s_fast_t > 0) {
        d_text(434, 146, "TOO FAST TO HEAR", 2, rgb(255, 200, 60));
    } else if (s_guard == 1) {
        d_text(434, 146, "STEPS...", 2, rgb(255, 200, 60));
    } else {
        d_text(434, 146, s_mode == MODE_GYRO ? "TURN THE BOARD" : (s_imu ? "OR LAY IT FLAT" : "DRAG THE DIAL"), 2,
               C_DIM);
    }
#else
    // the top bar
    d_rect(0, 0, SCR_W, K(26), C_PANEL);
    if (in_band(K(5), K(15))) {
        snprintf(b, sizeof(b), "SAFE %d", s_lv);
        d_text(K(6), K(6), b, TS(2), C_GOLD);
        draw_chances(K(116), K(5), K(20));
        fmt_money(b, sizeof(b), s_loot);
        d_text(SCR_W - K(6) - gfx_text_width(b, TS(2)), K(6), b, TS(2), C_GOLD);
    }
    // the side panel
    int px = PANEL_X, pw = PANEL_W;
    d_rect(px, K(30), pw, K(206), C_PANEL);
    d_frame(px, K(30), pw, K(206), 1, C_EDGE);
    int gap = K(s_L.wheels > 4 ? 17 : 20);
    draw_wheels(px + K(10), K(44), K(7), gap);
    if (s_state == ST_PLAY) {
        int d = s_dir[s_wheel];
        if (s_L.direction) {
            draw_turn_arrow(px + K(16), K(72), K(9), d, C_TEXT);
            d_text(px + K(32), K(68), d > 0 ? "RIGHT" : "LEFT", TS(2), C_TEXT);
        } else {
            d_text(px + K(8), K(68), "ANY WAY", TS(2), C_DIM);
        }
    }
    if (s_L.time_s) {
        if (in_band(K(92), 7 * TS(3))) {
            fmt_time(b, sizeof(b), s_time_left);
            d_text(px + K(8), K(92), b, TS(3), s_time_left < 10 && (now / 250) % 2 ? C_RED : C_TEXT);
        }
    } else {
        d_text(px + K(8), K(94), "NO TIME", TS(2), C_DIM);
    }
    // (the text is at scale 2: 7 letters at most in the narrow panel)
    d_text(px + K(6), K(118), "LISTEN", TS(2), C_DIM);
    draw_steth(px + 4, K(134), pw - 8, K(28));
    d_text(px + K(6), K(166), s_L.alarm ? "NOISE" : "ALARM", TS(2), C_DIM);
    if (s_L.alarm) {
        draw_meter(px + 4, K(182), pw - 8, K(10), s_noise, true);
    } else {
        d_text(px + K(6), K(182), "OFF", TS(2), C_DIM);
    }
    d_rect(px + 4, K(198), pw - 8, K(18), s_mode == MODE_GYRO ? rgb(40, 90, 60) : rgb(60, 50, 90));
    d_text_in(px + 4, pw - 8, K(200), s_mode == MODE_GYRO ? "GYRO" : "TOUCH", TS(2), C_TEXT);
    const char *hint = s_wrong_t > 0         ? "WRONG!"
                       : s_fast_t > 0        ? "SLOWER"
                       : s_guard == 1        ? "STEPS!"
                       : s_mode == MODE_GYRO ? "TURN IT"
                                             : (s_imu ? "OR FLAT" : "DRAG IT");
    uint16_t hc = s_wrong_t > 0 ? C_RED : (s_fast_t > 0 || s_guard == 1) ? rgb(255, 200, 60) : C_DIM;
    d_text_in(px + 4, pw - 8, K(220), hint, TS(2), hc);
#endif
}

static void draw_title(int64_t now)
{
    char b[28];
#if BOARD_ROUND
    (void)b;
    title_round(now);
    return;
#endif
#if BOARD_BAR_SCREEN
    d_rect(10, 8, 206, 156, C_PANEL);
    d_frame(10, 8, 206, 156, 1, C_EDGE);
    d_text(22, 16, "SAFE", 5, C_GOLD);
    d_text(24, 58, "CRACKER", 2, C_TEXT);
    fmt_money(b, sizeof(b), s_best);
    d_text(22, 88, "BEST LOOT", 2, C_DIM);
    d_text(22, 108, b, 2, C_GOLD);
    if (s_top) {
        snprintf(b, sizeof(b), "TOP SAFE %lu", (unsigned long)s_top);
        d_text(22, 134, b, 2, C_DIM);
    }
    // the help: short lines at scale 2 (16 letters at most)
    d_rect(424, 8, 206, 156, C_PANEL);
    d_frame(424, 8, 206, 156, 1, C_EDGE);
    d_text(434, 18, "LAY IT FLAT AND", 2, C_TEXT);
    d_text(434, 40, "TURN IT, OR DRAG", 2, C_DIM);
    d_text(434, 72, "CLUNK = NEAR", 2, C_GOLD);
    d_text(434, 104, "HOLD STILL ON IT", 2, C_TEXT);
    if ((now / 450) % 2 == 0) {
        d_text(470, 136, "TAP TO START", 2, C_GOLD);
    }
#else
    d_rect(0, 0, SCR_W, K(26), C_PANEL);
    d_text(K(6), K(4), "SAFE CRACKER", TS(2), C_GOLD);
    fmt_money(b, sizeof(b), s_best);
    d_text(SCR_W - K(6) - gfx_text_width(b, TS(2)), K(6), b, TS(2), C_GOLD);
    int px = PANEL_X, pw = PANEL_W;
    d_rect(px, K(30), pw, K(206), C_PANEL);
    d_frame(px, K(30), pw, K(206), 1, C_EDGE);
    // the help: scale 2, 7 letters at most in a line of the narrow panel
    static const char *const HELP[] = {
            "TURN IT", "OR DRAG", "", "CLUNK =", "NEAR!", "", "HOLD IT", "STILL",
    };
    for (int i = 0; i < 8; i++) {
        d_text(px + K(6), K(38) + i * K(18), HELP[i], TS(2), i >= 3 && i <= 4 ? C_GOLD : C_TEXT);
    }
    if (s_top) {
        snprintf(b, sizeof(b), "TOP %lu", (unsigned long)s_top);
        d_text(px + K(6), K(186), b, TS(2), C_DIM);
    }
    if ((now / 450) % 2 == 0) {
        d_text_in(px, pw, K(210), "TAP!", TS(2), C_GOLD);
    }
#endif
}

static void draw_card(int64_t now)
{
    // the intro, the result and the game-over card over the dial
    char b[32];
#if BOARD_ROUND
    (void)b;
    card_round(now);
    return;
#endif
    int w = BOARD_BAR_SCREEN ? 196 : K(200), h = BOARD_BAR_SCREEN ? 150 : K(150);
    int x = DIAL_CX - w / 2, y = DIAL_CY - h / 2;
    d_rect(x, y, w, h, rgb(14, 12, 10));
    d_frame(x, y, w, h, 2, C_GOLD_D);
    int ty = y + 10;
    if (s_state == ST_INTRO) {
        snprintf(b, sizeof(b), "SAFE %d", s_lv);
        d_text_in(x, w, ty, b, TS(3), C_GOLD);
        snprintf(b, sizeof(b), "%d WHEEL%s", s_L.wheels, s_L.wheels > 1 ? "S" : "");
        d_text_in(x, w, ty + K(34), b, TS(2), C_TEXT);
        if (s_L.time_s) {
            fmt_time(b, sizeof(b), (float)s_L.time_s);
            char c[48];
            snprintf(c, sizeof(c), "TIME %s", b);
            d_text_in(x, w, ty + K(56), c, TS(2), C_TEXT);
        }
        // (the news of the safe: two short lines at scale 2, 16 letters at most)
        int ly = ty + K(80), ly2 = ty + K(98);
        if (s_lv == 1) {
            d_text_in(x, w, ly, "FIND ONE NUMBER", TS(2), C_DIM);
        }
        if (s_lv == 3) {
            d_text_in(x, w, ly, "NEW: DIRECTION", TS(2), C_RED);
            d_text_in(x, w, ly2, "AND AN ALARM", TS(2), C_RED);
        } else if (s_lv == 4) {
            d_text_in(x, w, ly, "NEW: A GUARD", TS(2), C_RED);
            d_text_in(x, w, ly2, "FREEZE!", TS(2), C_RED);
        } else if (s_L.alarm) {
            d_text_in(x, w, ly, "ALARM ON:", TS(2), C_DIM);
            d_text_in(x, w, ly2, "TURN SLOWLY", TS(2), C_DIM);
        }
        if ((now / 400) % 2 == 0) {
            d_text_in(x, w, y + h - K(18), "GET READY", TS(2), C_GOLD);
        }
    } else if (s_state == ST_OPEN) {
        d_text_in(x, w, ty, "OPEN!", TS(4), C_GOLD);
        fmt_money(b, sizeof(b), s_safe_loot);
        char c[48];
        snprintf(c, sizeof(c), "LOOT %s", b);
        d_text_in(x, w, ty + K(42), c, TS(2), C_TEXT);
        if (s_time_bonus) {
            snprintf(c, sizeof(c), "TIME +$%lu", (unsigned long)s_time_bonus);
            d_text_in(x, w, ty + K(64), c, TS(2), C_TEXT);
        }
        if (s_clean) {
            d_text_in(x, w, ty + K(88), "CLEAN JOB +$250", TS(2), C_GREEN);
        }
        if (now - s_state_at > 900 && (now / 400) % 2 == 0) {
            d_text_in(x, w, y + h - K(18), "TAP: NEXT SAFE", TS(2), C_GOLD);
        }
    } else if (s_state == ST_FAIL) {
        d_text_in(x, w, ty + K(4), s_msg, TS(3), C_RED);
        snprintf(b, sizeof(b), "%d CHANCE%s LEFT", s_chances, s_chances == 1 ? "" : "S");
        d_text_in(x, w, ty + K(48), b, TS(2), s_chances ? C_TEXT : C_RED);
        snprintf(b, sizeof(b), "THE NUMBERS WERE");
        d_text_in(x, w, ty + K(76), b, TS(2), C_DIM);
        char c[48] = "";
        for (int i = 0; i < s_L.wheels; i++) {
            char d[6];
            snprintf(d, sizeof(d), i ? "-%d" : "%d", s_target[i]);
            strncat(c, d, sizeof(c) - strlen(c) - 1);
        }
        d_text_in(x, w, ty + K(96), c, TS(2), C_GOLD);
    } else if (s_state == ST_OVER) {
        d_text_in(x, w, ty, "CAUGHT", TS(3), C_RED);
        fmt_money(b, sizeof(b), s_loot);
        d_text_in(x, w, ty + K(34), b, TS(3), C_GOLD);
        snprintf(b, sizeof(b), "SAFES OPEN: %d", s_lv - 1);
        d_text_in(x, w, ty + K(62), b, TS(2), C_TEXT);
        if (s_new_best) {
            d_text_in(x, w, ty + K(82), "NEW BEST!", TS(2), C_GOLD);
        } else {
            fmt_money(b, sizeof(b), s_best);
            char c[48];
            snprintf(c, sizeof(c), "BEST %s", b);
            d_text_in(x, w, ty + K(84), c, TS(2), C_DIM);
        }
        if (now - s_state_at > 1000 && (now / 400) % 2 == 0) {
            d_text_in(x, w, y + h - K(18), "TAP TO PLAY", TS(2), C_GOLD);
        }
    }
}

// all the layers of one band (or of the whole screen when there is no band buffer)
static void draw_all(int64_t now)
{
    draw_steel();
    draw_torch();
    if (s_state == ST_OPEN) {
        draw_open(now);
    } else {
        draw_dial(s_state == ST_PLAY);
    }
    if (s_state == ST_TITLE) {
        draw_title(now);
    } else {
        draw_hud(now);
    }
    if (s_state == ST_INTRO || s_state == ST_FAIL || s_state == ST_OVER ||
        (s_state == ST_OPEN && now - s_state_at > 700)) {
        draw_card(now);
    }
    draw_parts();
    if (s_state == ST_PLAY) {
        draw_guard(now);
        draw_msg(DIAL_CY + DIAL_R / 2);
    }
}

static void safe_render(int64_t now)
{
    if (s_state != ST_OPEN) {
        dial_prepare(now, s_state == ST_PLAY);
    }
    if (!s_band) {
        s_y0 = 0;
        draw_all(now);  // no internal RAM for the band: draw into the frame
        return;
    }
    // draw each band in internal RAM, then copy it into the frame (one write for each pixel)
    uint16_t *fb = g_fb;
    const int full_h = gfx_h, w = gfx_w;
    const int rows = BAND_BYTES / (int)(w * sizeof(uint16_t));
    for (int y0 = 0; y0 < full_h; y0 += rows) {
        int n = full_h - y0 < rows ? full_h - y0 : rows;
        g_fb = s_band;
        gfx_h = n;
        s_y0 = y0;
        draw_all(now);
        memcpy(fb + (size_t)y0 * w, s_band, (size_t)n * w * sizeof(uint16_t));
    }
    g_fb = fb;
    gfx_h = full_h;
    s_y0 = 0;
}

// ---------------------------------------------------------------- the menu icon (smooth shapes of tfdraw)
#include "tfdraw/tfdraw.h"

// one pixel row of a smooth shape: the shape covers l[k] .. r[k] in each of 4 rows of samples (l > r: none there)
TFD_FN void sfi_row(int y, const float *l, const float *r, uint16_t c, int al)
{
    if (y < tfd_cy0 || y >= tfd_cy1) {
        return;
    }
    float lo = 1e9f, hi = -1e9f, li = -1e9f, ri = 1e9f;
    for (int k = 0; k < 4; k++) {
        if (l[k] > r[k]) {
            li = 1e9f;
            ri = -1e9f;
            continue;
        }
        lo = tfd_min(lo, l[k]);
        hi = tfd_max(hi, r[k]);
        li = tfd_max(li, l[k]);
        ri = tfd_min(ri, r[k]);
    }
    if (lo > hi) {
        return;
    }
    int sa = tfd_ce(li), sb = tfd_fl(ri);
    if (sa < sb) {
        tfd_hspan(sa, sb, y, c, al);
    } else {
        sa = sb = tfd_ce(hi) + 1;
    }
    for (int x = tfd_fl(lo); x < tfd_ce(hi); x++) {
        if (x >= sa && x < sb) {
            x = sb - 1;
            continue;
        }
        float cv = 0;
        for (int k = 0; k < 4; k++) {
            float o = tfd_min(r[k], x + 1.0f) - tfd_max(l[k], (float)x);
            if (o > 0) {
                cv += o;
            }
        }
        tfd_px(x, y, c, (int)(al * cv * 0.25f));
    }
}
// a convex polygon (n points as x, y pairs, at most 16) with a smooth edge
TFD_FN void sfi_cvx(const float *p, int n, uint16_t c, int al)
{
    float y0 = p[1], y1 = p[1], l[4], r[4], ey0[16], ey1[16], ex0[16], ek[16];
    int m = 0;
    for (int i = 0, j = n - 1; i < n && i < 16; j = i++) {
        y0 = tfd_min(y0, p[2 * i + 1]);
        y1 = tfd_max(y1, p[2 * i + 1]);
        float ay = p[2 * j + 1], by = p[2 * i + 1];
        if (ay == by) {
            continue;
        }
        int lo = ay < by ? j : i, hi = ay < by ? i : j;
        ey0[m] = p[2 * lo + 1];
        ey1[m] = p[2 * hi + 1];
        ex0[m] = p[2 * lo];
        ek[m++] = (p[2 * hi] - p[2 * lo]) / (p[2 * hi + 1] - p[2 * lo + 1]);
    }
    for (int y = tfd_fl(y0); y < tfd_ce(y1); y++) {
        if (y < tfd_cy0 || y >= tfd_cy1) {
            continue;
        }
        for (int k = 0; k < 4; k++) {
            float sy = y + 0.125f + k * 0.25f;
            l[k] = 1e9f;
            r[k] = -1e9f;
            for (int e = 0; e < m; e++) {
                if (sy < ey0[e] || sy >= ey1[e]) {
                    continue;
                }
                float xx = ex0[e] + (sy - ey0[e]) * ek[e];
                l[k] = tfd_min(l[k], xx);
                r[k] = tfd_max(r[k], xx);
            }
        }
        sfi_row(y, l, r, c, al);
    }
}
// a box of w x h with its middle at cx, cy, turned by the angle a (radians)
TFD_FN void sfi_box(float cx, float cy, float w, float h, float a, uint16_t c, int al)
{
    float ca = fcos(a) / 2, sa = fsin(a) / 2;
    float p[8] = {cx - w * ca + h * sa, cy - w * sa - h * ca, cx + w * ca + h * sa, cy + w * sa - h * ca,
                  cx + w * ca - h * sa, cy + w * sa + h * ca, cx - w * ca - h * sa, cy - w * sa + h * ca};
    sfi_cvx(p, 4, c, al);
}
// the turn of the icon dial at the time p of the loop (3 s): right, CLUNK, left, CLUNK, right, CLUNK; and the number
// of the numbers that are found (0..3)
static float safe_icon_turn(float p, int *found)
{
    static const float T0[3] = {0, 0.9f, 1.9f}, T1[3] = {0.7f, 1.7f, 2.5f}, A[4] = {0, 1.6f, -1.0f, 0};
    *found = 0;
    for (int k = 0; k < 3; k++) {
        if (p < T0[k]) {
            return A[k];
        }
        if (p < T1[k]) {
            float f = (p - T0[k]) / (T1[k] - T0[k]);
            return A[k] + (A[k + 1] - A[k]) * f * f * (3 - 2 * f);
        }
        *found = k + 1;
    }
    return 0;
}
// THE ICON: the dial of the safe turns to three numbers; at each one the dial clunks (a small jump and a ring of
// dots) and a lamp lights green; with all three the lamps flash. A loop of 3 s.
static void safe_icon(int x, int y, int s)
{
    float t = icon_time(), u = s / 100.0f, p = fmodf(t, 3.0f);
    int found;
    float ang = safe_icon_turn(p, &found);
    float clunk = 0;
    static const float TC[3] = {0.7f, 1.7f, 2.5f};
    for (int k = 0; k < 3; k++) {
        if (p >= TC[k] && p < TC[k] + 0.2f) {
            clunk = 1 - (p - TC[k]) / 0.2f;
        }
    }
    float cx = x + 44 * u, cy = y + 52 * u + clunk * 1.2f * u, R = 36 * u;
    tfd_screen();
    tfd_clip(x, y, x + s, y + s);
    // the steel door: a gradient, brushed lines, rivets in the corners
    tfd_vgrad(x, y, s, s, rgb(96, 102, 116), rgb(46, 50, 60));
    for (int k = 0; k < 9; k++) {
        tfd_rect(x, y + (int)((6 + k * 11) * u), s, 1,
                 tfd_mix(rgb(96, 102, 116), rgb(46, 50, 60), (6 + k * 11) * 256 / 100 - 10), 256);
    }
    for (int k = 0; k < 4; k++) {
        float rx = x + ((k & 1) ? 93 : 7) * u, ry = y + ((k & 2) ? 93 : 7) * u;
        tfd_disc(rx, ry, 2.6f * u, rgb(40, 42, 50), 256);
        tfd_disc(rx - 0.5f * u, ry - 0.5f * u, 2 * u, rgb(170, 176, 190), 256);
    }
    // the dial: a shadow, the chrome ring, the dark face with ticks that turn, the knob with its grips
    gfx_fill_circle((int)cx, (int)cy, (int)(R + 2 * u), rgb(214, 218, 228));  // (light on light grey: no smooth edge)
    tfd_disc(cx, cy, R - 1 * u, rgb(36, 38, 46), 256);
    for (int k = 0; k < 12; k++) {
        float a = ang + k * 0.5235988f;
        if (k % 3) {
            tfd_disc(cx + fcos(a) * (R - 5 * u), cy + fsin(a) * (R - 5 * u), 1.3f * u, rgb(220, 224, 236), 256);
            continue;
        }
        float r0 = R - 6.5f * u;
        sfi_box(cx + fcos(a) * r0, cy + fsin(a) * r0, 8 * u, 2 * u, a, rgb(255, 214, 80), 256);
    }
    for (int k = 0; k < 8; k++) {
        float a = ang + k * 0.7853982f;
        tfd_disc(cx + fcos(a) * 13 * u, cy + fsin(a) * 13 * u, 2.8f * u, rgb(150, 156, 170), 256);
    }
    tfd_disc(cx, cy, 12.5f * u, rgb(176, 182, 196), 256);
    tfd_disc(cx - 3 * u, cy - 3.5f * u, 6 * u, rgb(220, 224, 236), 256);
    tfd_disc(cx - 4.5f * u, cy - 5 * u, 2 * u, rgb(255, 255, 255), 220);
    sfi_box(cx + fcos(ang) * 6 * u, cy + fsin(ang) * 6 * u, 8 * u, 2 * u, ang, rgb(60, 62, 72), 256);
    // the marker at the top
    float mk[6] = {cx - 4 * u, cy - R - 7 * u, cx + 4 * u, cy - R - 7 * u, cx, cy - R - 1 * u};
    sfi_cvx(mk, 3, rgb(240, 60, 50), 256);
    // the clunk: a ring of dots goes out from the dial
    if (clunk > 0) {
        float f = 1 - clunk;
        for (int k = 0; k < 12; k++) {
            float a = k * 0.5235988f;
            tfd_disc(cx + fcos(a) * (R + (4 + f * 10) * u), cy + fsin(a) * (R + (4 + f * 10) * u), 1.2f * u,
                     rgb(255, 230, 140), (int)(255 * clunk));
        }
    }
    // the three lamps: green for each number that is found; all flash at the end
    for (int k = 0; k < 3; k++) {
        float lx = x + 91 * u, ly = y + (30 + k * 15) * u;
        bool on = k < found;
        if (found == 3) {
            on = fmodf(p * 8, 1.0f) < 0.6f;
        }
        tfd_disc(lx, ly, 5 * u, rgb(30, 32, 40), 256);
        if (on) {
            tfd_disc(lx, ly, 7 * u, rgb(60, 140, 80), 256);
        }
        tfd_disc(lx, ly, 3.6f * u, on ? rgb(110, 255, 140) : rgb(40, 80, 50), 256);
        tfd_disc(lx - 1.1f * u, ly - 1.1f * u, 1.1f * u, rgb(255, 255, 255), on ? 230 : 90);
    }
    tfd_noclip();
}

const app_t app_safe = {
        .name = "SAFE",
        .landscape = true,
        .wheel = BOARD_WHEEL,   // the knob is the dial
        .round = APP_ROUND_HI,  // the round frame of the panel: the dial in the middle of the circle
        .needs = 0,
        .init = safe_init,
        .enter = safe_enter,
        .leave = safe_leave,
        .input = safe_input,
        .update = safe_update,
        .render = safe_render,
        .draw_icon = safe_icon,
};
