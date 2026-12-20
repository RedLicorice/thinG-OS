#pragma once
// THE DIAL GESTURES, the math (CONFIG_TFN_DIAL; main/dial.h is the OS part). A board with a motion sensor and no wheel
// gets a virtual wheel: a TWIST of the board about the normal of its screen, as a dial, gives wheel steps, and a KNOCK
// on the case gives a push of the wheel (a DOUBLE KNOCK: back). This file is plain C with no ESP-IDF call:
// main/dial.c feeds it the samples of the IMU task, and tests/unit/test_dial.c feeds it recorded and made traces.
//
// TWIST: the gyro rate about the screen normal (-w[2] of the frame of imu.c: + = clockwise as the user looks at the
// screen) is summed when it is over a dead band (hand tremor) and when the turn is mostly about that axis (a wave of
// the board is no twist). One step at each DETENT of rotation; a step back needs HYST more (no double step at the edge
// of a detent). A pause of DIAL_IDLE_MS clears the part of a detent: each twist starts from zero.
// KNOCK: the high-pass of the accelerometer (the reading less a slow mean) goes over a threshold in a short burst (an
// excursion), with no motion of the board before it (DIAL_QUIET_PRE_MS) and none after it (DIAL_QUIET_POST_MS). A
// knock within DIAL_TOUCH_MS of a touch of the panel is a finger on the glass, not a knock; a knock during a twist is
// a part of the twist. A second knock within DIAL_DOUBLE_MS of the first is a DOUBLE KNOCK. So a single knock is told
// DIAL_DOUBLE_MS after its spike.
#include <stdbool.h>
#include <stdint.h>

enum {
    DIAL_OFF,  // the store values of SETUP > DIAL GESTURES (store "dial")
    DIAL_LOW,
    DIAL_NORMAL,
    DIAL_HIGH,
    DIAL_CHOICES
};

#define DIAL_IDLE_MS       600    // no twist this long: the part of a detent goes
#define DIAL_TWIST_MS      300    // a twist is "in progress" this long after its last fast sample
#define DIAL_QUIET_PRE_MS  150    // a knock needs this much calm before its burst
#define DIAL_QUIET_POST_MS 100    // ... and after it
#define DIAL_DOUBLE_MS     450    // the second knock of a double: this long after the first spike at most
#define DIAL_DOUBLE_MIN_MS 120    // ... and this long at least (one burst that rings is not two knocks)
#define DIAL_BURST_MS      160    // the longest burst of a knock (the accelerometer filter of the QMI8658 is 6 Hz)
#define DIAL_TOUCH_MS      250    // a touch this near a knock: the knock was the finger
#define DIAL_QUIET_G       0.05f  // the high-pass under this: calm
#define DIAL_MOVE_RAD      0.6f   // the gyro over this (rad/s, about 34 deg/s): the board moves (no calm)
#define DIAL_MAX_G         3.0f   // a burst over this is a drop or a hit, not a knock

// the reasons of a refused knock (dial_out_t.why, the "dial" log)
enum {
    DIAL_OK,
    DIAL_NO_CALM_BEFORE,
    DIAL_NO_CALM_AFTER,
    DIAL_TOO_LONG,
    DIAL_TOO_HARD,
    DIAL_TOUCH,
    DIAL_TWISTING
};

typedef struct {
    float step_deg;  // one detent
    float hyst_deg;  // a step back needs this much more
    float dead_dps;  // a slower turn is not summed
    float knock_g;   // the high-pass peak of a knock
} dial_cfg_t;

// the result of one sample
typedef struct {
    int steps;         // wheel steps (+ = clockwise)
    int knocks;        // single knocks told now
    int doubles;       // double knocks told now
    int refused;       // knocks refused now (why: the reason of the last one)
    int why;           // DIAL_* reason
    float peak_g;      // the peak of the last knock told or refused
    int64_t spike_us;  // the time of the burst of the last knock told or refused
} dial_out_t;

typedef struct {
    dial_cfg_t cfg;
    int64_t last_us;  // the last sample (0 = none yet)
    // twist
    float acc;  // degrees since the last detent
    int dir;    // the direction of the last step (0 = none in this twist)
    int64_t twist_us;
    bool fast;  // the sample before was over the dead band
    // knock: the slow mean of the accelerometer, the calm, the burst now
    float lp[3];
    int64_t calm_since_us;  // the board is calm since (0 = not calm now)
    int64_t move_us;        // the last sample with the gyro over DIAL_MOVE_RAD
    bool burst;
    int64_t burst_us, pre_ms;  // the start of the burst now; the calm before it (ms)
    float peak;
    // a knock that waits: its end of burst, its calm after, and a first knock that waits for a second one
    int64_t cand_us, cand_end_us, cand_pre_ms;
    float cand_peak;
    int64_t first_us;  // a told-out single knock waits until first_us + DIAL_DOUBLE_MS (0 = none)
    float first_peak;
    // the touches of the panel (dial_core_touch)
    int64_t touch_us[4];
    int touch_n;
    bool finger;
} dial_core_t;

// the config of a sensitivity (DIAL_LOW .. DIAL_HIGH)
void dial_core_cfg(dial_cfg_t *c, int sens);
void dial_core_init(dial_core_t *d, int sens);
// One sample of the sensor at t_us: a = the accelerometer (g), w = the gyro (rad/s), both in the frame of imu.c. out
// gets the steps and knocks of this sample (it is cleared first).
void dial_core_feed(dial_core_t *d, int64_t t_us, const float a[3], const float w[3], dial_out_t *out);
// An event of the touch panel at t_us; down = a finger is on the glass after it
void dial_core_touch(dial_core_t *d, int64_t t_us, bool down);
// a twist is in progress (the auto-rotation waits)
bool dial_core_twisting(const dial_core_t *d, int64_t t_us);
// the name of a reason
const char *dial_core_why(int why);
