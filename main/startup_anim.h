#pragma once
// THE START ANIMATION (CONFIG_TFN_STARTUP_ANIM; a round panel): the logo of thinG OS at the start of the board. A light
// bursts, its dust makes the word "thinG", the G explodes, and its ticks fly to the edge as the ticks of the home
// screen, which fades in. The ring of lights of a knob shows its own part (led_ring_core.h).
// main.c calls it one time, on the app task, before the first frame of the main loop.
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#if CONFIG_TFN_STARTUP_ANIM

// Shows the animation (2.5 s; a touch ends it). home(t) draws the frame of the home screen into g_fb. It returns at
// once when the frame is not round, when the store key "start_anim" is 0, or with no memory.
void startup_anim_run(void (*home)(int64_t t));

#else

static inline void startup_anim_run(void (*home)(int64_t t))
{
    (void)home;
}

#endif
