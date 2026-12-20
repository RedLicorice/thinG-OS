// ANY-ANGLE ROTATION: the angle of the board for the flush of board_am175.c (rotate.h). The main task calls
// rot_tick() once a frame; the flush task and the touch task read the angle with rot_residual() (one float: no lock).
// The console "rot" and the SETUP row ROTATE set the mode. No memory of its own.

#include "rotate.h"

#if CONFIG_TFN_FREE_ROTATE

#include <math.h>
#include "gfx.h"
#include "imu.h"
#include "settings.h"
#include "dial.h"

#define ROT_FLAT_G 0.35f  // less gravity in the panel plane: the board is flat, theta stays
#define ROT_TAU_S  0.12f  // the low-pass of the gravity vector
#define ROT_DEAD   1.5f   // FREE: the dead band (degrees): no jitter of the picture
#define ROT_HYST   10.0f  // 8-WAY: the hysteresis past the middle between two steps (degrees)
#define ROT_STEP   45.0f  // 8-WAY: the step
#define RAD_TO_DEG 57.29577951f

static volatile int s_mode = ROT_4WAY;  // the mode now
static int s_saved = -1;                // the saved mode (-1: not read yet)
static volatile bool s_forced;
static volatile bool s_theta_ok;       // theta came from the IMU (or the console); false: no turn yet
static volatile float s_theta;         // degrees, (-180, 180]
static float s_gx, s_gy;               // the gravity in the panel plane, low-pass
static int64_t s_last;                 // ms of the last rot_tick (0: none)
static volatile int s_frame_req = -1;  // rot_test_frame(): the frame for the main task (-1: none)

// an angle to (-180, 180]
static float wrap180(float a)
{
    while (a > 180.0f) {
        a -= 360.0f;
    }
    while (a <= -180.0f) {
        a += 360.0f;
    }
    return a;
}

int rot_mode_saved(void)
{
    if (s_saved < 0) {
        const uint32_t m = store_get("rot_mode", ROT_4WAY);
        s_saved = m < ROT_MODES ? (int)m : ROT_4WAY;
        if (!s_forced) {
            s_mode = s_saved;
        }
    }
    return s_saved;
}

int rot_mode(void)
{
    return s_mode;
}

void rot_set_mode(int mode)
{
    mode = mode >= 0 && mode < ROT_MODES ? mode : ROT_4WAY;
    s_saved = mode;
    store_set("rot_mode", (uint32_t)mode);
    if (!s_forced) {
        s_mode = mode;
    }
}

void rot_force(float deg)
{
    s_theta = wrap180(deg);
    s_theta_ok = true;
    s_forced = true;
    s_mode = ROT_FREE;
}

void rot_auto(void)
{
    s_forced = false;
    s_theta_ok = false;  // (no turn until the IMU gives an angle: the board can be flat)
    s_mode = rot_mode_saved();
    s_last = 0;  // (the filter starts again from the IMU)
}

bool rot_forced(void)
{
    return s_forced;
}

float rot_theta(void)
{
    return s_theta;
}

float rot_base_deg(int orient)
{
    switch (orient & 3) {
    case ORIENT_PORTRAIT:
        return 0.0f;
    case ORIENT_PORTRAIT_FLIP:
        return 180.0f;
    case ORIENT_LAND_A:
        return 90.0f;  // (logical down = physical -x: gravity to the left)
    default:
        return -90.0f;
    }
}

float rot_residual(int orient)
{
    if (s_mode == ROT_4WAY || !s_theta_ok) {
        return 0.0f;
    }
    if (!s_forced && (!g_settings.auto_rotate || !imu_ok())) {
        return 0.0f;
    }
    return wrap180(s_theta - rot_base_deg(orient));
}

// FREE: theta follows the raw angle, but only past the dead band (a still board gives a still picture)
static void follow_free(float raw)
{
    const float d = wrap180(raw - s_theta);
    if (fabsf(d) > ROT_DEAD) {
        s_theta = wrap180(s_theta + d - copysignf(ROT_DEAD, d));
    }
}

// 8-WAY: theta goes to the nearest step of 45 degrees when the raw angle is ROT_HYST past the middle of two steps
// (or at once when theta is not on a step: the mode changed)
static void follow_8way(float raw)
{
    const float d = wrap180(raw - s_theta);
    const bool on_step = fabsf(s_theta - ROT_STEP * roundf(s_theta / ROT_STEP)) < 0.01f;
    if (!on_step || fabsf(d) > ROT_STEP / 2 + ROT_HYST) {
        s_theta = wrap180(ROT_STEP * roundf(raw / ROT_STEP));
    }
}

void rot_test_frame(int mode)
{
    s_frame_req = mode < 0 ? 0 : mode > 2 ? 2 : mode;
}

void rot_tick(int64_t t)
{
    rot_mode_saved();  // (the first call reads the store)
    const int fr = s_frame_req;
    if (fr >= 0) {
        s_frame_req = -1;
        gfx_set_native(fr);  // (before the render of this frame)
    }
    if (s_forced || !imu_ok()) {
        return;
    }
    if (dial_rot_hold()) {
        s_last = t;  // (a twist of the dial gestures turns the menu, not the picture: the angle waits)
        return;
    }
    float gx, gy, gz;
    imu_gravity_phys(&gx, &gy, &gz);
    if (s_last == 0) {
        s_gx = gx;
        s_gy = gy;
    } else {
        float dt = (float)(t - s_last) / 1000.0f;
        dt = dt < 0 ? 0 : dt > 0.2f ? 0.2f : dt;
        const float k = dt / (ROT_TAU_S + dt);
        s_gx += k * (gx - s_gx);
        s_gy += k * (gy - s_gy);
    }
    s_last = t;
    if (sqrtf(s_gx * s_gx + s_gy * s_gy) < ROT_FLAT_G) {
        return;  // (flat: hold the last theta)
    }
    const float raw = atan2f(-s_gx, s_gy) * RAD_TO_DEG;
    if (!s_theta_ok) {
        s_theta = wrap180(raw);  // (the first angle: no dead band, no step yet)
        s_theta_ok = true;
    }
    if (s_mode == ROT_8WAY) {
        follow_8way(raw);
    } else if (s_mode == ROT_FREE) {
        follow_free(raw);
    } else {
        s_theta = wrap180(raw);  // (4-WAY: not used by the flush; the console shows it)
    }
}

#endif  // CONFIG_TFN_FREE_ROTATE
