#pragma once
// ANY-ANGLE ROTATION (CONFIG_TFN_FREE_ROTATE, the AMOLED-1.75C). rotate.c finds the angle of the board (the main task
// calls rot_tick() once a frame); the flush of board_am175.c turns the picture by the residual angle (rot_residual())
// on top of the four orientations of gfx. The mode (4-WAY, 8-WAY, FREE) is the store key "rot_mode". When the option
// is off, each hook is an empty inline function.
//
// THE ANGLE theta: the direction of gravity in the panel plane, in degrees, + = clockwise as the user looks at the
// screen; 0 = gravity along the physical +y (ORIENT_PORTRAIT). The angles of the orientations: PORTRAIT 0,
// LAND_A 90, PORTRAIT_FLIP 180, LAND_B -90. The residual phi = theta - the angle of the orientation, in (-180, 180].

#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

enum {
    ROT_4WAY,  // the four orientations only (no residual turn)
    ROT_8WAY,  // theta in steps of 45 degrees
    ROT_FREE,  // theta at any angle (smooth)
    ROT_MODES
};

#if CONFIG_TFN_FREE_ROTATE
// the main task, once a frame: the angle from the IMU (t = ms)
void rot_tick(int64_t t);
// the mode now (ROT_*): the saved mode, or FREE after a "rot <deg>" of the console
int rot_mode(void);
// the saved mode (the SETUP row)
int rot_mode_saved(void);
// set and save the mode (ROT_*)
void rot_set_mode(int mode);
// the console "rot <deg>": a fixed theta (no IMU) and the mode FREE until rot_auto() or a restart
void rot_force(float deg);
// the console "rot auto": theta from the IMU again, the saved mode
void rot_auto(void);
// a fixed theta of the console is on
bool rot_forced(void);
// theta now (degrees)
float rot_theta(void);
// a test (the console "rot frame N"): the frame of the app now: 0 = the CoreS3 frame, 1 = the round frame 412,
// 2 = the round frame 466 (gfx_set_native(); the main task sets it; the next app has its own frame again)
void rot_test_frame(int mode);
// the angle of an orientation (orient_t): 0, 180, 90, -90
float rot_base_deg(int orient);
// phi for a frame in this orientation (orient_t); 0 in 4-WAY, with AUTO ROTATE off, with no IMU, or before the
// first angle (a flat board at the start)
float rot_residual(int orient);

// The board (board_am175.c):
// the orient bits and phi of the last frame on the panel
void board_rot_shown(int *orient, float *phi);
// "pshot": a copy of the panel (PANEL x PANEL, RGB565 with the bytes in the bus order = big-endian, as "shot"). The
// first call makes the copy (PSRAM) and waits for a full frame. The copy stays still until board_pshot_end(). NULL =
// no memory or no frame.
const uint16_t *board_pshot_begin(int *w, int *h);
// the copy follows the panel again
void board_pshot_end(void);
#else
static inline void rot_tick(int64_t t)
{
    (void)t;
}
#endif
