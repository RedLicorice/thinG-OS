#pragma once
// A ROW OF A ROUND SETTINGS LIST (cclist.h): a glass pill as wide as the circle there, the name at its left, the value
// at its right (sw: a colour spot next to it, 0 = none). A row near the rim with too little room shows the name only.
// For the system pages of a round panel: the settings of a watch face (watchface.c), SETUP > UPDATES (updater_page.c).
// Include it after theme_text.h.
#include "clockcore/cclist.h"
#include "tfn/theme_text.h"

static inline void round_row(const ccl_t *l, int i, const char *name, const char *val, uint16_t sw)
{
    const int y = ccl_row_y(l, i), h = l->rh - 8;
    if (y + h <= l->top || y >= l->bot) {
        return;
    }
    int x, w;
    ccl_row_box(l, y, h, 16, &x, &w);
    theme_glass_box(x, y, w, h, h / 2, i == ccl_focus(l) ? THEME_GLASS_KEY : THEME_GLASS_CARD);
    const int base = y + h / 2 + KF_NAME.asc / 2, vw = ui_text_w(&KF_NAME, val);
    if (!val[0] || ui_text_w(&KF_NAME, name) + vw + h > w) {
        ui_text_c(&KF_NAME, x + w / 2, base, name, theme_role(THEME_R_TEXT));
        return;
    }
    ui_text(&KF_NAME, x + h / 3 + 6, base, name, theme_role(THEME_R_TEXT));
    ui_text(&KF_NAME, x + w - h / 3 - 6 - vw, base, val, sw ? sw : theme_role(THEME_R_GOLD));
    if (sw) {
        ui_circle(x + w - h / 3 - 24 - vw, y + h / 2, 9, sw, 255);
    }
}
