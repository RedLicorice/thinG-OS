// SETUP: THE CATEGORIES, the first level. DISPLAY, SOUND, CONNECT, NOTIFICATIONS, POWER & KEYS, SENSORS and SYSTEM
// group the rows of the list (R_*). A round panel shows them as the carousel of the round menu (app_settings_tiles.c);
// the other boards show them as rows of the list (R_CAT0 + the category). A category opens its rows as the list of
// app_settings.c (NOTIFICATIONS opens its page at once). This file is the model only (no drawing): the unit test of
// SETUP compiles it.
#include "app_settings_priv.h"

// the rows of each category in their order: a category mark (CAT_MARK + SC_*), then its rows
#define CAT_MARK 0x80
static const uint8_t ORDER[] = {
        CAT_MARK + SC_DISPLAY,
        R_BRIGHT,
#if CONFIG_TFN_THEMES
        R_THEME,
#endif
#if BOARD_SCREEN_TURN
        R_TURN,  // (no motion sensor: in place of AUTO ROTATE)
#else
        R_ROTATE,
#endif
#if CONFIG_TFN_FREE_ROTATE
        R_FROT,
#endif
#if BOARD_LED_RING
        R_RING,
        R_GLOW,
#endif
        R_SLEEP,
#if !CONFIG_TFN_WATCHFACE
        R_STANDBY,
#endif
        CAT_MARK + SC_SOUND,
        R_VOLUME,
        R_SOUND,
        R_UISND,
        R_HAPTIC,
        R_HAPUI,
        R_USBSND,
        CAT_MARK + SC_CONNECT,
        R_WIFI,
        R_HOTSPOT,
        R_WEB,
        R_WEBPASS,
#if CONFIG_TFN_IOS_LINK
        R_IOS,
        R_IOSFG,
#endif
        R_FRIENDS,
        R_POOL,
        CAT_MARK + SC_CLOCK,
        R_CTIME,
        R_CDATE,
        R_CZONE,
        R_CDST,
        R_CH24,
        R_CFACE,
        CAT_MARK + SC_NOTIFY,
        R_NOTIFY,
        CAT_MARK + SC_POWER,
        R_POWER,
        R_DEEP,
        R_CHGLIM,
        R_MOVE,
        R_SKEY,
        CAT_MARK + SC_SENSORS,
#if BOARD_WHEEL_RATE
        R_KNOB,
#endif
#if CONFIG_TFN_DIAL
        R_DIAL,
#endif
        R_TILT,
        R_ASCALE,
        R_TCAL,
        R_TOUCH,
        CAT_MARK + SC_SYSTEM,
#ifdef CONFIG_TFN_REGION_IL
        R_LANG,  // (APP LANGUAGE: English or Hebrew)
#endif
        R_DEV,
#if CONFIG_TFN_UPDATER
        R_UPDATE,
#endif
        R_STORE,
        R_PUB,
        R_TEMP,
        R_MEM,
        R_ABOUT,
};

static const char *const NAMES[SC_N] = {"DISPLAY",       "SOUND",        "CONNECT", "CLOCK",
                                        "NOTIFICATIONS", "POWER & KEYS", "SENSORS", "SYSTEM"};
bool set_have[N_ROWS];   // the rows that this board shows (set_init)
int set_cat = -1;        // the category open now (-1: the first level)
uint8_t set_cats[SC_N];  // the categories with rows on this board
int set_ncats;

const char *set_cat_name(int c)
{
    return c >= 0 && c < SC_N ? NAMES[c] : "SETUP";
}
// the rows of category c on this board into out (at most N_ROWS); returns their count
static int cat_rows(int c, uint8_t *out)
{
    int n = 0, cur = -1;
    for (size_t k = 0; k < sizeof ORDER; k++) {
        if (ORDER[k] >= CAT_MARK) {
            cur = ORDER[k] - CAT_MARK;
        } else if (cur == c && set_have[ORDER[k]] && n < N_ROWS) {
            out[n++] = ORDER[k];
        }
    }
    return n;
}

void set_cats_init(void)
{
    uint8_t tmp[N_ROWS];
    set_ncats = 0;
    for (int c = 0; c < SC_N; c++) {
        if (cat_rows(c, tmp) > 0) {
            set_cats[set_ncats++] = (uint8_t)c;
        }
    }
}

// the first level: the carousel (a round panel) or the category rows of the list
void set_cats_show(void)
{
    set_page = PAGE_CATS;
    set_cat = -1;
    set_nrows = 0;
    for (int i = 0; i < set_ncats; i++) {
        set_rows[set_nrows++] = (uint8_t)(R_CAT0 + set_cats[i]);
    }
}

void set_cat_open(int c)
{
    set_cat = c;
    if (c == SC_NOTIFY) {
        notify_page_open();  // (NOTIFICATIONS: its page at once; BACK goes to the categories)
        set_page = PAGE_NOTIFY;
        return;
    }
    set_nrows = cat_rows(c, set_rows);
    set_page = PAGE_MAIN;
}

// the word of row r in the line of its category (rows with the same word give it once)
static const char *row_word(int r)
{
    switch (r) {
    case R_VOLUME:
        return "VOLUME";
    case R_BRIGHT:
        return "BRIGHTNESS";
    case R_SOUND:
    case R_UISND:
        return "SOUND";
    case R_HAPTIC:
    case R_HAPUI:
        return "VIBRATION";
    case R_USBSND:
        return "USB";
    case R_LANG:
        return "LANGUAGE";
    case R_SLEEP:
        return "SLEEP";
    case R_POWER:
        return "POWER OFF";
    case R_DEEP:
        return "IDLE";
    case R_CHGLIM:
        return "CHARGE LIMIT";
    case R_MOVE:
        return "WAKE";
    case R_SKEY:
        return "SCREEN KEY";
    case R_WIFI:
        return "WIFI";
    case R_HOTSPOT:
        return "HOTSPOT";
    case R_WEB:
    case R_WEBPASS:
        return "WEB";
    case R_FRIENDS:
        return "FRIENDS";
    case R_NOTIFY:
        return "THE APPS, SOUND, DO NOT DISTURB";
    case R_STANDBY:
        return "STANDBY";
    case R_TILT:
    case R_ASCALE:
    case R_TCAL:
        return "TILT";
    case R_TOUCH:
        return "TOUCH";
    case R_DEV:
        return "DEVELOPER";
#if CONFIG_TFN_UPDATER
    case R_UPDATE:
        return "UPDATES";
#endif
    case R_STORE:
        return "STORE";
    case R_PUB:
        return "PUBLISHERS";
    case R_POOL:
        return "POOL";
    case R_TEMP:
        return "TEMPERATURE";
    case R_MEM:
        return "MEMORY";
    case R_ABOUT:
        return "ABOUT";
    case R_CTIME:
    case R_CDATE:
        return "TIME, DATE";
    case R_CZONE:
        return "TIME ZONE";
    case R_CDST:
        return "DST";
    case R_CH24:
        return "24-HOUR";
    case R_CFACE:
        return "WATCH FACE";
#if CONFIG_TFN_THEMES
    case R_THEME:
        return "THEME";
#endif
#if CONFIG_TFN_FREE_ROTATE
    case R_FROT:
        return "ROTATION";
#endif
#if BOARD_SCREEN_TURN
    case R_TURN:
        return "ORIENTATION";
#endif
#if BOARD_LED_RING
    case R_RING:
    case R_GLOW:
        return "RING LIGHT";
#endif
#if BOARD_WHEEL_RATE
    case R_KNOB:
        return "KNOB SPEED";
#endif
#if CONFIG_TFN_IOS_LINK
    case R_IOS:
    case R_IOSFG:
        return "IPHONE";
#endif
#if CONFIG_TFN_DIAL
    case R_DIAL:
        return "DIAL GESTURES";
#endif
    default:
        return r == R_ROTATE ? "ROTATION" : "";
    }
}

void set_cat_about(int c, char *buf, int n)
{
    uint8_t rows[N_ROWS];
    const int nr = cat_rows(c, rows);
    buf[0] = 0;
    for (int i = 0; i < nr; i++) {
        const char *w = row_word(rows[i]);
        if (!w[0] || strstr(buf, w)) {
            continue;  // (a word once)
        }
        const int at = (int)strlen(buf);
        snprintf(buf + at, (size_t)(n - at), "%s%s", at ? ", " : "", w);
    }
}

char *set_words_fit(char *s, bool (*fits)(const char *s))
{
    if (fits(s)) {
        return NULL;
    }
    char *cut = NULL;
    for (char *p = strstr(s, ", "); p; p = strstr(p + 2, ", ")) {
        *p = 0;
        const bool ok = fits(s);
        *p = ',';
        if (!ok) {
            break;
        }
        cut = p;
    }
    if (!cut) {
        return NULL;  // (not even the first word: the line stays, the screen cuts it)
    }
    *cut = 0;
    return cut + 2;
}
