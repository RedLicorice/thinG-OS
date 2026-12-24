#pragma once
// THE LED RING: the lights around the base of a desk knob (BOARD_LED_RING of boards/<kind>/board_caps.h = its LEDs;
// 0 = no ring, and each call here is empty). led_ring_core.h tells what it shows.
#include <stdbool.h>
#include "board.h"

typedef enum {
    LED_START_OFF,   // a touch ended it
    LED_START_WORD,  // the word comes, then it waits for the system
    LED_START_BANG,  // the wait ends: the explosion
} led_start_t;

#if BOARD_LED_RING

void led_ring_init(void);  // main.c, after the settings and the theme
// the light of SETUP > RING LIGHT (store "ring"): 0 = OFF, 1 = LIGHT, 2 = NORMAL (the default), 3 = STRONG
int led_ring_level(void);
void led_ring_set_level(int level);
// SETUP > RING GLOW (store "ring_glow"): a weak light while the screen is on (default ON)
bool led_ring_glow(void);
void led_ring_set_glow(bool on);

void led_ring_screen(bool on);          // the screen went on or off
void led_ring_step_isr(int way);        // the interrupt of the knob: one step, +1 = clockwise
void led_ring_arc(int value, int max);  // a value that the user changes now (the volume); it can be over max
void led_ring_notice(void);             // the banner of a notice shows
void led_ring_alarm(int ms);            // an alarm sounds for ms
#if CONFIG_TFN_STARTUP_ANIM
void led_ring_startup(led_start_t part);  // the parts of the start animation (startup_anim.h)
#endif
void led_ring_refresh(void);        // the theme or the turn of the picture changed
void led_ring_console(char *args);  // the console "ring"

#else

static inline void led_ring_init(void)
{
}
static inline void led_ring_screen(bool on)
{
    (void)on;
}
static inline void led_ring_arc(int value, int max)
{
    (void)value;
    (void)max;
}
static inline void led_ring_notice(void)
{
}
static inline void led_ring_alarm(int ms)
{
    (void)ms;
}
static inline void led_ring_refresh(void)
{
}
static inline void led_ring_startup(led_start_t part)
{
    (void)part;
}

#endif
