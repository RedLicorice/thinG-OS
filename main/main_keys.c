// The keys of the board: the BOOT key (CHAT, the key of an app, the screen key; the power off with
// CONFIG_TFN_BOOT_HOLD_OFF), the PWR key (back to the menu, the power off; the wheel of the Watcher), and the rule that
// lets a pull from the top open the settings panel.
#include "main_priv.h"
#include "tfn_listen.h"
#include "standby.h"
#include "tfn/theme.h"

static const char *TAG = "main";

// TENNIS (app_tennis.c) gives the strong version: true in a match of 2 players on one board (no pull: the top edge is
// the side of player 2). This weak one is for a build without it.
__attribute__((weak)) bool tennis_two_players(void)
{
    return false;
}

static void screen_key(int64_t t, const char *why);
int64_t g_vkey_until_ms;   // (console.c "key ms", tests: the BOOT key is down until this time)
int64_t g_vpwr_until_ms;   // (console.c "key pwr ms", tests: the PWR key)
int64_t g_vkeyb_until_ms;  // (console.c "key b ms", tests: KEY B of an app with APP_KEY_TWO)
int mai_key_presses;       // the BOOT key presses for an app with app_t.key (app_key_presses)
static bool s_key_eaten;   // a BOOT press that the panel took: not the app's until the key goes up
static bool boot_key_now(void)
{
    return board_boot_key_down() || esp_timer_get_time() / 1000 < g_vkey_until_ms;
}

// The calm wait of the voice (tfn_speech.h: the main loop draws about 10 frames a second while the voice makes a
// line). A frame reads the keys one time: a short push between two frames was lost (PWR did not go back to the
// menu while WIKI read aloud). The wait reads the keys each 10 ms and ends at a push or a touch; the push stays
// for the next read of the frame (also when the key is up again then).
static volatile bool s_pwr_seen, s_boot_seen;
void mai_calm_wait(int ms)
{
    for (int i = 0; i < ms; i += 10) {
        const bool p = board_pwr_key_down() || esp_timer_get_time() / 1000 < g_vpwr_until_ms, b = boot_key_now();
        if (p || b) {
            s_pwr_seen = s_pwr_seen || p;
            s_boot_seen = s_boot_seen || b;
            return;
        }
        if (input_pending()) {
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// the PWR key is down now, or a push came in the calm wait
static bool pwr_key_now(void)
{
    const bool d = board_pwr_key_down() || esp_timer_get_time() / 1000 < g_vpwr_until_ms || s_pwr_seen;
    s_pwr_seen = false;
    return d;
}
#if CONFIG_TFN_BOOT_HOLD_OFF
// THE POWER-OFF KEY (CONFIG_TFN_BOOT_HOLD_OFF, the AMOLED-1.75C): BOOT is not the talk key, CHAT or the screen key
// here. A push shorter than OFF_SHOW_MS is the short press of PWR (back, the screen key). A longer hold shows POWER
// OFF with a countdown (mai_off_overlay); after PWR_HOLD_MS the release powers off, a release before that cancels it.
// The power off waits for the release: BOOT is GPIO0, the wake key of the deep sleep that board_power_off() falls
// back to on USB power (a held key wakes the board at once) and a strap pin at a reset. A push with the screen off
// only wakes it. An app with app_t.key gets each BOOT press instead (mai_boot_key_poll): no power off.
#define OFF_SHOW_MS 400
static int64_t s_off_at;  // the key is down since this time (0: up)
static bool s_off_armed;  // this push may power off: the screen was on at the push
static int s_off_held;    // the overlay: the ms of the hold (0: no overlay)
static void pwr_short(int64_t t, const char *why);

static void off_key_poll(int64_t t, bool down)
{
    if (!down) {
        const int64_t held = s_off_at ? t - s_off_at : 0;
        if (s_off_armed && held >= PWR_HOLD_MS) {
            ESP_LOGI(TAG, "power off: the BOOT key");
            settings_save();
            board_power_off();
        } else if (s_off_armed && held >= PWR_SHORT_MS && held < OFF_SHOW_MS) {
            pwr_short(t, "the BOOT key");
        } else if (s_off_held) {
            ESP_LOGI(TAG, "power off: cancelled");
            menu_redraw_all();  // (the menu draws only what changes: all of it after the overlay)
        }
        s_off_at = 0;
        s_off_armed = false;
        s_off_held = 0;
        return;
    }
    mai_touch_at = mai_hand_at = t;
    if (!s_off_at) {
        s_off_at = t;
        s_off_armed = mai_saver == SAVER_ON;
        if (!s_off_armed) {
            mai_wake(t, "the BOOT key");  // this push only wakes the screen
        }
        return;
    }
    if (s_off_armed) {
        mai_active_at = t;  // (the screen stays on while the countdown shows)
        const int64_t held = t - s_off_at;
        s_off_held = held >= OFF_SHOW_MS ? (int)held : 0;
    }
}

bool mai_off_shows(void)
{
    return s_off_held > 0;
}

// POWER OFF: the seconds left and a bar that runs out, then RELEASE NOW, in the middle of the screen (over all the
// layers)
void mai_off_overlay(void)
{
    if (!s_off_held) {
        return;
    }
    const int left = s_off_held < PWR_HOLD_MS ? PWR_HOLD_MS - s_off_held : 0;
    const int u = gfx_native() ? 2 : 1;
    const int w = gfx_w * 3 / 4, h = 84 * u, x = (gfx_w - w) / 2, y = (gfx_h - h) / 2;
    gfx_fill_rect(x, y, w, h, THEME_OTA_BG);
    gfx_frame_rect(x, y, w, h, 2, THEME_OTA_FAULT);
    char s[32];
    if (left) {
        snprintf(s, sizeof s, "POWER OFF IN %d.%d S", left / 1000, left % 1000 / 100);
    } else {
        snprintf(s, sizeof s, "POWER OFF");
    }
    const int sc = gfx_text_width(s, 2 * u) <= w - 12 * u ? 2 * u : u;
    gfx_text_center_in(x, w, y + 10 * u, s, sc, THEME_OTA_TEXT);
    const int bw = w - 32 * u, bx = x + 16 * u, by = y + 36 * u;
    gfx_fill_rect(bx, by, bw, 12 * u, THEME_OTA_TRACK);
    gfx_fill_rect(bx, by, bw * left / (PWR_HOLD_MS - OFF_SHOW_MS), 12 * u, THEME_OTA_FAULT);
    gfx_text_center_in(x, w, y + 58 * u, left ? "RELEASE TO CANCEL" : "RELEASE NOW", u, THEME_OTA_TEXT_DIM);
}
#endif

// The BOOT key of the 3.49: a long press (0.7 s) opens CHAT and listens (in CHAT: the same as a tap). In an app with
// app_t.key (WRONG ROOM: a jump) each press goes to the app, and the key opens no CHAT. With CONFIG_TFN_BOOT_HOLD_OFF
// the key is the power-off key (off_key_poll) unless such an app is open.
void mai_boot_key_poll(int64_t t)
{
    static int64_t down_at, up_at;
    static bool done, talk;
    bool own = mai_app && mai_app->key;
    const bool seen = s_boot_seen;  // (a push in the calm wait: down for this read)
    s_boot_seen = false;
#if CONFIG_TFN_BOOT_HOLD_OFF
    off_key_poll(t, !own && (boot_key_now() || seen));
    if (!own) {
        down_at = 0;
        talk = false;
        s_key_eaten = false;
        return;
    }
#endif
    if (!boot_key_now() && !seen) {
        // a short press that nothing else took (not the panel, not an app with the key, not the long press of CHAT)
        if (down_at && !done && !own && t - down_at >= PWR_SHORT_MS && settings_screen_key()) {
            screen_key(t, "the BOOT key");
        }
        if (down_at) {
            up_at = t;
            if (talk) {
                listen_key_up();  // (a short press: the recording goes; a long one: the turn ends)
            }
        }
        down_at = 0;
        talk = false;
        s_key_eaten = false;
        return;
    }
    if (!down_at) {
        down_at = t;
        done = false;
        if (sysui_panel_on() && t - up_at >= 25) {
            done = true;  // the settings panel shows: the key closes it (RESUME)
            s_key_eaten = true;
            sysui_panel_key(SK_BOOT);
            mai_wake(t, "the BOOT key");
        } else if (own && t - up_at >= 25) {  // (a shorter gap is contact bounce)
            mai_key_presses++;
            mai_wake(t, "the BOOT key");
        } else if (!own) {
            talk = listen_key_down();  // THE TALK KEY (tfn_listen.h): it records from the push
        }
    } else if (talk) {
        listen_key_held((int)(t - down_at));
        if (!done && t - down_at >= 700) {
            done = true;  // (the long press talks: no CHAT, no short press)
            mai_wake(t, "the talk key");
        }
    } else if (!done && !own && t - down_at >= 700) {
        done = true;
        mai_wake(t, "the BOOT key");
        chat_open_and_talk();
    }
}
// THE SCREEN KEY: a short press of BOOT (the 3.49) turns the screen off now and the next one on again, as
// the side key of a phone; a short press of PWR at the top level of the menu (where it did nothing) turns it off. An off by the key is the user's: no awake app, keep_on app or radio
// link turns the screen on again, only a touch, a key, a call or (with WAKE ON MOVE) a move.
// It is an option: SETUP > SCREEN KEY (store "scr_key"), OFF by default unless the board sets CONFIG_TFN_SCREEN_KEY_DEFAULT (the keys act as on a board with no such option).
static void screen_key(int64_t t, const char *why)
{
    if (mai_saver == SAVER_ON) {
        app_saver_now(true);
        mai_key_off = true;
        ESP_LOGI(TAG, "screen off: %s", why);
    } else {
        mai_touch_at = mai_hand_at = t;
        mai_wake(t, why);
    }
}
int app_key_presses(void)
{
    int n = mai_key_presses;
    mai_key_presses = 0;
    return mai_app && mai_app->key ? n : 0;
}
bool app_key_down(void)
{
    return mai_app && mai_app->key && !sysui_panel_on() && !s_key_eaten && boot_key_now();
}

// THE SECOND KEY OF AN APP (app_t.key APP_KEY_TWO; the StopWatch: KEY B). The board gives KEY B to the app (no BACK
// and no tick of the motor: the app makes its own) while such an app is open. These weak ones = a board with no
// second key.
__attribute__((weak)) void board_keys_for_app(bool on)
{
    (void)on;
}
__attribute__((weak)) bool board_key_b_down(void)
{
    return false;
}

__attribute__((weak)) int board_app_keys(void)
{
    return 0;
}
int app_keys_count(void)
{
    return board_app_keys();
}

static int s_b_presses;
static bool s_b_was;
void mai_keys_two_poll(int64_t t)
{
    const bool own = mai_app && (mai_app->key & APP_KEY_TWO) == APP_KEY_TWO;
    static bool s_own;
    if (own != s_own) {
        s_own = own;
        board_keys_for_app(own);
        s_b_presses = 0;
    }
    const bool b = own && !sysui_panel_on() && (board_key_b_down() || t < g_vkeyb_until_ms);
    if (b && !s_b_was) {
        s_b_presses++;
        mai_wake(t, "KEY B");
    }
    s_b_was = b;
}

int app_keys_read(int *presses_a, int *presses_b)
{
    const bool own = mai_app && (mai_app->key & APP_KEY_TWO) == APP_KEY_TWO;
    if (presses_a) {
        *presses_a = app_key_presses();
    }
    if (presses_b) {
        *presses_b = own ? s_b_presses : 0;
    }
    s_b_presses = 0;
    return (app_key_down() ? 1 : 0) | (own && s_b_was ? 2 : 0);
}

// SETUP goes up one level (its pages, its category list), not to the menu
static bool setup_back(void)
{
#if ARCADE_APP_ON(SETTINGS)
    return mai_app == &app_settings && settings_back();
#else
    return false;
#endif
}

bool mai_go_back(void)
{
    if (notify_center_on()) {
        notify_center_back();  // (the PWR key closes the notification center)
    } else if (sysui_ask_back()) {
        sfx_ui(SFX_BACK);  // a closable question (the hold question of the menu) goes
    } else if ((standby_on() || SYSUI_DRAWER) && sysui_panel_on()) {
        sysui_panel_key(SK_BOOT);  // the settings panel over the watch face, the drawer: it closes
    } else if (standby_on()) {
        if (!standby_back()) {  // STANDBY: the menu; the watch face: nothing to go back from
            return false;
        }
        sfx_ui(SFX_BACK);
    } else if (setup_back()) {
        sfx_ui(SFX_BACK);
    } else if (mai_app != &app_menu) {
        sfx_ui(SFX_BACK);
        app_open(&app_menu);
    } else if (menu_back()) {
        sfx_ui(SFX_BACK);  // in the menu: up one level
    } else if (standby_return(true)) {
        sfx_ui(SFX_BACK);  // the top level of the menu: the watch face, when it is the home
    } else {
        return false;
    }
    return true;
}

#if BOARD_WHEEL
// The wheel button (the Watcher). A short push = the main action: an app with app_t.wheel reads it
// (input_wheel_presses()); for the other apps it is a tap in the middle of the screen. A hold of
// WHEEL_BACK_MS = the settings panel with MENU in its ring (a push then = back to the menu; in a menu group the hold is
// up one level; in an app with no panel it is back); in the panel a push acts on its ring and a hold = MENU. A hold of
// WHEEL_BACK_MS + PWR_HOLD_MS = power off.
// With the watch face as the home (CONFIG_TFN_WATCHFACE; the JC3636F318): a push or a turn on the face = the menu, a hold
// at the top level of the menu = the face, a hold on the face = the settings panel.
#define WHEEL_BACK_MS 600
#if CONFIG_TFN_WATCHFACE
// from the watch face to the menu (from its edit mode and its settings: back to the face)
static void face_leave(void)
{
    sfx_ui(SFX_CLICK);
    if (!standby_back()) {
        standby_hide();
    }
}

// a turn of the wheel: the user is here (the screen stays on), and on the watch face it opens the menu
void mai_wheel_poll(int64_t t)
{
    static int s_last;
    const int p = board_wheel_pos();
    if (p == s_last) {
        return;
    }
    s_last = p;
    if (mai_saver == SAVER_OFF) {
        return;  // (board_pwr_key_down() wakes the screen)
    }
    mai_touch_at = mai_hand_at = mai_active_at = t;
    if (mai_saver != SAVER_ON) {
        mai_wake(t, "the wheel");
    } else if (standby_on() && !sysui_panel_on()) {
        (void)input_wheel();  // (this step is not a step of the menu)
        face_leave();
    }
}
#endif
void mai_pwr_key_poll(int64_t t)
{
    static bool armed = false, back_done = false;
    static int64_t down_at = 0;
    bool down = pwr_key_now();
    input_wheel_set_down(down && armed && !sysui_panel_on());
    if (down) {
        if (!armed) {
            return;
        }
        mai_touch_at = mai_hand_at = t;
        if (mai_saver != SAVER_ON) {
            mai_wake(t, "the key");  // this push only wakes the screen
            armed = false;
            down_at = 0;
            return;
        }
        mai_active_at = t;
        if (down_at == 0) {
            down_at = t;
            back_done = false;
        } else if (!back_done && t - down_at >= WHEEL_BACK_MS) {
            back_done = true;
            if (sysui_panel_on()) {
                sysui_panel_key(SK_HOLD);  // the panel shows: MENU (in the menu: the panel goes)
            } else if (mai_app == &app_menu && menu_back()) {
                sfx_ui(SFX_BACK);  // in a menu group: up one level
            } else if (setup_back()) {
                sfx_ui(SFX_BACK);  // SETUP: up one level
            } else if (!standby_on() && standby_return(true)) {
                sfx_ui(SFX_BACK);  // the top level of the menu: the watch face, when it is the home
            } else if (mai_pull_allow()) {
                sfx_ui(SFX_CLICK);
                sysui_panel_key(SK_HOLD);  // the settings panel, MENU in the ring
            } else if (mai_app != &app_menu) {
                sfx_ui(SFX_BACK);
                app_open(&app_menu);
            }
        } else if (t - down_at >= WHEEL_BACK_MS + PWR_HOLD_MS) {
            settings_save();
            board_power_off();
        }
        return;
    }
    if (armed && down_at && !back_done && t - down_at >= PWR_SHORT_MS) {
        if (notify_center_on()) {
            notify_center_close();  // (the PWR key closes the notification center)
        } else if (sysui_ask_back()) {
            sfx_ui(SFX_BACK);  // a closable question (the hold question of the menu) goes
        } else if (sysui_panel_on()) {
            sysui_panel_key(SK_PUSH);  // the settings panel: the control in the ring
#if CONFIG_TFN_WATCHFACE
        } else if (standby_on()) {
            face_leave();
#endif
        } else if (mai_app->wheel) {
            input_wheel_press_add();
        } else {
            // a tap in the middle of the screen (logical points: BOARD_TOUCH_LOGICAL)
            input_event_t e = {.kind = IN_DOWN, .x = (int16_t)(gfx_w / 2), .y = (int16_t)(gfx_h / 2), .t_ms = t};
            input_inject(&e);
            e.kind = IN_UP;
            input_inject(&e);
            e.kind = IN_TAP;
            input_inject(&e);
        }
    }
    armed = true;
    down_at = 0;
}
#else
// the short press of PWR: back (mai_go_back), at the top level of the menu the screen key
static void pwr_short(int64_t t, const char *why)
{
    if (!mai_go_back() && settings_screen_key()) {
        screen_key(t, why);
    }
}

#if CONFIG_TFN_BOOT_HOLD_OFF
#define PWR_HOLD_OFF 0  // (BOOT powers off: a long press of PWR does nothing)
#else
#define PWR_HOLD_OFF 1
#endif
void mai_pwr_key_poll(int64_t t)
{
    // The key can still be down from the power-on push. Use it after the first release.
    static bool armed = false;
    static int64_t down_at = 0;

    if (pwr_key_now()) {
        if (!armed) {
            return;
        }
        mai_touch_at = mai_hand_at = t;
        if (mai_saver != SAVER_ON) {
            mai_wake(t, "the key");  // this push only wakes the screen
            armed = false;
            down_at = 0;
            return;
        }
        mai_active_at = t;
        if (down_at == 0) {
            down_at = t;
        } else if (PWR_HOLD_OFF && t - down_at >= PWR_HOLD_MS) {
            settings_save();
            board_power_off();
        }
        return;
    }
    if (armed && down_at && t - down_at >= PWR_SHORT_MS && (PWR_HOLD_OFF || t - down_at < PWR_HOLD_MS)) {
        pwr_short(t, "the PWR key");
    }
    armed = true;
    down_at = 0;
}
#endif

// A pull from the top may open the settings panel now: not in the self-test, not with the screen off, not in SETUP (it
// has the sliders), not in TOUCH LAB (it must see each finger), not in a TENNIS match of 2 players on one board.
bool mai_pull_allow(void)
{
#if CONFIG_TFN_SELFTEST
    return false;
#else
    if (!mai_app || mai_saver != SAVER_ON) {
        return false;
    }
#if ARCADE_APP_ON(SETTINGS)
    if (mai_app == &app_settings) {
        return false;
    }
#endif
#if ARCADE_APP_ON(TOUCHLAB)
    if (mai_app == &app_touchlab) {
        return false;
    }
#endif
#if ARCADE_APP_ON(TENNIS)
    if (mai_app == &app_tennis && tennis_two_players()) {
        return false;
    }
#endif
    return true;
#endif
}
