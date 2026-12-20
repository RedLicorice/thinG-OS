#pragma once
// THE DIAL GESTURES (CONFIG_TFN_DIAL, the AMOLED-1.75C): the board is its own wheel. A twist of the board about the
// normal of its screen gives wheel steps (input_wheel(), + = clockwise), a knock on the case a push of the wheel
// (input_wheel_presses()), a double knock BACK, through the same input path as the wheel of the Watcher. The math is in
// dial_core.c (a host unit test); this part feeds it the IMU samples, takes the touches, and gives the gestures to the
// app that reads the wheel (app_t.wheel) while the screen is on. SETUP > DIAL GESTURES: OFF, LOW, NORMAL, HIGH (store
// "dial"). The console "dial" injects twists, knocks and finger taps through the same path, and "imu trace" records
// the samples (the traces of tests/unit/vectors/). Each step and knock has a line in the log (tag "dial"). When the
// option is off, each hook is an empty inline function.
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#if CONFIG_TFN_DIAL
// the IMU task (imu.c), at each fast sample: t_us, the accelerometer (g) and the gyro (rad/s) in the frame of imu.c
void dial_sample(int64_t t_us, const float a[3], const float w[3]);
// main.c: an event of the touch panel (down = a finger stays on the glass after it)
void dial_touch(bool down);
// main.c, once a frame: the gestures go to the wheel input when active (the app reads the wheel, the screen is on, no
// panel). Returns the double knocks (main.c: back, as the PWR key).
int dial_poll(bool active);
// rotate.c and main.c: the auto-rotation waits (a twist now, or a step in the last second)
bool dial_rot_hold(void);
// SETUP > DIAL GESTURES (DIAL_OFF .. DIAL_HIGH of dial_core.h)
int dial_setting(void);
void dial_set_setting(int v);
// the console: "dial ..." and "imu trace <s>"
void con_dial(char *cmd);
void dial_trace(int secs);
#else
static inline void dial_sample(int64_t t_us, const float a[3], const float w[3])
{
    (void)t_us;
    (void)a;
    (void)w;
}
static inline void dial_touch(bool down)
{
    (void)down;
}
static inline int dial_poll(bool active)
{
    (void)active;
    return 0;
}
static inline bool dial_rot_hold(void)
{
    return false;
}
#endif
