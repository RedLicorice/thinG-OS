// CLOCK ON A ROUND PANEL: THE PAGES (ALARMS, WORLD, TIMER, STOPWATCH) and the screens under them (the alarm, NEW
// TIMER); a part of ck_round.inc. The task: the app task (render). The memory: none of its own (the state of
// app_clock.c, the list s_list of ck_round.inc).
//
// The lists are round (cclist.h): the row in the middle is the focus (lighter); a row is as wide as the circle at its
// height. The keys are round, at least 48 px (about 5 mm). Each target goes into the hit list of ck_draw.inc.

// the top of the band of the lists of the pages and their row height (ck_round.inc list_sync)
#define RL_TOP RS(86)
#define RL_BOT (gfx_h - RS(116))

// the caps over a scrolled list: the black above and under the band
static void rcaps(void)
{
    gfx_fill_rect(0, 0, gfx_w, s_list.top, R_BG);
    gfx_fill_rect(0, s_list.bot, gfx_w, gfx_h - s_list.bot, R_BG);
}
// a sun (06:00 .. 18:00) or a moon on the colour bg
static void rdaynight(int cx, int cy, float r, int hour, uint16_t bg)
{
    if (hour >= 6 && hour < 18) {
        for (int i = 0; i < 8; i++) {
            const float a = i * 0.785f;
            tfd_line(cx + fcos(a) * r * 1.4f, cy + fsin(a) * r * 1.4f, cx + fcos(a) * r * 1.85f,
                     cy + fsin(a) * r * 1.85f, 2.0f, C_SUN, 256);
        }
        tfd_disc((float)cx, (float)cy, r, C_SUN, 256);
    } else {
        tfd_disc((float)cx, (float)cy, r, C_MOON, 256);
        tfd_disc(cx + r * 0.45f, cy - r * 0.3f, r * 0.85f, bg, 256);
    }
}
// a switch at (x, y) (its left edge, its middle)
static void rswitch(int x, int y, bool on)
{
    const int w = RS(58), h = RS(32);
    tfd_rrect(x, y - h / 2, w, h, h / 2, on ? C_ON : R_RIM, 256);
    tfd_disc((float)(on ? x + w - h / 2 : x + h / 2), (float)y, h / 2 - 4.0f, C_TEXT, 256);
}
// the rim of the circle as 60 marks; the first n are lit (the progress of the stopwatch and of a timer)
static void rrim(float n, uint16_t c)
{
    for (int i = 0; i < 60; i++) {
        const bool on = i < (int)n;
        cwf_tick(s_cx, s_cy, i * TAU_CK / 60, s_R * 0.965f, s_R * (i % 5 ? 0.925f : 0.905f), i % 5 ? 2.0f : 3.5f,
                 on ? c : R_CARD, 256);
    }
}

// ---------------------------------------------------------------- ALARMS
static void r_alarms(void)
{
    const ccl_t *l = &s_list;
    const int f = ccl_focus(l), h = l->rh - RS(8);
    char t[16], d[96];
    for (int i = 0; i < s_nal; i++) {
        const int y = ccl_row_y(l, i);
        if (y + h <= l->top || y >= l->bot) {
            continue;
        }
        int x, w;
        ccl_row_box(l, y, h, RS(16), &x, &w);
        rcard(x, y, w, h, i == f);
        const alarm_t *a = &s_al[i];
        const char *ap;
        hm_text(t, sizeof t, a->hour, a->min, &ap);
        const int base = y + h / 2 + KF_TITLE.asc / 2 - 2;
        tfd_text_l(&KF_TITLE, x + RS(26), base, t, a->on ? C_TEXT : C_FAINT, RS(130));
        const int tx = x + RS(30) + ui_text_w(&KF_TITLE, s_h24 ? "00:00" : "00:00") + (ap[0] ? RS(30) : RS(8));
        if (ap[0]) {
            tfd_text_l(&KF_LABEL, tx - RS(28), base, ap, C_DIM, RS(28));
        }
        days_text(d, sizeof d, a->days);
        const int room = x + w - RS(86) - tx;
        tfd_text_l(&KF_NAME, tx, y + h / 2 - 2, a->label[0] ? a->label : TX(T_ALARM), a->on ? C_TEXT : C_FAINT, room);
        tfd_text_l(&KF_LABEL, tx, y + h / 2 + RS(20), d, a->on ? C_ACC : C_FAINT, room);
        rswitch(x + w - RS(78), y + h / 2, a->on);
        hit_in(x, y, w - RS(88), h, H_ROW, i, l->top, l->bot);
        hit_in(x + w - RS(88), y, RS(88), h, H_TOGGLE, i, l->top, l->bot);
    }
    rcaps();
    rtitle(TX(T_ALARMS), false);
    if (!s_nal) {
        tfd_text_c(&KF_NAME, s_cx, s_cy, TX(T_NOALARM), C_DIM, RS(360));
        tfd_text_c(&KF_LABEL, s_cx, s_cy + RS(30), TX(T_RINGS_HERE), C_FAINT, RS(380));
    }
    rbtn_add(H_ADD);
}

// ---------------------------------------------------------------- WORLD
static void r_world(void)
{
    const ccl_t *l = &s_list;
    const int f = ccl_focus(l), h = l->rh - RS(8);
    char t[16], d[64];
    for (int i = 0; i < s_nworld + 1; i++) {
        const int y = ccl_row_y(l, i);
        if (y + h <= l->top || y >= l->bot) {
            continue;
        }
        const int c = i ? s_world[i - 1] : s_home;
        int x, w;
        ccl_row_box(l, y, h, RS(16), &x, &w);
        rcard(x, y, w, h, i == f);
        const int64_t lt = city_local(c, NULL, NULL);
        const int hr = (int)(lt % 86400 / 3600);
        rdaynight(x + RS(36), y + h / 2, RS(9), hr, i == f ? R_FOCUS : R_CARD);
        const char *ap;
        hm_text(t, sizeof t, hr, (int)(lt % 3600 / 60), &ap);
        const bool del = i && i == f;  // (the focus row of a city: its X)
        const int right = x + w - (del ? RS(76) : RS(24));
        const int tww = ui_text_w(&KF_BIG, s_time_ok ? t : "--:--");
        tfd_text_r(&KF_BIG, right, y + h / 2 + KF_BIG.asc / 2 - (ap[0] ? 6 : 1), s_time_ok ? t : "--:--", C_TEXT, tww);
        if (ap[0]) {
            tfd_text_r(&KF_LABEL, right, y + h / 2 + RS(28), ap, C_DIM, RS(40));
        }
        if (i) {
            offset_text(d, sizeof d, c);
        } else {
            snprintf(d, sizeof d, "%s", TX(T_HOME));
        }
        const int room = right - tww - RS(12) - (x + RS(60));
        tfd_text_l(&KF_NAME, x + RS(60), y + h / 2 - 2, CITIES[c].name[s_he ? 1 : 0], C_TEXT, room);
        tfd_text_l(&KF_LABEL, x + RS(60), y + h / 2 + RS(20), d, i ? C_DIM : C_ACC, room);
        if (!i) {
            hit_in(x, y, w, h, H_HOME, 0, l->top, l->bot);
        } else if (del) {
            rbtn(x + w - RS(44), y + h / 2, RS(22), IC_X, NULL, false, false, H_WDEL, i - 1);
        }
    }
    rcaps();
    rtitle(TX(T_WORLD), false);
    rbtn_add(H_ADDCITY);
}

// ---------------------------------------------------------------- TIMER
// the timers that are in use, in their order (map: the timer of each row); the count
static int timer_rows(int *map)
{
    int n = 0;
    for (int i = 0; i < TIMER_MAX; i++) {
        if (tm_left(i) >= 0) {
            if (map) {
                map[n] = i;
            }
            n++;
        }
    }
    return n;
}
static void r_timer(void)
{
    const ccl_t *l = &s_list;
    int map[TIMER_MAX];
    const int n = timer_rows(map), f = ccl_focus(l), h = l->rh - RS(8);
    char t[16], lb[48];
    float rim = 0;
    for (int k = 0; k < n; k++) {
        const int i = map[k], y = ccl_row_y(l, k);
        const int64_t left = tm_left(i);
        const ctimer_t *tm = &s_tm[i];
        if (k == f && tm->len_s) {  // (the rim: the time that is left of the focus timer)
            rim = 60.0f * (float)left / (float)((int64_t)tm->len_s * 1000);
        }
        if (y + h <= l->top || y >= l->bot) {
            continue;
        }
        int x, w;
        ccl_row_box(l, y, h, RS(16), &x, &w);
        rcard(x, y, w, h, k == f);
        const bool done = tm->state == TIMER_DONE, run = tm->state == TIMER_RUN;
        left_text(t, sizeof t, left);
        tfd_text_l(&KF_TITLE, x + RS(26), y + h / 2 + RS(4), done ? "0:00" : t,
                   done  ? C_WARN
                   : run ? C_TEXT
                         : C_DIM,
                   RS(150));
        if (tm->label[0]) {
            snprintf(lb, sizeof lb, "%s", tm->label);
        } else {
            left_text(lb, sizeof lb, (int64_t)tm->len_s * 1000);
        }
        tfd_text_l(&KF_LABEL, x + RS(28), y + h / 2 + RS(26), done ? TX(T_DONE) : lb, done ? C_WARN : C_DIM, RS(150));
        const int by = y + h / 2;
        rbtn(x + w - RS(46), by, RS(27), run ? IC_PAUSE : IC_PLAY, NULL, !run, false, H_TGO, i);
        rbtn(x + w - RS(110), by, RS(22), IC_RESET, NULL, false, false, H_TRESET, i);
        if (k == f) {
            rbtn(x + w - RS(164), by, RS(20), IC_X, NULL, s_tdel_i == i && s_now - s_tdel_t < 3000, false, H_TDEL, i);
        }
    }
    rcaps();
    rrim(rim, C_ACC);
    rtitle(TX(T_TIMER), false);
    if (!n) {
        tfd_text_c(&KF_NAME, s_cx, s_cy, TX(T_NOTIMER), C_DIM, RS(360));
    }
    rbtn_add(H_TNEW);
}

// ---------------------------------------------------------------- STOPWATCH
// the laps: a flat list under the time (the newest first)
static void sw_list_open(void)
{
    ccl_open(&s_list, s_sw.nlap, RS(36), RS(242), RS(344), 0);
    ccl_flat(&s_list);
}
static void r_sw(void)
{
    const uint32_t ms = sw_ms();
    rrim(ms % 60000 * 60.0f / 60000.0f, C_ACC);
    // the laps (a newer lap at the top), then the time
    const ccl_t *l = &s_list;
    char a[16], b[16], c1[8], c2[8], line[48];
    for (int k = 0; k < s_sw.nlap; k++) {
        const int y = ccl_row_y(l, k), i = s_sw.nlap - 1 - k;
        if (y < l->top || y + l->rh > l->bot) {
            continue;  // (only the whole rows: the rim of the stopwatch is beside the band)
        }
        int x, w;
        rl_t_row(y, l->rh - RS(4), l->top, l->bot, RS(70), &x, &w);
        tfd_rrect(x, y, w, l->rh - RS(4), (l->rh - RS(4)) / 2, R_CARD, 256);
        const uint32_t lap = s_sw.lap[i] - (i ? s_sw.lap[i - 1] : 0);
        sw_text(a, sizeof a, lap, c1, sizeof c1);
        sw_text(b, sizeof b, s_sw.lap[i], c2, sizeof c2);
        const int base = y + (l->rh - RS(4)) / 2 + KF_LABEL.asc / 2;
        snprintf(line, sizeof line, "%s %d", TX(T_LAP), i + 1);
        tfd_text_l(&KF_LABEL, x + RS(16), base, line, C_ACC, w / 3);
        snprintf(line, sizeof line, "%s%s", a, c1);
        tfd_text_c(&KF_LABEL, x + w / 2 + RS(6), base, line, C_TEXT, w / 3);
        snprintf(line, sizeof line, "%s%s", b, c2);
        tfd_text_r(&KF_LABEL, x + w - RS(16), base, line, C_DIM, w / 3);
    }
    rtitle(TX(T_STOPWATCH), false);
    char t[16], cs[8];
    sw_text(t, sizeof t, ms, cs, sizeof cs);
    const mfont_t *f = ms >= 3600000 ? &CK_L : &CK_XL;
    const int w = tw(f, t) + tw(&CK_M, cs) + 4, x = s_cx - w / 2, base = RS(190);
    mf_text(f, x, base, t, s_sw.run ? C_TEXT : C_DIM, 255, 0);
    mf_text(&CK_M, x + tw(f, t) + 4, base, cs, C_ACC, 255, 0);
    tfd_text_c(&KF_LABEL, s_cx, RS(222), TX(s_sw.run ? T_TAP_PAUSE : T_TAP_START), C_FAINT, RS(300));
    // LAP (while it runs) and RESET (while it is paused, with a time)
    rbtn(s_cx - RS(78), RS(392), RS(34), IC_NONE, TX(T_LAP), false, !s_sw.run, H_SWLAP, 0);
    rbtn(s_cx + RS(78), RS(392), RS(34), IC_RESET, NULL, false, s_sw.run || !ms, H_SWRESET, 0);
}

// ---------------------------------------------------------------- the alarm (EDIT)
// a chevron (up or down) at (x, y)
static void chevron(int x, int y, bool up, uint16_t c)
{
    const float d = up ? -1.0f : 1.0f, u = (float)RS(10);
    tfd_line(x - 1.4f * u, y - d * 0.6f * u, (float)x, y + d * 0.7f * u, 4.0f, c, 256);
    tfd_line((float)x, y + d * 0.7f * u, x + 1.4f * u, y - d * 0.6f * u, 4.0f, c, 256);
}
// a pill of a choice at (x, y): its text; a tap gives the id and arg
static void rpill(int x, int y, int w, const char *s, bool on, int id, int arg)
{
    const int h = RS(40);
    tfd_rrect(x, y - h / 2, w, h, h / 2, on ? C_ACC : R_KEY, 256);
    const kfont_t *f = ui_text_w(&KF_NAME, s) <= w - RS(14) ? &KF_NAME : &KF_LABEL;
    tfd_text_c(f, x + w / 2, y + f->asc / 2 - 1, s, on ? R_BG : C_TEXT, w - RS(10));
    hit(x, y - h / 2, w, h, id, arg);
}
static void r_edit(void)
{
    rtitle(s_ed.label[0] ? s_ed.label : TX(s_edit < 0 ? T_ADD : T_ALARM), true);
    // the time: the hour and the minute (a drag up or down on the digits, or the chevrons)
    const mfont_t *f = &CK_XL;
    const int base = RS(204);
    s_dig_w = RS(112);
    s_dig_h = f->asc + RS(24);
    s_dig_y = base - f->asc - RS(12);
    char b[24];
    for (int k = 0; k < 2; k++) {
        const int cx = s_cx + (k ? RS(80) : -RS(80));
        s_dig_x[k] = cx - s_dig_w / 2;
        tfd_rrect(s_dig_x[k], s_dig_y, s_dig_w, s_dig_h, RS(18), s_drag_digit == k ? R_FOCUS : R_CARD, 256);
        const int v = k == 0 ? (s_h24 ? s_ed.hour : (s_ed.hour % 12 ? s_ed.hour % 12 : 12)) : s_ed.min;
        snprintf(b, sizeof b, "%02d", v);
        mf_text(f, cx - tw(f, b) / 2, base, b, s_drag_digit == k ? C_ACC : C_TEXT, 255, 0);
        chevron(cx, s_dig_y - RS(16), true, C_DIM);
        chevron(cx, s_dig_y + s_dig_h + RS(16), false, C_DIM);
        hit(s_dig_x[k], s_dig_y - RS(40), s_dig_w, RS(38), H_UP, k);
        hit(s_dig_x[k], s_dig_y + s_dig_h + 2, s_dig_w, RS(38), H_DOWN, k);
    }
    mf_text(f, s_cx - tw(f, ":") / 2, base, ":", C_DIM, 255, 0);
    if (!s_h24) {
        tfd_text_l(&KF_NAME, s_cx + RS(142), base - f->asc / 2, s_ed.hour < 12 ? "AM" : "PM", C_DIM, RS(40));
    }
    // the days: seven round keys
    const int dy = RS(290), dr = RS(22), gap = RS(51);
    for (int i = 0; i < 7; i++) {
        const int dx = s_cx + (i - 3) * gap, on = (s_ed.days >> i) & 1;
        tfd_disc((float)dx, (float)dy, (float)dr, on ? C_ACC : R_KEY, 256);
        tfd_text_c(&KF_LABEL, dx, dy + KF_LABEL.asc / 2 - 1, DAY_SHORT[i][s_he ? 1 : 0], on ? R_BG : C_DIM, 2 * dr - 4);
        hit(dx - dr, dy - dr, 2 * dr, 2 * dr, H_DAY, i);
    }
    // the sound, the volume, the snooze (a tap: the next choice)
    static const int SNZ[4] = {5, 9, 10, 15};
    int sn = 0;
    for (int i = 0; i < 4; i++) {
        sn = SNZ[i] == s_ed.snooze ? i : sn;
    }
    const int vol = s_ed.vol <= 40 ? 0 : s_ed.vol <= 75 ? 1 : 2;
    static const int VOLS[3] = {30, 65, 100};
    const int pw = RS(120), py = RS(350), px = s_cx - (3 * pw + 2 * RS(8)) / 2;
    rpill(px, py, pw, SOUNDS[s_ed.sound % 4][s_he ? 1 : 0], false, H_SOUND, (s_ed.sound + 1) % 4);
    rpill(px + pw + RS(8), py, pw, TX(vol == 0 ? T_LOW : vol == 1 ? T_MID : T_HIGH), false, H_VOL, VOLS[(vol + 1) % 3]);
    snprintf(b, sizeof b, "%d %s", s_ed.snooze, TX(T_MIN));
    rpill(px + 2 * (pw + RS(8)), py, pw, b, false, H_SNZ, SNZ[(sn + 1) % 4]);
    // DELETE, SAVE, the NAME
    rbtn(s_cx, RS(410), RS(30), IC_CHECK, NULL, true, false, H_SAVE, 0);
    if (s_edit >= 0) {
        rbtn(s_cx - RS(78), RS(404), RS(24), IC_X, NULL, s_del_t && s_now - s_del_t < 3000, false, H_DEL, 0);
    }
    rbtn(s_cx + RS(78), RS(404), RS(24), IC_NONE, "Aa", false, false, H_LABEL, 0);
}

// ---------------------------------------------------------------- NEW TIMER
static void r_tnew(void)
{
    rtitle(s_tn_label[0] ? s_tn_label : TX(T_NEWTIMER), true);
    char t[16];
    snprintf(t, sizeof t, "%d:%02d", s_tn_min, s_tn_sec);
    const mfont_t *f = &CK_XL;
    mf_text(f, s_cx - tw(f, t) / 2, RS(200), t, C_TEXT, 255, 0);
    // the minutes at the sides of the time, the seconds under it
    rbtn(s_cx - RS(160), RS(166), RS(28), IC_MINUS, NULL, false, false, H_TMIN, -1);
    rbtn(s_cx + RS(160), RS(166), RS(28), IC_PLUS, NULL, false, false, H_TMIN, 1);
    tfd_text_c(&KF_LABEL, s_cx - RS(160), RS(214), TX(T_MIN), C_FAINT, RS(60));
    tfd_text_c(&KF_LABEL, s_cx + RS(160), RS(214), TX(T_MIN), C_FAINT, RS(60));
    rbtn(s_cx - RS(64), RS(252), RS(22), IC_MINUS, NULL, false, false, H_TSEC, -5);
    rbtn(s_cx + RS(64), RS(252), RS(22), IC_PLUS, NULL, false, false, H_TSEC, 5);
    tfd_text_c(&KF_LABEL, s_cx, RS(252) + KF_LABEL.asc / 2, TX(T_SEC), C_FAINT, RS(60));
    // the presets (minutes)
    static const int PRE[5] = {1, 3, 5, 10, 15};
    for (int i = 0; i < 5; i++) {
        snprintf(t, sizeof t, "%d", PRE[i]);
        rbtn(s_cx + (i - 2) * RS(62), RS(318), RS(25), IC_NONE, t, s_tn_min == PRE[i] && !s_tn_sec, false, H_TPRE,
             PRE[i]);
    }
    rbtn(s_cx, RS(400), RS(32), IC_PLAY, NULL, true, s_tn_min * 60 + s_tn_sec <= 0, H_TSTART, 0);
    rbtn(s_cx + RS(80), RS(394), RS(24), IC_NONE, "Aa", false, false, H_TLABEL, 0);
}
