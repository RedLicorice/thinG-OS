// THE WATCH FACE HOME: the faces (libs/clockfaces) with the data of the system: the local time, the next alarm, the
// weather, the notices, the phone, the WiFi and the battery; and the settings of each face (watchface_priv.h).
// The task: the app task. The memory: the still part of the last face (PSRAM, the size of the frame; made at the first
// face that has one) and a file of each still part in /data.
#include "sdkconfig.h"
#if CONFIG_TFN_WATCHFACE
#include "watchface_priv.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "alarm.h"
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "ios_link.h"
#include "kfont.h"
#include "mfont.h"
#include "notify.h"
#include "settings.h"
#include "standby_priv.h"
#include "tfn_util.h"
#include "tz.h"
#include "wifi.h"
#include "tfdraw/tfdraw.h"
#include "interfont/ck_fonts.inc"
#include "clockcore/clockcore.h"
#include "clockfaces/clockfaces.h"
#include "watchface_lcd.h"

static const char *TAG = "watchface";

// ---------------------------------------------------------------- the settings
// "wf_opt": the options that are not the default (0 = a new board); "wf_col<face>": the colour + 1 (0 = of the design)
#define OPT_NO_STATUS 0x01u
#define OPT_NO_SECS   0x02u
#define OPT_NO_ALARM  0x04u
#define OPT_FOOT_SH   4  // 2 bits: the line at the bottom of DIGITAL
enum {
    FOOT_WEATHER,
    FOOT_CITY,
    FOOT_OFF,
    FOOT_N
};
#define WF_COLOURS 7
static const char *const COL_NAMES[WF_COLOURS] = {"ORANGE", "RED", "GOLD", "GREEN", "BLUE", "PURPLE", "WHITE"};
static uint16_t colour(int i)
{
    switch (i) {
    case -1:
        return theme_role(THEME_R_GOLD);
    case 0:
        return CWF_ACC_DIGITAL;
    case 1:
        return rgb(235, 66, 46);
    case 2:
        return rgb(240, 190, 80);
    case 3:
        return rgb(90, 214, 140);
    case 4:
        return rgb(84, 168, 255);
    case 5:
        return rgb(186, 130, 255);
    default:
        return rgb(236, 240, 246);
    }
}
static int foot_of(uint32_t opt)
{
    const int f = (int)(opt >> OPT_FOOT_SH) & 3;
    return f < FOOT_N ? f : FOOT_WEATHER;
}
// a face in the colours of the theme (watchface_lcd.h): with no choice of the user its colour is the one of the theme
static bool themed(int face)
{
    return face == WF_PC || (face == WF_DIGITAL && theme_id() == THEME_LCD);
}
static int colour_of(int face)  // (-1 = the theme)
{
    char k[12];
    snprintf(k, sizeof k, "wf_col%d", face);
    const int v = (int)store_get(k, 0);
    return v >= 1 && v <= WF_COLOURS ? v - 1 : themed(face) ? -1 : face == WF_DIGITAL ? 0 : 1;
}

// COMPUTER is a bit over DIGITAL: CLOCK and SETUP > CLOCK do not know it, and they see DIGITAL
#define CCF_PC 0x10

int wff_face(void)
{
    const uint32_t v = store_get("ck_face", CCF_NEW | CCF_DIGITAL);
    return v & CCF_PC ? WF_PC : v & CCF_DIGITAL ? WF_DIGITAL : (v & 7) == CCF_CHRONO ? WF_CHRONO : WF_RETRO;
}
void wff_choose(int face)
{
    static const uint32_t V[WF_FACES] = {CCF_NEW | CCF_DIGITAL, CCF_NEW | CCF_RETRO, CCF_NEW | CCF_CHRONO,
                                         CCF_NEW | CCF_DIGITAL | CCF_PC};
    store_set("ck_face", V[face]);
}
const char *wff_name(int face)
{
    static const char *const N[WF_FACES] = {"DIGITAL", "RETRO LCD", "CHRONOGRAPH", "COMPUTER"};
    return N[face];
}

// ---------------------------------------------------------------- the data of a frame
static struct {
    uint16_t *still;  // the still part of the last face that has one
    int key;          // which one it is (-1 = none)
    int64_t light_t;  // RETRO LCD: the light is on until this time (ms)
} s_wf = {.key = -1};

static const char *const DAYS[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
static const char *const MONTHS[12] = {"JANUARY", "FEBRUARY", "MARCH",     "APRIL",   "MAY",      "JUNE",
                                       "JULY",    "AUGUST",   "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};

// the time now (the simulator has its own time of day, in whole seconds)
static struct timeval time_now(void)
{
    struct timeval tv = {0};
#ifdef ESP_PLATFORM
    gettimeofday(&tv, NULL);
#else
    tv.tv_sec = time(NULL);
#endif
    return tv;
}

// the line of the next alarm: "07:00   IN 8 H 12 MIN" ("" = no alarm is armed)
static void alarm_line(cwf_in_t *f, const tz_rule_t *z, int64_t utc)
{
    int idx;
    const int64_t nx = f->ok ? alarm_next(&idx) : 0;
    f->armed = nx != 0;
    if (!nx) {
        return;
    }
    tz_tm_t a;
    tz_split(nx + tz_offset(z, nx, NULL), &a);
    const int in = (int)((nx - utc + 59) / 60);  // (the minutes, up)
    char hm[16], left[24];
    snprintf(hm, sizeof hm, f->h24 ? "%02d:%02d" : "%d:%02d %s", f->h24 ? a.h : (a.h + 11) % 12 + 1, a.mi,
             a.h < 12 ? "AM" : "PM");
    snprintf(left, sizeof left, in < 60 ? "%d MIN" : "%d H %d MIN", in < 60 ? in : in / 60, in % 60);
    snprintf(f->alarm, sizeof f->alarm, "%s   IN %s", hm, left);
}
static void foot_line(cwf_in_t *f, int foot, int64_t utc)
{
    const sbw_t *w = sb_wx();
    if (foot == FOOT_WEATHER && w->at && utc - w->at < 6 * 3600) {
        snprintf(f->foot, sizeof f->foot, "%d C   %s", (int)lroundf(w->t), sb_cond(w->code, false));
    } else if (foot != FOOT_OFF) {  // (no weather: the city)
        snprintf(f->foot, sizeof f->foot, "%s", CITIES[ccz_home()].name[0]);
    }
}
static void status_data(cwf_in_t *f)
{
    f->status = true;
    f->unread = notify_unread(NULL);
    f->kept = notify_count();
    f->batt = board_battery(&f->charging, NULL);
    ios_status_t ios;
    ios_link_status(&ios);
    f->phone = ios.state == IOS_READY;
    const int rssi = wifi_rssi();
    f->wifi = !rssi ? 0 : rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
}
static void input_of(int face, cwf_in_t *f)
{
    const uint32_t opt = store_get("wf_opt", 0), ck = store_get("ck_opts", 0);
    const struct timeval tv = time_now();
    char zone[64];
    alarm_tz_get(zone, sizeof zone);
    tz_rule_t z;
    if (!tz_parse(zone, &z)) {
        memset(&z, 0, sizeof z);
    }
    tz_tm_t m;
    tz_split((int64_t)tv.tv_sec + tz_offset(&z, tv.tv_sec, NULL), &m);
    const int64_t now = tfn_now_ms();
    *f = (cwf_in_t){.h = m.h,
                    .mi = m.mi,
                    .s = m.s,
                    .mo = m.mo,
                    .d = m.d,
                    .wd = m.wd,
                    .frac = (float)tv.tv_usec / 1e6f,
                    .ok = clock_time_ok(),
                    .h24 = !(ck & 0x80) || (ck & 1),   // (the options of CLOCK: the 24 hours,
                    .night = (ck & 0x80) && (ck & 4),  // NIGHT MODE)
                    .light_ms = now < s_wf.light_t ? (int)(s_wf.light_t - now) : 0,
                    .accent = colour(colour_of(face)),
                    .secs = !(opt & OPT_NO_SECS),
                    .batt = -1};
    // the stopwatch of CLOCK (its saved state; a run of before the start of the board does not count)
    ccs_t sw = {.run = store_get("ck_swr", 0) != 0, .t0 = store_get("ck_sw0", 0), .acc = store_get("ck_swa", 0)};
    ccs_restore(&sw, (uint32_t)now);
    f->sw_run = sw.run;
    f->sw_ms = ccs_ms(&sw, (uint32_t)now);
    if (f->ok) {
        snprintf(f->date, sizeof f->date, "%s %d %s", DAYS[m.wd % 7], m.d, MONTHS[(m.mo + 11) % 12]);
    } else {
        snprintf(f->date, sizeof f->date, "WAITING FOR THE TIME");
    }
    alarm_line(f, &z, tv.tv_sec);
    if (opt & OPT_NO_ALARM) {
        f->alarm[0] = 0;
    }
    foot_line(f, foot_of(opt), tv.tv_sec);
    if (!(opt & OPT_NO_STATUS)) {
        status_data(f);
    }
}

// ---------------------------------------------------------------- the still parts
#define STILL_VER 1  // (a new number when the drawing of a still part changes)
static void still_path(char *p, size_t n, int ver, int key)
{
    snprintf(p, n, "/data/wfdial%d_%d_%d.bin", ver, key, gfx_w);
}
// the key of a still part: the face, NIGHT MODE, the icons, the colour
static int still_key(int face, bool night, bool status, int col)
{
    return face | (night ? 4 : 0) | (status ? 8 : 0) | col << 4;
}
// the files of a face go (one file for each face: 434 KB)
static void stills_drop(int face)
{
    char p[48];
    for (int i = 0; i < 4 * WF_COLOURS; i++) {
        still_path(p, sizeof p, STILL_VER, still_key(face, i & 1, i & 2, i / 4));
        remove(p);
    }
}
// a still part into the frame now (g_fb): from its file, else drawn (about 1 s) and kept in the file
static void still_make(int key, bool chrono, const cwf_in_t *f)
{
    const size_t bytes = (size_t)gfx_w * gfx_h * 2;
    char path[48];
    still_path(path, sizeof path, STILL_VER, key);
    const int64_t t0 = tfn_now_ms();
    FILE *fp = fopen(path, "rb");
    const bool got = fp && fread(g_fb, 1, bytes, fp) == bytes;
    if (fp) {
        fclose(fp);
    }
    if (!got) {
        cwf_still(chrono, f);
        stills_drop(chrono ? WF_CHRONO : WF_RETRO);
        fp = fopen(path, "wb");
        if (fp) {
            const size_t wn = fwrite(g_fb, 1, bytes, fp);
            fclose(fp);
            if (wn != bytes) {
                remove(path);  // (no room: no file; it is drawn again the next time)
            }
        }
    }
    ESP_LOGI(TAG, "still part %d: %s, %d ms", key, got ? "from its file" : "drawn", (int)(tfn_now_ms() - t0));
}

void wff_draw(int face, uint16_t *buf)
{
    cwf_in_t f;
    input_of(face, &f);
    uint16_t *const keep = g_fb;
    const size_t bytes = (size_t)gfx_w * gfx_h * 2;
    g_fb = buf ? buf : keep;
    tfd_screen();
    tfd_noclip();
    if (face == WF_PC) {
        wfl_computer(&f, tfn_now_ms());
    } else if (face == WF_DIGITAL) {
        (themed(face) ? wfl_digital : cwf_digital)(&f);
    } else {
        const bool chrono = face == WF_CHRONO;
        const int key = still_key(face, f.night, f.status, colour_of(face));
        if (!s_wf.still) {
            s_wf.still = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
        }
        if (s_wf.still && s_wf.key == key) {
            memcpy(g_fb, s_wf.still, bytes);
        } else {
            still_make(key, chrono, &f);
            if (s_wf.still) {
                memcpy(s_wf.still, g_fb, bytes);
                s_wf.key = key;
            }
        }
        cwf_moving(chrono, &f);
    }
    g_fb = keep;
    tfd_screen();
}

void wff_light(int64_t now)
{
    s_wf.light_t = now + 3000;
}

int wff_period(int face)
{
    const struct timeval tv = time_now();
    const int ms = (int)(tv.tv_usec / 1000);
    if (face == WF_CHRONO) {  // (five steps in a second, as a mechanical watch; the stopwatch: a smooth hand)
        return store_get("ck_swr", 0) ? 50 : 200 - ms % 200;
    }
    if (face == WF_RETRO) {  // (the colon blinks; the fade of the light)
        return tfn_now_ms() < s_wf.light_t ? 50 : 500 - ms % 500;
    }
    return 1000 - ms;
}

// ---------------------------------------------------------------- the rows of the settings of a face
enum {
    RW_COLOUR,
    RW_STATUS,
    RW_H24,
    RW_SECS,
    RW_ALARM,
    RW_FOOT
};
static const uint8_t ROWS[WF_FACES][6] = {{RW_COLOUR, RW_STATUS, RW_H24, RW_SECS, RW_ALARM, RW_FOOT},
                                          {RW_COLOUR, RW_STATUS, RW_H24},
                                          {RW_COLOUR, RW_STATUS},
                                          {RW_COLOUR}};
int wff_rows(int face)
{
    static const uint8_t N[WF_FACES] = {6, 3, 2, 1};
    return N[face];
}
void wff_row(int face, int row, const char **name, char *val, int n, uint16_t *swatch)
{
    static const char *const FOOTS[FOOT_N] = {"WEATHER", "CITY", "OFF"};
    const uint32_t opt = store_get("wf_opt", 0), ck = store_get("ck_opts", 0);
    *swatch = 0;
    switch (ROWS[face][row]) {
    case RW_COLOUR:
        *name = "COLOUR";
        snprintf(val, (size_t)n, "%s", colour_of(face) < 0 ? "THEME" : COL_NAMES[colour_of(face)]);
        *swatch = colour(colour_of(face));
        break;
    case RW_STATUS:
        *name = "ICONS";
        snprintf(val, (size_t)n, "%s", opt & OPT_NO_STATUS ? "OFF" : "ON");
        break;
    case RW_H24:
        *name = "HOURS";
        snprintf(val, (size_t)n, "%s", !(ck & 0x80) || (ck & 1) ? "24 H" : "12 H");
        break;
    case RW_SECS:
        *name = "SECONDS";
        snprintf(val, (size_t)n, "%s", opt & OPT_NO_SECS ? "OFF" : "ON");
        break;
    case RW_ALARM:
        *name = "NEXT ALARM";
        snprintf(val, (size_t)n, "%s", opt & OPT_NO_ALARM ? "OFF" : "ON");
        break;
    default:
        *name = "BOTTOM LINE";
        snprintf(val, (size_t)n, "%s", FOOTS[foot_of(opt)]);
        break;
    }
}
void wff_row_next(int face, int row)
{
    uint32_t opt = store_get("wf_opt", 0), ck = store_get("ck_opts", 0);
    char k[12];
    switch (ROWS[face][row]) {
    case RW_COLOUR:
        snprintf(k, sizeof k, "wf_col%d", face);
        // (the saved value is the colour + 1; 0 = the theme)
        store_set(k, themed(face) ? (uint32_t)(colour_of(face) + 2) % (WF_COLOURS + 1)
                                  : (uint32_t)((colour_of(face) + 1) % WF_COLOURS) + 1);
        return;
    case RW_H24:  // (the option of CLOCK and of SETUP > CLOCK; a board with none saved: the defaults of CLOCK)
        ck = ck & 0x80 ? ck : 0x80 | 2 | 8 | 1;
        store_set("ck_opts", ck ^ 1);
        return;
    case RW_STATUS:
        opt ^= OPT_NO_STATUS;
        break;
    case RW_SECS:
        opt ^= OPT_NO_SECS;
        break;
    case RW_ALARM:
        opt ^= OPT_NO_ALARM;
        break;
    default:
        opt = (opt & ~(3u << OPT_FOOT_SH)) | (uint32_t)((foot_of(opt) + 1) % FOOT_N) << OPT_FOOT_SH;
        break;
    }
    store_set("wf_opt", opt);
}

void wff_init(void)
{
    if (store_get("wf_home", 0)) {
        return;
    }
    // the first start of this home: DIGITAL is the face, CLOCK has no page with a face (it reads "wf_home"), and the
    // files that it kept for its faces go
    store_set("wf_home", 1);
    wff_choose(WF_DIGITAL);
    for (int k = 0; k < 32; k++) {
        char p[48];
        snprintf(p, sizeof p, "/data/ckdial2_%d_%d.bin", k, BOARD_ROUND_HI);
        remove(p);
    }
}
#endif
