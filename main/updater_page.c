// SETUP > UPDATES (updater_page.h)
#include "sdkconfig.h"
#if CONFIG_TFN_UPDATER
#include "updater_page.h"
#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "gfx.h"
#include "ota.h"
#include "sysui.h"
#include "tfn_util.h"
#include "updater.h"
#include "roundrow.h"

enum {
    ROW_MAIN,  // CHECK NOW, or INSTALL of the firmware that is ready
    ROW_AUTO,
    ROW_NIGHT,
    ROW_SOURCE,
    ROW_BACK,  // (only when the other slot has a firmware)
    ROWS
};
#define SURE_MS 3000  // INSTALL and GO BACK: the second tap in this time

static ccl_t s_list;
static int s_arm = -1;  // the row of the first tap
static int64_t s_arm_at;
static char s_back[UPD_VER];

static bool armed(int row)
{
    return s_arm == row && tfn_now_ms() - s_arm_at < SURE_MS;
}
// a tap on INSTALL or GO BACK: true = the second one
static bool sure(int row)
{
    const bool ok = armed(row);
    s_arm = ok ? -1 : row;
    s_arm_at = tfn_now_ms();
    return ok;
}

void updater_page_open(void)
{
    s_arm = -1;
    if (!updater_back_ver(s_back)) {
        s_back[0] = 0;
    }
    ccl_open(&s_list, s_back[0] ? ROWS : ROWS - 1, gfx_h * 17 / 100, gfx_h * 31 / 100, gfx_h * 86 / 100, ROW_MAIN);
}

// the server without "http://" and the port
static void source_text(char *o, size_t n)
{
    char u[UPD_URL];
    updater_url(u);
    const char *h = strstr(u, "://");
    h = h ? h + 3 : u;
    snprintf(o, n, "%.*s", (int)strcspn(h, ":/,"), h[0] ? h : "NONE");
}

static void row_text(int row, const upd_status_t *st, const char **name, char *val, size_t n)
{
    val[0] = 0;
    switch (row) {
    case ROW_MAIN:
        if (st->state == UPD_READY) {
            *name = armed(row) ? "TAP AGAIN: INSTALL" : "INSTALL NOW";
        } else {
            *name = st->state == UPD_CHECKING  ? "CHECKING..."
                    : st->state == UPD_LOADING ? "INSTALLING..."
                                               : "CHECK NOW";
        }
        break;
    case ROW_AUTO:
        *name = "DAILY CHECK";
        snprintf(val, n, "%s", updater_auto() ? "ON" : "OFF");
        break;
    case ROW_NIGHT:
        *name = "AUTO INSTALL";
        snprintf(val, n, "%s", updater_night() ? "AT NIGHT" : "OFF");
        break;
    case ROW_SOURCE:
        *name = "FROM";
        source_text(val, n);
        break;
    default:
        *name = armed(row) ? "TAP AGAIN: GO BACK" : "GO BACK";
        if (!armed(row)) {
            updater_ver_text(s_back, val, n);
        }
        break;
    }
}

static void tap(int row)
{
    upd_status_t st;
    const char *why = "";
    updater_status(&st);
    sfx_ui(SFX_CLICK);
    switch (row) {
    case ROW_MAIN:
        if (!st.can) {
            sysui_message("THIS BUILD HAS NO UPDATE KEY OR NO SERVER", 4);
        } else if (st.state != UPD_READY) {
            updater_check();
        } else if (sure(row) && !updater_install(&why)) {
            sysui_message(why, 4);
        }
        break;
    case ROW_AUTO:
        updater_set_auto(!updater_auto());
        break;
    case ROW_NIGHT:
        updater_set_night(!updater_night());
        sysui_message(updater_night() ? "AT 03:10, ON THE CHARGER, WITH THE SCREEN OFF" : "YOU START EACH INSTALL", 4);
        break;
    case ROW_SOURCE:
        sysui_message("ANOTHER SERVER: /api/update OF THE WEB PAGE", 4);
        break;
    default:
        if (sure(row) && !updater_go_back()) {
            sysui_message("THE FIRMWARE BEFORE CANNOT START", 4);
        }
        break;
    }
}

bool updater_page_input(const input_event_t *ev)
{
    const int r = ccl_input(&s_list, ev);
    if (r == CCL_SWIPE_R || (r == CCL_TAP && s_list.tap_y < s_list.top)) {
        sfx_ui(SFX_BACK);
        return true;
    }
    if (r == CCL_TAP && s_list.tap_row >= 0) {
        tap(s_list.tap_row);
    }
    return false;
}

void updater_page_update(int64_t now)
{
    ccl_update(&s_list, now);
}

// the line under the title: what the board knows now
static uint16_t state_line(const upd_status_t *st, char *o, size_t n)
{
    char v[24];
    updater_ver_text(st->state == UPD_READY || st->state == UPD_LOADING ? st->info.ver : ota_version(), v, sizeof v);
    if (!st->can) {
        snprintf(o, n, "THIS BUILD TAKES NO UPDATES");
    } else if (st->state == UPD_FAILED) {
        snprintf(o, n, "%s", st->msg);
        return THEME_SETUP_LEVEL_HIGH;
    } else if (st->state == UPD_READY || st->state == UPD_LOADING) {
        snprintf(o, n, "NEW: %s", v);
        return THEME_SETUP_LEVEL_OK;
    } else {
        snprintf(o, n, st->state == UPD_LATEST ? "UP TO DATE: %s" : "NOW: %s", v);
    }
    return theme_role(THEME_R_TEXT_2);
}

void updater_page_render(void)
{
    const uint16_t bg = theme_role(THEME_R_BG);
    upd_status_t st;
    char val[40], line[64];
    updater_status(&st);
    gfx_fill(bg);
    for (int i = 0; i < s_list.n; i++) {
        const char *name;
        row_text(i, &st, &name, val, sizeof val);
        round_row(&s_list, i, name, val, 0);
    }
    gfx_fill_rect(0, 0, gfx_w, s_list.top, bg);
    const uint16_t c = state_line(&st, line, sizeof line);
    ui_text_c(&KF_LABEL, gfx_w / 2, gfx_h * 11 / 100, "< BACK", theme_role(THEME_R_TEXT_2));
    ui_text_c(&KF_NAME, gfx_w / 2, gfx_h * 19 / 100, "UPDATES", theme_role(THEME_R_GOLD));
    ui_text_c(&KF_LABEL, gfx_w / 2, gfx_h * 26 / 100, line, c);
}

void updater_page_row_text(char *out, size_t n)
{
    upd_status_t st;
    updater_status(&st);
    snprintf(out, n, "%s",
             !st.can                    ? "OFF IN THIS BUILD"
             : st.state == UPD_READY    ? "A NEW ONE IS READY"
             : st.state == UPD_LATEST   ? "UP TO DATE"
             : st.state == UPD_CHECKING ? "CHECKING"
             : updater_auto()           ? "CHECKED EACH DAY"
                                        : "CHECKED BY HAND");
}
#endif
