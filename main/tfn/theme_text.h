#pragma once
// THE TEXT OF A SYSTEM SCREEN IN THE FACE OF THE THEME: after this header, each ui_text, ui_text_c and ui_text_w call
// of the file takes the face of the active theme for a system face (theme_kf(): Lato in AMOLED NERO, the same face in
// CLASSIC). The system screens of the firmware and the round WEATHER include this file (the other apps keep their
// faces). With CONFIG_TFN_THEMES off, it changes nothing.
#include "theme.h"
#include "uikit.h"

#if CONFIG_TFN_THEMES
// the face of the theme for the text s; a text with a letter over Latin-1 (a UTF-8 lead byte 0xC4 or more: Hebrew)
// keeps the system face, which has those letters
static inline const kfont_t *theme_kf_text(const kfont_t *f, const char *s)
{
    for (const unsigned char *p = (const unsigned char *)s; p && *p; p++) {
        if (*p >= 0xC4) {
            return f;
        }
    }
    return theme_kf(f);
}
#define ui_text(f, x, base, s, c)    ui_text(theme_kf_text(f, s), x, base, s, c)
#define ui_text_c(f, cx, base, s, c) ui_text_c(theme_kf_text(f, s), cx, base, s, c)
#define ui_text_w(f, s)              ui_text_w(theme_kf_text(f, s), s)
#endif
