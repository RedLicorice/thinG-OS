#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/steps.h.
#include "sdkconfig.h"
#include "tfn/steps.h"

#if CONFIG_TFN_STEPS
void steps_init(void);            // after settings_load(), before imu_init()
void steps_feed(int64_t now_us);  // the IMU task: a step
void steps_tick(void);            // the main loop: the new steps go into the day
void steps_save(void);            // the main task, before a power off
#else
static inline void steps_init(void)
{
}
static inline void steps_feed(int64_t now_us)
{
    (void)now_us;
}
static inline void steps_tick(void)
{
}
static inline void steps_save(void)
{
}
#endif
