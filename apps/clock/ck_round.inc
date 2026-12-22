// CLOCK ON A ROUND PANEL: every screen is drawn in the native round frame (APP_ROUND_HI: the AMOLED-1.75C at
// 466 x 466, the Watcher at 412 x 412; RS() scales the sizes of 466). Only BOARD_ROUND; the other boards keep the
// layout of ck_draw.inc.
// The task: the app task (enter, input, update, render and leave of app_clock.c, which includes this file).
// The memory: s_dial (PSRAM, the size of the frame: round_enter makes it, round_leave frees it); a file of the still
// part of each watch face in /data.
//
// - THE PAGES: a swipe to the side goes FACE | ALARMS | WORLD | TIMER | STOPWATCH (the dots on the lower rim). Each
//   page is a round layout: a title at the top, a round list (libs/clockcore/cclist.h: the row in the middle is the
//   focus) or big round keys, and a round + key at the bottom.
// - THE FACE PAGE (ck_faces.inc): the watch face (RETRO LCD or CHRONOGRAPH) or the DIGITAL view. A DOUBLE TAP = the
//   next face; a LONG PRESS = the face <-> the DIGITAL view; both are saved (ck_face). RETRO LCD: a tap lights it.
// - THE SCREENS UNDER A PAGE (ck_rpages.inc): the alarm (EDIT), NEW TIMER, the CITIES (tzpick.h, also in SETUP >
//   CLOCK). BACK: a tap on the title, or a swipe to the right. The RING screen and the keyboard are drawn at the size
//   of the panel by ck_draw.inc and the system.
// - The touch targets of each frame go into the list of ck_draw.inc (hit()), so the actions are those of the other
//   boards (hit_do()).
#if BOARD_ROUND
#define RS(v)   ((v) * gfx_w / 466)  // a size of the 466 px frame in the frame now
#define R_BG    nc(rgb(0, 0, 0))     // (true black: the AMOLED pixels are off)
#define R_CARD  nc(rgb(18, 20, 26))
#define R_FOCUS nc(rgb(36, 40, 52))
#define R_KEY   nc(rgb(30, 34, 44))
#define R_RIM   nc(rgb(52, 58, 74))

static const int PAGES[] = {SC_CLOCK, SC_ALARMS, SC_WORLD, SC_TIMER, SC_SW};
#define NPAGE ((int)(sizeof PAGES / sizeof PAGES[0]))
static uint16_t *s_dial;           // the still part of the face: gfx_w x gfx_h (PSRAM)
static ccl_t s_list;               // the list of the page now (a page with no list: its swipes and taps)
static int s_list_scr = -1;        // the screen of s_list
static tzp_t s_pick;               // CITIES
static int64_t s_dots_t;           // the time of the last page change (the dots of the face page fade after it)
static int64_t s_tap_t;            // the last tap on the face (a double tap)
static int64_t s_light_t;          // RETRO LCD: the light is on until this time (ms)
static int64_t s_lt_prev, s_lt_t;  // (the smooth seconds: the local second and the time of its start)
static int s_R, s_cx, s_cy;        // the radius and the middle of the frame
static int s_sx0;                  // EDIT, NEW TIMER: the x of the touch (a swipe to the right is BACK)
#define TAP2_MS 400                // a second tap in this time is a double tap

// the file of the still part of a face (/data; a new version number when the drawing changes)
#define DIAL_VER 2
static void dial_path(char *p, size_t n, int ver, int key)
{
    snprintf(p, n, "/data/ckdial%d_%d_%d.bin", ver, key, gfx_w);
}

static void round_enter(void)
{
    s_facev = ccf_migrate(store_get("ck_face", 0), store_get("clock_face", 0xFF));
    store_set("ck_face", s_facev);
    s_dial = heap_caps_malloc((size_t)gfx_w * gfx_h * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_dial_key = -1;
    s_list_scr = -1;
    s_tap_t = 0;
    s_light_t = 0;
    s_dots_t = ms_now();
    if (store_get("ck_dclean", 0) != DIAL_VER) {  // (the files of the old faces: the space goes back, once)
        char p[48];
        for (int k = 0; k < 32; k++) {
            dial_path(p, sizeof p, DIAL_VER - 1, k);
            remove(p);
        }
        store_set("ck_dclean", DIAL_VER);
    }
}
static void round_leave(void)
{
    heap_caps_free(s_dial);
    s_dial = NULL;
}

// ---------------------------------------------------------------- the parts of the round screens
static inline float fx_(float a, float r)
{
    return s_cx + fsin(a) * r;
}  // a = the angle from 12, clockwise
static inline float fy_(float a, float r)
{
    return s_cy - fcos(a) * r;
}
static void tick(float cx, float cy, float a, float r0, float r1, float w, uint16_t c, int al)
{
    tfd_line(cx + fsin(a) * r0, cy - fcos(a) * r0, cx + fsin(a) * r1, cy - fcos(a) * r1, w, c, al);
}
// a band from r0 (out) to r1 (in) in steps from the colour c0 to c1 (a soft relief)
static void metal(float r0, float r1, uint16_t c0, uint16_t c1)
{
    int n = (int)(r0 - r1);
    n = n < 1 ? 1 : n;
    for (int i = 0; i < n; i++) {
        tfd_ring(s_cx, s_cy, r0 - i, 1.4f, tfd_mix(c0, c1, i * 256 / n), 256);
    }
}
// the title of a screen at the top (a tap on it is BACK on a screen under a page)
static void rtitle(const char *t, bool back)
{
    char b[48];
    snprintf(b, sizeof b, back ? "< %s" : "%s", t);
    tfd_text_c(&KF_NAME, gfx_w / 2, RS(66), b, back ? C_ACC : C_DIM, RS(260));
    if (back) {
        hit(gfx_w / 2 - RS(150), 0, RS(300), RS(84), H_BACK, 0);
    }
}
// the dots of the pages on the lower rim (al: their alpha)
static void rdots(int al)
{
    int at = 0;
    for (int i = 0; i < NPAGE; i++) {
        at = PAGES[i] == s_scr ? i : at;
    }
    const int y = gfx_h - RS(20), gap = RS(17), x0 = gfx_w / 2 - gap * (NPAGE - 1) / 2;
    for (int i = 0; i < NPAGE; i++) {
        tfd_disc((float)(x0 + i * gap), (float)y, i == at ? RS(5) : RS(3), i == at ? C_TEXT : C_FAINT, al);
    }
}
// the icons of the round keys
enum {
    IC_NONE,
    IC_PLUS,
    IC_PLAY,
    IC_PAUSE,
    IC_RESET,
    IC_X,
    IC_CHECK,
    IC_MINUS
};
static void ricon(float x, float y, float r, int ic, uint16_t c)
{
    const float u = r / 30.0f, w = 4.5f * u;
    switch (ic) {
    case IC_PLUS:
        tfd_line(x - 12 * u, y, x + 12 * u, y, w, c, 256);
        tfd_line(x, y - 12 * u, x, y + 12 * u, w, c, 256);
        break;
    case IC_MINUS:
        tfd_line(x - 12 * u, y, x + 12 * u, y, w, c, 256);
        break;
    case IC_PLAY: {
        const float p[6] = {x - 8 * u, y - 13 * u, x + 13 * u, y, x - 8 * u, y + 13 * u};
        tfd_poly(p, 3, c, 256);
        break;
    }
    case IC_PAUSE:
        tfd_rrect((int)(x - 10 * u), (int)(y - 12 * u), (int)(7 * u), (int)(24 * u), (int)(2 * u), c, 256);
        tfd_rrect((int)(x + 3 * u), (int)(y - 12 * u), (int)(7 * u), (int)(24 * u), (int)(2 * u), c, 256);
        break;
    case IC_RESET: {  // (an arc with the clock from the right to the top, and its arrow head)
        const float a = 4.6f, ex = x + fcos(a) * 12 * u, ey = y + fsin(a) * 12 * u;
        const float tx = -fsin(a), ty = fcos(a), nx = fcos(a), ny = fsin(a);
        tfd_arc(x, y, 12 * u, w * 0.8f, -0.4f, a, c, 256);
        const float p[6] = {ex + tx * 8 * u,
                            ey + ty * 8 * u,
                            ex + nx * 6 * u - tx * 3 * u,
                            ey + ny * 6 * u - ty * 3 * u,
                            ex - nx * 6 * u - tx * 3 * u,
                            ey - ny * 6 * u - ty * 3 * u};
        tfd_poly(p, 3, c, 256);
        break;
    }
    case IC_X:
        tfd_line(x - 10 * u, y - 10 * u, x + 10 * u, y + 10 * u, w, c, 256);
        tfd_line(x - 10 * u, y + 10 * u, x + 10 * u, y - 10 * u, w, c, 256);
        break;
    case IC_CHECK:
        tfd_line(x - 12 * u, y + 1 * u, x - 3 * u, y + 10 * u, w, c, 256);
        tfd_line(x - 3 * u, y + 10 * u, x + 13 * u, y - 9 * u, w, c, 256);
        break;
    default:
        break;
    }
}
// a round key at (x, y) of radius r: an icon or a label; hot = the colour of the app; off = dim, no touch target
static void rbtn(int x, int y, int r, int ic, const char *label, bool hot, bool off, int id, int arg)
{
    tfd_disc((float)x, (float)y, (float)r, hot && !off ? C_ACC : R_KEY, 256);
    if (!hot) {
        tfd_ring((float)x, (float)y, (float)r, 1.5f, R_RIM, 256);
    }
    const uint16_t c = off ? C_FAINT : hot ? R_BG : C_TEXT;
    if (ic != IC_NONE) {
        ricon((float)x, (float)y, (float)r, ic, c);
    } else if (label) {
        const kfont_t *f = ui_text_w(&KF_NAME, label) <= 2 * r - 10 ? &KF_NAME : &KF_LABEL;
        tfd_text_c(f, x, y + f->asc / 2 - 1, label, c, 2 * r - 6);
    }
    if (!off) {
        hit(x - r, y - r, 2 * r, 2 * r, id, arg);
    }
}
// the + key of a page (a new alarm, a city, a timer)
static void rbtn_add(int id)
{
    rbtn(gfx_w / 2, gfx_h - RS(74), RS(32), IC_PLUS, NULL, true, false, id, 0);
}
// a message in the lower part of the circle (2.6 s, the last 0.4 s fade)
static void rtoast(void)
{
    if (!s_toast[0] || s_now - s_toast_t > 2600) {
        return;
    }
    const int al = s_now - s_toast_t > 2200 ? (int)(256 * (2600 - (s_now - s_toast_t)) / 400) : 256;
    const int w = ui_text_w(&KF_NAME, s_toast) + RS(36), ww = w > RS(380) ? RS(380) : w, y = gfx_h * 70 / 100;
    tfd_rrect(gfx_w / 2 - ww / 2, y, ww, RS(44), RS(22), nc(rgb(44, 52, 72)), al);
    tfd_text_c(&KF_NAME, gfx_w / 2, y + RS(22) + KF_NAME.asc / 2, s_toast, C_TEXT, ww - RS(20));
}
// a card of a list row (the focus row is lighter)
static void rcard(int x, int y, int w, int h, bool focus)
{
    tfd_rrect(x, y, w, h, h / 2 < RS(30) ? h / 2 : RS(30), focus ? R_FOCUS : R_CARD, 256);
}

#include "ck_faces.inc"
#include "ck_rpages.inc"
static void input_page(const input_event_t *ev);  // (app_clock.c: the touch of the other boards)

// ---------------------------------------------------------------- the pages
// the list of the page now: the rows of the page (opened again at a page change)
static int list_rows(int scr)
{
    switch (scr) {
    case SC_ALARMS:
        return s_nal;
    case SC_WORLD:
        return s_nworld + 1;
    case SC_TIMER:
        return timer_rows(NULL);
    case SC_SW:
        return s_sw.nlap;
    default:
        return 0;
    }
}
static void list_sync(void)
{
    if (s_list_scr != s_scr) {
        s_list_scr = s_scr;
        if (s_scr == SC_SW) {
            sw_list_open();
        } else {
            ccl_open(&s_list, list_rows(s_scr), RS(86), RS(86), gfx_h - RS(116), 0);
        }
    }
    ccl_set_n(&s_list, list_rows(s_scr));
}
// a swipe: the next page (dir 1) or the one before (-1)
static void page_go(int dir)
{
    int at = 0;
    for (int i = 0; i < NPAGE; i++) {
        at = PAGES[i] == s_scr ? i : at;
    }
    const int to = at + dir;
    if (to < 0 || to >= NPAGE) {
        return;
    }
    s_scr = PAGES[to];
    s_dots_t = s_now;
    s_toast[0] = 0;
    if (s_scr == SC_ALARMS) {
        al_load();
    }
    sfx_ui(SFX_TICK);
}
// CITIES: the list opens at the city of now (the home city, or the top for a new city of WORLD)
static void cities_sync(void)
{
    if (s_list_scr != SC_CITIES) {
        s_list_scr = SC_CITIES;
        tzp_open(&s_pick, s_pick_home ? s_home : -1, s_he);
    }
}
static bool is_page(int scr)
{
    for (int i = 0; i < NPAGE; i++) {
        if (PAGES[i] == scr) {
            return true;
        }
    }
    return false;
}

// THE RENDER OF THE ROUND PANEL
static void render(int64_t now)
{
    if (s_scr == SC_RING || s_scr == SC_KBD) {
        render_page(now);  // (the ring and the keyboard fill the circle at the size of the panel)
        return;
    }
    tfd_screen();
    tfd_noclip();
    s_nhit = 0;
    s_R = gfx_w / 2;
    s_cx = gfx_w / 2;
    s_cy = gfx_h / 2;
    if (s_scr == SC_CITIES) {
        cities_sync();
        const tzp_style_t st = {R_BG, R_CARD, R_FOCUS, C_TEXT, C_DIM, C_ACC};
        tzp_render(&s_pick, TX(s_pick_home ? T_HOME : T_CHOOSE_CITY), s_utc, &st);
        rtoast();
        return;
    }
    if (!is_page(s_scr)) {
        gfx_fill(R_BG);
        (s_scr == SC_EDIT ? r_edit : r_tnew)();
        rtoast();
        return;
    }
    list_sync();
    if (s_scr != SC_CLOCK) {
        gfx_fill(R_BG);
    }
    int al = 256;
    switch (s_scr) {
    case SC_ALARMS:
        r_alarms();
        break;
    case SC_WORLD:
        r_world();
        break;
    case SC_TIMER:
        r_timer();
        break;
    case SC_SW:
        r_sw();
        break;
    default: {
        face_render();
        const int64_t d = s_now - s_dots_t;  // (the face: the dots show after a page change, then fade)
        al = d < 1200 ? 256 : d < 1600 ? (int)(256 * (1600 - d) / 400) : 0;
        break;
    }
    }
    if (al > 0) {
        rdots(al);
    }
    rtoast();
}

// the face page: a double tap = the next face, a long press = the face <-> DIGITAL, a tap = the light of RETRO LCD
static void face_touch(int r, int64_t t)
{
    if (r == CCL_LONG) {
        s_facev ^= CCF_DIGITAL;
        store_set("ck_face", s_facev);
        s_tap_t = 0;
        sfx_ui(SFX_CLICK);
        return;
    }
    if (s_tap_t && t - s_tap_t < TAP2_MS) {
        s_tap_t = 0;
        if (!(s_facev & CCF_DIGITAL)) {
            s_facev = CCF_NEW | (((s_facev & 7) + 1) % CCF_N);
            store_set("ck_face", s_facev);
            s_light_t = 0;
            sfx_ui(SFX_CLICK);
        }
        return;
    }
    s_tap_t = t;
    if (!(s_facev & CCF_DIGITAL) && (s_facev & 7) == CCF_RETRO) {
        s_light_t = s_now + 3000;  // (the light of the LCD: a tap; the double tap that follows changes the face)
    }
}

// THE TOUCH OF THE ROUND PANEL
static void input(const input_event_t *ev)
{
    if (s_scr == SC_RING || s_scr == SC_KBD || s_scr == SC_EDIT || s_scr == SC_TNEW) {
        if (ev->kind == IN_DOWN) {
            s_sx0 = ev->x;
        }
        if ((s_scr == SC_EDIT || s_scr == SC_TNEW) && ev->kind == IN_UP && ev->x - s_sx0 > gfx_w / 4 &&
            s_drag_digit < 0) {
            s_scr = s_scr == SC_EDIT ? SC_ALARMS : SC_TIMER;  // (a swipe to the right: BACK)
            sfx_ui(SFX_BACK);
            return;
        }
        input_page(ev);  // (drawn at the size of the panel: the point as it is)
        return;
    }
    if (s_scr == SC_CITIES) {
        cities_sync();
        const int c = tzp_input(&s_pick, ev);
        if (c == TZP_BACK) {
            s_scr = SC_WORLD;
            sfx_ui(SFX_BACK);
        } else if (c >= 0) {
            city_pick(c);
            sfx_ui(SFX_CLICK);
        }
        return;
    }
    list_sync();
    const int r = ccl_input(&s_list, ev);
    if (r == CCL_SWIPE_L || r == CCL_SWIPE_R) {
        page_go(r == CCL_SWIPE_L ? 1 : -1);
        return;
    }
    if (r != CCL_TAP && r != CCL_LONG) {
        return;
    }
    if (s_scr == SC_CLOCK) {
        face_touch(r, ev->t_ms);
        return;
    }
    const int h = r == CCL_TAP ? hit_at(s_list.tap_x, s_list.tap_y) : -1;
    if (h >= 0) {
        hit_do(h);
        sfx_ui(SFX_CLICK);
    } else if (r == CCL_TAP && s_scr == SC_SW) {
        sw_go();  // (the stopwatch: a tap anywhere starts or pauses it)
        sfx_ui(SFX_CLICK);
    }
}

// each frame: the glide of the list
static void round_update(int64_t now)
{
    if (s_scr == SC_CITIES) {
        cities_sync();
        tzp_update(&s_pick, now);
    } else if (is_page(s_scr)) {
        list_sync();
        ccl_update(&s_list, now);
    }
}
#endif
