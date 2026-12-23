#pragma once
// THE NOTICES ON A ROUND PANEL (CONFIG_TFN_WATCHFACE): the notification center as a round list, and a page for one
// notice with its whole text and its buttons. notify.c keeps the notices and calls this file while its center is open
// on a round frame.
#include <stdbool.h>
#include <stdint.h>
#include "input.h"

#include "sdkconfig.h"

#if CONFIG_TFN_WATCHFACE
#define NROUND_ON 1
void nround_open(uint32_t id);  // the list from its top; id: the page of this notice at once (0 = the list)
bool nround_back(void);         // from the page of a notice to the list; false = it is the list
void nround_input(const input_event_t *ev);
void nround_draw(int64_t now);
// the list is a page of another screen (the drawer): left gets the swipe to the left; NULL = the center has it again
void nround_host(void (*left)(const input_event_t *ev));
#else
#define NROUND_ON 0
static inline void nround_open(uint32_t id)
{
    (void)id;
}
static inline bool nround_back(void)
{
    return false;
}
static inline void nround_input(const input_event_t *ev)
{
    (void)ev;
}
static inline void nround_draw(int64_t now)
{
    (void)now;
}
#endif
