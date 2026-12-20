// THE DIAL GESTURES (dial.h): the IMU samples to dial_core.c, its gestures to the wheel input, the console "dial" and
// "imu trace".
#include "dial.h"

#if CONFIG_TFN_DIAL
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "board.h"
#include "dial_core.h"
#include "gfx.h"
#include "haptic.h"
#include "input.h"
#include "settings.h"

static const char *TAG = "dial";

#ifndef CONFIG_TFN_DIAL_DEFAULT
#define CONFIG_TFN_DIAL_DEFAULT DIAL_NORMAL
#endif

// the core and what it told: the IMU task writes, the main task reads (under s_mux)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static dial_core_t s_core;
static int s_setting = -1;  // (-1 = not read yet)
static int s_steps, s_knocks, s_doubles;
static int s_refused, s_why;
static float s_peak;
static int64_t s_spike_us;
// the counts since the start or "dial reset" (the console "dial stats")
static int s_n_steps, s_n_knocks, s_n_doubles, s_n_refused, s_n_used, s_n_dropped;
static int64_t s_last_step_us;  // the last step that went to the app (the auto-rotation waits 1 s after it)
static bool s_active;

// the injection of the console: a twist (deg/s on the screen axis, a bell from inj_t0 for inj_dur) and a knock (a bump
// of the accelerometer from bump_t0)
static int64_t s_inj_t0, s_inj_dur, s_bump_t0, s_bump2_t0;
static float s_inj_peak, s_bump_g;

// "imu trace": the samples in PSRAM
typedef struct {
    int64_t t;
    float a[3], w[3];
} trace_t;
static trace_t *s_tr;
static volatile int s_tr_n, s_tr_max;

int dial_setting(void)
{
    if (s_setting < 0) {
        s_setting = (int)store_get("dial", CONFIG_TFN_DIAL_DEFAULT);
        s_setting = s_setting >= DIAL_CHOICES ? DIAL_NORMAL : s_setting;
        portENTER_CRITICAL(&s_mux);
        dial_core_init(&s_core, s_setting);
        portEXIT_CRITICAL(&s_mux);
    }
    return s_setting;
}

void dial_set_setting(int v)
{
    v = v < 0 || v >= DIAL_CHOICES ? DIAL_NORMAL : v;
    store_set("dial", (uint32_t)v);
    s_setting = v;
    portENTER_CRITICAL(&s_mux);
    dial_core_init(&s_core, v);
    portEXIT_CRITICAL(&s_mux);
    ESP_LOGI(TAG, "setting %d", v);
}

// the injected parts of a sample (the console): a smooth bell of turn rate, a knock bump of the accelerometer
static void inject(int64_t t, float a[3], float w[3])
{
    if (s_inj_dur && t >= s_inj_t0) {
        const float u = (float)(t - s_inj_t0) / (float)s_inj_dur;
        if (u < 1.0f) {
            w[2] -= s_inj_peak * 0.5f * (1.0f - cosf(6.2831853f * u)) * 0.01745329f;  // (-w[2] is clockwise)
        } else {
            s_inj_dur = 0;
        }
    }
    const int64_t b0[2] = {s_bump_t0, s_bump2_t0};
    for (int i = 0; i < 2; i++) {
        if (b0[i] && t >= b0[i] && t < b0[i] + 200000) {
            const float s = (float)(t - b0[i]) / 15000.0f;  // (the 6 Hz filter of the sensor: a bump of 80 ms)
            const float g = s_bump_g * s * expf(1.0f - s);
            a[0] += g * 0.6f;
            a[1] += g * 0.3f;
            a[2] += g * 0.74f;
        }
    }
}

void dial_sample(int64_t t_us, const float a_in[3], const float w_in[3])
{
    if (s_setting <= DIAL_OFF && !s_tr_max) {
        return;  // (OFF, or the main task has not read the setting yet)
    }
    float a[3] = {a_in[0], a_in[1], a_in[2]}, w[3] = {w_in[0], w_in[1], w_in[2]};
    inject(t_us, a, w);
    const int n = s_tr_n;
    if (s_tr && n < s_tr_max) {
        s_tr[n] = (trace_t){t_us, {a[0], a[1], a[2]}, {w[0], w[1], w[2]}};
        s_tr_n = n + 1;
    }
    dial_out_t o;
    portENTER_CRITICAL(&s_mux);
    dial_core_feed(&s_core, t_us, a, w, &o);
    s_steps += o.steps;
    s_knocks += o.knocks;
    s_doubles += o.doubles;
    if (o.refused || o.knocks || o.doubles) {
        s_refused += o.refused;
        s_why = o.why;
        s_peak = o.peak_g;
        s_spike_us = o.spike_us;
    }
    portEXIT_CRITICAL(&s_mux);
}

void dial_touch(bool down)
{
    const int64_t t = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    dial_core_touch(&s_core, t, down);
    portEXIT_CRITICAL(&s_mux);
}

bool dial_rot_hold(void)
{
    if (!s_active) {
        return false;
    }
    const int64_t t = esp_timer_get_time();
    portENTER_CRITICAL(&s_mux);
    const bool tw = dial_core_twisting(&s_core, t);
    portEXIT_CRITICAL(&s_mux);
    return tw || (s_last_step_us && t - s_last_step_us < 1000000);
}

int dial_poll(bool active)
{
    s_active = active && dial_setting() != DIAL_OFF;
    portENTER_CRITICAL(&s_mux);
    const int st = s_steps, kn = s_knocks, db = s_doubles, rf = s_refused, why = s_why;
    const float pk = s_peak;
    const int64_t at = s_spike_us;
    s_steps = s_knocks = s_doubles = s_refused = 0;
    portEXIT_CRITICAL(&s_mux);
    if (!st && !kn && !db && !rf) {
        return 0;
    }
    const char *use = s_active ? "used" : "not here (no wheel app, or the screen is off)";
    const int64_t ago = (esp_timer_get_time() - at) / 1000;
    if (st) {
        ESP_LOGI(TAG, "step %+d (twist): %s", st, use);
        s_n_steps += abs(st);
    }
    if (kn) {
        ESP_LOGI(TAG, "knock x%d (peak %.2f g, %lld ms ago): %s", kn, (double)pk, (long long)ago, use);
        s_n_knocks += kn;
    }
    if (db) {
        ESP_LOGI(TAG, "double knock x%d (peak %.2f g, %lld ms ago): %s", db, (double)pk, (long long)ago,
                 s_active ? "used: BACK" : use);
        s_n_doubles += db;
    }
    if (rf) {
        ESP_LOGI(TAG, "knock refused x%d: %s (peak %.2f g, %lld ms ago)", rf, dial_core_why(why), (double)pk,
                 (long long)ago);
        s_n_refused += rf;
    }
    if (!s_active) {
        s_n_dropped += abs(st) + kn + db;
        return 0;
    }
    s_n_used += abs(st) + kn + db;
    if (st) {
        input_wheel_add(st);
        s_last_step_us = esp_timer_get_time();
        if (BOARD_HAPTIC) {
            haptic_ui();  // (the detent: a tick of the motor)
        }
    }
    for (int i = 0; i < kn; i++) {
        input_wheel_press_add();
    }
    return db;
}

// ---------------------------------------------------------------- the console

void dial_trace(int secs)
{
    // "imu trace <s>": the samples of the dial (after the injection) for s seconds, then one line each:
    // t_us,ax,ay,az,wx,wy,wz (g and rad/s, the frame of imu.c). A trace for tests/unit/vectors/.
    secs = secs < 1 ? 1 : secs > 60 ? 60 : secs;
    const int max = secs * 210;
    trace_t *tr = heap_caps_malloc((size_t)max * sizeof(trace_t), MALLOC_CAP_SPIRAM);
    if (!tr) {
        ESP_LOGW(TAG, "imu trace: no memory");
        return;
    }
    s_tr_n = 0;
    s_tr = tr;
    s_tr_max = max;
    ESP_LOGI(TAG, "imu trace: %d s", secs);
    vTaskDelay(pdMS_TO_TICKS(secs * 1000 + 50));
    s_tr_max = 0;
    vTaskDelay(pdMS_TO_TICKS(20));  // (the IMU task leaves the buffer)
    const int n = s_tr_n;
    s_tr = NULL;
    printf("TRACE BEGIN %d\n", n);
    for (int i = 0; i < n; i++) {
        printf("%lld,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", (long long)tr[i].t, (double)tr[i].a[0], (double)tr[i].a[1],
               (double)tr[i].a[2], (double)tr[i].w[0], (double)tr[i].w[1], (double)tr[i].w[2]);
        if (i % 50 == 49) {
            vTaskDelay(1);  // (the watchdog of the console task)
        }
    }
    printf("TRACE END\n");
    heap_caps_free(tr);
}

static void dial_stats(void)
{
    ESP_LOGI(TAG,
             "dial: setting %d, %s; since the reset: %d steps, %d knocks, %d double knocks, %d refused; %d used, "
             "%d not used",
             dial_setting(), s_active ? "active" : "not active", s_n_steps, s_n_knocks, s_n_doubles, s_n_refused,
             s_n_used, s_n_dropped);
}

void con_dial(char *cmd)
{
    // "dial stats" | "dial reset" | "dial set 0..3" | "dial step N" (a twist of N detents, + = clockwise) |
    // "dial knock [g]" | "dial double" | "dial tap [x y]" (a finger tap at the logical point and its bump: no knock)
    (void)cmd;
    char *a = strtok(NULL, " \t\r\n"), *b = strtok(NULL, " \t\r\n"), *c = strtok(NULL, " \t\r\n");
    const int64_t t = esp_timer_get_time() + 20000;
    if (!a || !strcmp(a, "stats")) {
        dial_stats();
    } else if (!strcmp(a, "reset")) {
        s_n_steps = s_n_knocks = s_n_doubles = s_n_refused = s_n_used = s_n_dropped = 0;
        dial_stats();
    } else if (!strcmp(a, "set") && b) {
        dial_set_setting(atoi(b));
    } else if (!strcmp(a, "step")) {
        // a smooth twist through the middle of the last detent: N steps exactly
        dial_cfg_t cfg;
        dial_core_cfg(&cfg, dial_setting());
        const int n = b ? atoi(b) : 1;
        const float deg = ((float)abs(n) + 0.5f) * cfg.step_deg, dur = deg / 90.0f < 0.25f ? 0.25f : deg / 90.0f;
        s_inj_peak = (n < 0 ? -2.0f : 2.0f) * deg / dur;
        s_inj_dur = (int64_t)(dur * 1e6f);
        s_inj_t0 = t;
        ESP_LOGI(TAG, "inject: a twist of %.0f deg in %.2f s", (double)(n < 0 ? -deg : deg), (double)dur);
    } else if (!strcmp(a, "knock") || !strcmp(a, "double")) {
        s_bump_g = a[0] == 'k' && b ? (float)atof(b) : 0.5f;
        s_bump2_t0 = a[0] == 'd' ? t + 250000 : 0;
        s_bump_t0 = t;
        ESP_LOGI(TAG, "inject: %s of %.2f g", a[0] == 'd' ? "a double knock" : "a knock", (double)s_bump_g);
    } else if (!strcmp(a, "tap")) {
        // the bump comes first, the finger 20 ms after it (a finger on the glass shakes the board as it lands)
        int px, py;
        gfx_logical_to_touch(b && c ? atoi(b) : gfx_w / 2, b && c ? atoi(c) : 40, &px, &py);
        s_bump_g = 0.5f;
        s_bump2_t0 = 0;
        s_bump_t0 = t;
        vTaskDelay(pdMS_TO_TICKS(40));
        input_virtual_finger(px, py, esp_timer_get_time() / 1000 + 80);
        ESP_LOGI(TAG, "inject: a finger tap at %d %d and its bump", px, py);
    } else {
        ESP_LOGI(TAG, "dial stats | reset | set 0..3 | step N | knock [g] | double | tap [x y]");
    }
}
#endif
