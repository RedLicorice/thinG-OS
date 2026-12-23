// THE EDGE SWIPES of the watch (edge_swipe_core.h): BACK from the left edge, HOME from the bottom edge, in each app and in
// the menu (there only HOME: a swipe to the right moves its row). Included in main.c only for CONFIG_TFN_WATCHFACE.
// While the finger is on the way, a pill shows at the edge; it is gold when a lift acts.
#include "edge_swipe_core.h"
#include "standby.h"
#include "uikit.h"

static edge_swipe_t s_es;

// each touch of the app first: true = the swipe took the event
static bool es_input(const input_event_t *ev)
{
    const bool menu = mai_app == &app_menu;
    switch (es_event(&s_es, ev, gfx_w, gfx_h, gfx_round(), edge_allow())) {
    case ES_APP:
        if (ev->kind == IN_DOWN && menu && s_es.side == ES_BACK) {
            s_es.side = ES_NO;
        }
        return false;
    case ES_TOOK: {
        const input_event_t up = {
                .kind = IN_UP, .x = (int16_t)s_es.x0, .y = (int16_t)s_es.y0, .t_ms = ev->t_ms - s_frozen_ms};
        if (menu) {
            menu_touch_drop();
        }
        mai_app->input(&up);  // (at the press point: the app sees no swipe of its own, and no tap comes)
        input_tap_cancel();
        return true;
    }
    case ES_ACT:
        if (s_es.side == ES_BACK) {
            mai_go_back();
        } else {
            sfx_ui(SFX_BACK);
            if (menu) {
                standby_return(true);
            } else {
                app_open(&app_menu);  // (the watch face shows over the menu: standby_home)
            }
        }
        return true;
    default:
        return true;
    }
}

static void es_draw(void)
{
    if (!s_es.own || s_es.in <= 0) {
        return;
    }
    const bool go = s_es.in >= ES_GO;
    const int k = go ? ES_GO : s_es.in, len = 30 + k, in = 8 + k / 3, a = 90 + k * 165 / ES_GO;
    const uint16_t c = go ? rgb(255, 210, 70) : rgb(255, 255, 255);
    if (s_es.side == ES_BACK) {
        ui_rrect_a(in - 2, (gfx_h - len) / 2 - 2, 11, len + 4, 5, rgb(0, 0, 0), a / 2);
        ui_rrect_a(in, (gfx_h - len) / 2, 7, len, 3, c, a);
    } else {
        ui_rrect_a((gfx_w - len) / 2 - 2, gfx_h - in - 9, len + 4, 11, 5, rgb(0, 0, 0), a / 2);
        ui_rrect_a((gfx_w - len) / 2, gfx_h - in - 7, len, 7, 3, c, a);
    }
}
