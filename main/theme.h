#pragma once
// THE THEMES, the OS part: the start and the change of the theme. The public part (the API of the apps: the palette,
// the glass, the faces) is tfn/theme.h. main.c calls theme_init() after the settings load; SETUP > THEME calls
// theme_set() in the main task. With CONFIG_TFN_THEMES off, these are empty.
#include "tfn/theme.h"

#if CONFIG_TFN_THEMES
// read the theme of the store key "theme" (CLASSIC when there is none)
void theme_init(void);
// make t the active theme at once, and keep it in the store
void theme_set(theme_id_t t);
#else
static inline void theme_init(void)
{
}
#endif
