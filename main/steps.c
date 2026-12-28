// THE STEP COUNTER OF THE DAY (tfn/steps.h). The IMU task finds the steps (imu.c walk_step) and gives them to
// steps_feed(); the main loop puts them into the day and saves it. The clock of the board can be unset after a power off:
// the steps then wait in s_new until the time is known, because the day that they belong to is not.
#include "steps.h"
#if CONFIG_TFN_STEPS
#include <stdatomic.h>
#include "alarm.h"
#include "board.h"
#include "imu.h"
#include "settings.h"
#include "steps_core.h"

#define SAVE_EACH 100  // steps: an empty battery loses at most these

static volatile bool s_on;
static atomic_uint_least32_t s_new;  // counted by the IMU task, not in s_day yet
static volatile uint32_t s_day;      // steps_core.h: the day and its steps
static uint32_t s_saved;             // the word in the store

void steps_init(void)
{
    s_on = store_get("steps_on", 0);
    s_day = s_saved = store_get("steps_day", 0);
}

bool steps_on(void)
{
    return s_on && !BOARD_IMU_WHEEL && imu_ok();  // (the wheel of a knob is no walk)
}

void steps_set_on(bool on)
{
    s_on = on;
    store_set("steps_on", on);
}

void steps_feed(int64_t now_us)
{
    static steps_row_t row;
    if (s_on && !BOARD_IMU_WHEEL) {
        atomic_fetch_add(&s_new, steps_row(&row, now_us));
    }
}

void steps_tick(void)
{
    if (!atomic_load(&s_new) || !clock_time_ok()) {
        return;
    }
    s_day = steps_add(s_day, clock_local(), atomic_exchange(&s_new, 0));
    if (s_day - s_saved >= SAVE_EACH) {  // (also a new day)
        steps_save();
    }
}

void steps_save(void)
{
    if (s_saved != s_day) {
        s_saved = s_day;
        store_set("steps_day", s_saved);
    }
}

uint32_t steps_today(void)
{
    const uint32_t n = atomic_load(&s_new);
    return clock_time_ok() ? steps_add(s_day, clock_local(), n) & STEPS_MAX : (s_day & STEPS_MAX) + n;
}
#endif  // CONFIG_TFN_STEPS
