// NOW PLAYING of the drawer (included in drawer_round.inc): what plays, its keys, and the list of the sources above it.
// The rim is the track: it fills as the music goes on. A tap on the name of the source, or a swipe down, brings the list
// (media_hub.h: the phone, the board, the connected devices); a tap there takes a source and goes back.
// A board with a knob (BOARD_WHEEL) has a switch in place of the - and + keys: a turn of the knob is the VOLUME of the
// source that shows, or its place in the TRACK (md_turn()).
// The caller calls md_read() once for each frame and for each touch.
#include "led_ring.h"
#include "media_hub.h"

#define MD_RIM_R   214
#define MD_RIM_A   232.0f  // the rim: from this angle (degrees, 0 = right, + = up) with the clock, 284 degrees long
#define MD_RIM_DEG 284.0f

static struct {
    media_src_t src[MEDIA_SRCS];
    int n, cur;
} s_md;

static void md_read(void)
{
    s_md.n = media_list(s_md.src);
    s_md.cur = media_current(s_md.src, s_md.n);
}

#if BOARD_WHEEL
#define MD_SEEK_S                                                                                                      \
    5.0f  // the seconds of a click in the track; a long track has more: MD_SEEK_PARTS clicks for all of it
#define MD_SEEK_PARTS 120.0f

static int s_md_track = -1;  // the store "md_knob": 1 = the knob is the place in the track (-1: not read yet)
// what the knob does now: TRACK only with a source that can seek
static bool md_track(const media_src_t *s)
{
    if (s_md_track < 0) {
        s_md_track = store_get("md_knob", 0) != 0;
    }
    return s_md_track && media_can_seek(s);
}
static void md_track_set(bool on)
{
    s_md_track = on;
    store_set("md_knob", on);
}
// w clicks of the knob on this page. false = they are not for the source (THIS WATCH: the VOLUME of the board)
static bool md_turn(int w)
{
    md_read();
    const media_src_t *s = &s_md.src[s_md.cur];
    if (!s->here || s->id == MEDIA_SRC_BOARD) {
        return false;
    }
    if (md_track(s)) {
        const float dur = s->now.dur, step = fmaxf(MD_SEEK_S, dur / MD_SEEK_PARTS);
        const float to = fminf(fmaxf(media_pos(&s->now, tfn_now_ms()) + step * (float)w, 0), dur);
        media_seek(s, to, w);
        led_ring_arc((int)to, (int)dur + 1);
        return true;
    }
    for (int i = abs(w); i > 0; i--) {
        media_cmd(s, w > 0 ? MEDIA_VOL_UP : MEDIA_VOL_DOWN);
        md_read();  // (the volume after this step)
    }
    if (s->now.volume >= 0) {
        led_ring_arc(s->now.volume, 100);
    }
    return true;
}
// the switch: VOLUME at the left (DH_VDOWN), TRACK at the right (DH_VUP)
static void md_seg(int h, int *x, int *y, int *w, int *hh)
{
    *w = px(104);
    *hh = px(40);
    *x = X(h == DH_VDOWN ? 129 : 233);
    *y = Y(352);
}
#endif

static bool md_music(const media_src_t *s)
{
    return s->here && (s->now.title[0] || s->now.artist[0]);
}

// ---------------------------------------------------------------- the places
static void md_key(int h, int *x, int *y, int *r)
{
    static const int16_t P[][3] = {{126, 288, 38}, {233, 288, 50}, {340, 288, 38}, {172, 372, 24}, {294, 372, 24}};
    const int16_t *p = P[h - DH_PREV];
    *x = X(p[0]);
    *y = Y(p[1]);
    *r = px(p[2]);
}
static void md_row(int i, int *x, int *y, int *w, int *h)
{
    const int step = s_md.n > 4 ? 290 / s_md.n : 72;
    *h = px(step - 8);
    *y = Y(238 - s_md.n * step / 2 + i * step);
    rl_row(*y, *h, px(26), x, w);
    const int most = px(380);
    if (*w > most) {
        *x += (*w - most) / 2;
        *w = most;
    }
}
static int md_hit(int page, int x, int y)
{
    int bx, by, a, b;
    if (page == DP_SRC) {
        for (int i = 0; i < s_md.n; i++) {
            md_row(i, &bx, &by, &a, &b);
            if (ui_hit(x, y, bx, by, a, b, 0)) {
                return DH_SRC0 + i;
            }
        }
        return DH_NONE;
    }
    for (int h = DH_PREV; h <= (BOARD_WHEEL ? DH_NEXT : DH_VUP); h++) {
        md_key(h, &bx, &by, &a);
        if (rl_hit(x, y, bx, by, a)) {
            return h;
        }
    }
#if BOARD_WHEEL
    for (int h = DH_VDOWN; h <= DH_VUP; h++) {
        md_seg(h, &bx, &by, &a, &b);
        if (ui_hit(x, y, bx, by, a, b, 0)) {
            return h;
        }
    }
#endif
    return y >= Y(40) && y < Y(108) && abs(x - X(233)) < px(130) ? DH_SRC : DH_NONE;
}
// a key: true = the page goes back to NOW PLAYING
static bool md_act(int h)
{
    static const int CMD[] = {MEDIA_PREV, MEDIA_TOGGLE, MEDIA_NEXT, MEDIA_VOL_DOWN, MEDIA_VOL_UP};
#if BOARD_WHEEL
    if (h == DH_VDOWN || h == DH_VUP) {
        md_track_set(h == DH_VUP);
        return false;
    }
#endif
    if (h >= DH_PREV && h <= DH_VUP) {
        media_cmd(&s_md.src[s_md.cur], CMD[h - DH_PREV]);
        return false;
    }
    const int i = h - DH_SRC0;
    if (i >= 0 && i < s_md.n) {
        media_choose(s_md.src[i].id);
        s_md.cur = i;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- the drawing
static void md_time(float s, int x, int y)
{
    char b[16];
    const int t = (int)s;
    snprintf(b, sizeof b, t >= 3600 ? "%d:%02d:%02d" : "%d:%02d", t >= 3600 ? t / 3600 : t / 60,
             t >= 3600 ? t / 60 % 60 : t % 60, t % 60);
    ui_text_c(&KF_LABEL, x, y, b, theme_role(THEME_R_TEXT_2));
}
static void md_rim(const media_now_t *m, int64_t now)
{
    const float cx = X(233), cy = Y(233), r = MD_RIM_R * s_k, pos = media_pos(m, now);
    dw_band(cx, cy, r, MD_RIM_A, MD_RIM_A - MD_RIM_DEG, 4 * s_k, THEME_PANEL_TRACK);
    if (pos < 0 || m->dur <= 0) {
        return;
    }
    const float a = MD_RIM_A - MD_RIM_DEG * pos / m->dur, q = a * 0.01745329f;
    dw_band(cx, cy, r, MD_RIM_A, a, 4 * s_k, theme_role(THEME_R_GOLD));
    tfd_disc(cx + r * cosf(q), cy - r * sinf(q), 9 * s_k, theme_role(THEME_R_WHITE), 256);
    md_time(pos, X(98), Y(366));
    md_time(m->dur, X(368), Y(366));
}
// what a source with no music says: two lines
static const char *md_why(const media_src_t *s, const char **more)
{
    *more = "";
    if (s->here) {
        return "NOTHING PLAYS";
    }
    if (s->id != MEDIA_SRC_PHONE) {
        *more = "OPEN AN APP THAT PLAYS";
        return "NOTHING PLAYS";
    }
    ios_status_t st;
    ios_link_status(&st);
    switch (st.state) {
    case IOS_OFF:
        *more = "SETTINGS > CONNECT > IPHONE";
        return "THE IPHONE LINK IS OFF";
    case IOS_FAILED:
        return "NO MEMORY FOR BLUETOOTH NOW";
    case IOS_PAUSED:
        *more = "AN APP HAS BLUETOOTH";
        return "THE LINK WAITS";
    case IOS_LINKING:
        return "CONNECTING...";
    case IOS_READY:
        return "NO MUSIC SERVICE";
    default:
        *more = st.paired ? "KEEP IT NEAR" : "SETTINGS > CONNECT > PAIR";
        return st.paired ? "WAITING FOR THE IPHONE" : "NO IPHONE PAIRED";
    }
}
#if BOARD_WHEEL
static void md_knob(const media_src_t *s)
{
    const bool track = md_track(s);
    int x, y, w, hh;
    md_seg(DH_VDOWN, &x, &y, &w, &hh);
    f466_box(x, y, 2 * w, hh, hh / 2, THEME_GLASS_KEY);
    for (int h = DH_VDOWN; h <= DH_VUP; h++) {
        const bool on = s->here && track == (h == DH_VUP);
        char b[16] = "TRACK";
        md_seg(h, &x, &y, &w, &hh);
        if (on || s_dw.hit == h) {
            f466_box(x, y, w, hh, hh / 2, s_dw.hit == h ? THEME_GLASS_PRESS : THEME_GLASS_GOLD);
        }
        if (h == DH_VDOWN) {
            snprintf(b, sizeof b, s->here && s->now.volume >= 0 ? "VOL %d%%" : "VOLUME", s->now.volume);
        }
        const bool can = h == DH_VDOWN ? s->here : media_can_seek(s);
        ui_text_c(&KF_NAME, x + w / 2, y + (hh + KF_NAME.asc) / 2 - 1, b,
                  theme_role(on    ? (theme_glass() ? THEME_R_WHITE : THEME_R_ON_SOLID)
                             : can ? THEME_R_TEXT
                                   : THEME_R_TEXT_2));
    }
}
#else
static void md_volume_key(int h, uint16_t c)
{
    int x, y, r;
    md_key(h, &x, &y, &r);
    f466_box(x - r, y - r, 2 * r, 2 * r, r, s_dw.hit == h ? THEME_GLASS_PRESS : THEME_GLASS_KEY);
    tfd_rrect(x - px(9), y - px(2), 2 * px(9), px(4), px(2), c, 256);
    if (h == DH_VUP) {
        tfd_rrect(x - px(2), y - px(9), px(4), 2 * px(9), px(2), c, 256);
    }
}
#endif
static void md_page(int64_t now)
{
    const media_src_t *s = &s_md.src[s_md.cur];
    const uint16_t t1 = theme_role(THEME_R_TEXT), t2 = theme_role(THEME_R_TEXT_2);
    const bool music = md_music(s);
    char line[96];
    md_rim(&s->now, now);
    // the source, with the sign of a list under it
    notify_fit(&KF_NAME, s->name, px(200), line, sizeof line);
    const int w = ui_text_w(&KF_NAME, line) + px(56);
    f466_box(X(233) - w / 2, Y(52), w, px(38), px(19), s_dw.hit == DH_SRC ? THEME_GLASS_PRESS : THEME_GLASS_KEY);
    ui_text_c(&KF_NAME, X(233) - px(8), Y(77), line, theme_role(THEME_R_GOLD));
    const float ax = X(233) + w / 2 - 20 * s_k, ay = Y(72);
    tfd_line(ax - 6 * s_k, ay - 3 * s_k, ax, ay + 3 * s_k, 2.4f * s_k, t2, 256);
    tfd_line(ax, ay + 3 * s_k, ax + 6 * s_k, ay - 3 * s_k, 2.4f * s_k, t2, 256);
    // the music
    if (music) {
        ui_text_c(&KF_LABEL, X(233), Y(116), s->now.player, t2);
        const bool one = ui_text_w(&KF_BIG, s->now.title) <= px(350);
        rl_para(&KF_BIG, s->now.title, Y(one ? 168 : 152), px(31), px(34), Y(one ? 168 : 184), t1);
        notify_fit(&KF_TEXT, s->now.artist, px(350), line, sizeof line);
        ui_text_c(&KF_TEXT, X(233), Y(one ? 202 : 212), line, t2);
    } else {
        const char *more, *why = md_why(s, &more);
        ui_text_c(&KF_TEXT, X(233), Y(168), why, t1);
        ui_text_c(&KF_LABEL, X(233), Y(198), more, t2);
    }
    for (int h = DH_PREV; h <= DH_NEXT; h++) {
        int x, y, r;
        md_key(h, &x, &y, &r);
        const bool gold = h == DH_PLAY && s->here && s_dw.hit != h;
        f466_box(x - r, y - r, 2 * r, 2 * r, r,
                 s->here && s_dw.hit == h ? THEME_GLASS_PRESS
                 : gold                   ? THEME_GLASS_GOLD
                                          : THEME_GLASS_KEY);
        const uint16_t c = gold ? theme_role(theme_glass() ? THEME_R_WHITE : THEME_R_ON_SOLID) : s->here ? t1 : t2;
        media_symbol(h == DH_PREV   ? MEDIA_PREV
                     : h == DH_NEXT ? MEDIA_NEXT
                                    : MEDIA_TOGGLE,
                     (float)x, (float)y, s_k, s->now.state == MEDIA_PLAYING, c);
    }
#if BOARD_WHEEL
    md_knob(s);
#else
    md_volume_key(DH_VDOWN, s->here ? t1 : t2);
    md_volume_key(DH_VUP, s->here ? t1 : t2);
    snprintf(line, sizeof line, s->now.volume >= 0 ? "%d%%" : "VOL", s->now.volume);
    ui_text_c(&KF_NAME, X(233), Y(378), line, t2);
#endif
}
static void md_sources(void)
{
    ui_text_c(&KF_TEXT, X(233), Y(62), "CONTROL", theme_role(THEME_R_GOLD));
    for (int i = 0; i < s_md.n; i++) {
        const media_src_t *s = &s_md.src[i];
        int x, y, w, h;
        char line[96];
        md_row(i, &x, &y, &w, &h);
        const bool cur = i == s_md.cur;
        f466_box(x, y, w, h, h / 2,
                 s_dw.hit == DH_SRC0 + i ? THEME_GLASS_PRESS
                 : cur                   ? THEME_GLASS_GOLD
                                         : THEME_GLASS_CARD);
        const uint16_t t1 = theme_role(cur       ? (theme_glass() ? THEME_R_WHITE : THEME_R_ON_SOLID)
                                       : s->here ? THEME_R_TEXT
                                                 : THEME_R_TEXT_2);
        const int in = px(44), room = w - 2 * in, mid = y + h / 2;
        const char *more;
        const char *sub = md_music(s) ? (s->now.title[0] ? s->now.title : s->now.artist) : md_why(s, &more);
        const bool two = h >= px(50);
        notify_fit(&KF_NAME, s->name, room, line, sizeof line);
        ui_text_c(&KF_NAME, x + w / 2, mid + (two ? -px(3) : KF_NAME.asc / 2), line, t1);
        if (two) {
            notify_fit(&KF_LABEL, sub, room, line, sizeof line);
            ui_text_c(&KF_LABEL, x + w / 2, mid + px(18), line, cur ? t1 : theme_role(THEME_R_TEXT_2));
        }
        if (s->here && s->now.state == MEDIA_PLAYING) {
            media_symbol(MEDIA_TOGGLE, (float)(x + px(28)), (float)mid, s_k * 0.45f, false, t1);
        }
    }
}
