// STUDIO: a song sequencer with 6 tracks (drums, bass, chords, keys, lead, voice),
// 8 patterns and a song chain, on the landscape screen (640 x 172).
//
// Pages (tabs at the top):
//   GRID   the step grid of the selected track, in two views (the button ZOOM / ALL):
//          ZOOM (the default): big cells. A touch lights the cell under the finger (the aim, also in words);
//          the note goes on or off when the finger comes off the glass. A slide moves the aim. A still
//          finger on a drum hit: the accent. Drag the row names up or down: scroll the rows.
//          ALL: the whole pattern, small. A tap opens ZOOM there. Drag a note to the right: a longer
//          note (drums: paint hits). Drag up or down: scroll the rows.
//          THE THUMB (round 3): a cell of ALL is 3-4 mm, a thumb lands 2-3 mm off: so no note on one tap.
//   SOUND  the instrument of the track (16 synths, 5 drum kits), volume, tone,
//          note length, octave, chord colour.
//   MIX    faders, mute and solo for each track, master volume and swing.
//   SONG   patterns A..H (tap: edit), COPY (then the pattern to write over, then the same pattern
//          again: TAP AGAIN), the song chain (tap a part, then a pattern; END ends the song there),
//          pattern or song mode, tempo, key, scale, length (the 320 frame: the button TEMPO).
//   VOICE  record your voice into 4 slots; the VOICE track plays them.
//   FILE   save and load 4 songs, a new song, the demo, the WAV+MIDI export, and LOAD MIDI:
//          a list of the MIDI files of TILES (/data/midi); a file becomes a song (studio.c,
//          studio_import_midi) and plays at once.
// The track list at the left (3.49: 2 x 3 buttons): tap = select, long touch = mute. The 320 frame:
// the button TRACK opens a picker of the 6 tracks (tap = select, long touch = mute).
// The engine (timing, instruments, files) is in studio.c.
// CoreS3 (320 x 240): the same pages with bigger controls. The grid: ALL 8 steps x 6 rows,
// ZOOM 4 steps x 4 rows (cells of 60 x 50 px); the left column has TRACK, PAT, the view and
// STEPS (the next steps). The SOUND page has the instruments above and the sliders below.

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_heap_caps.h"
#include "tfn/app.h"
#include "tfn/audio.h"
#include "tfn/board.h"
#include "tfn/media.h"
#include "drumkit/drumkit.h"
#include "tfn/export.h"
#include "tfn/gfx.h"
#include "tfn/storage.h"
#include "studio.h"
#include "tfn/sysui.h"
#include "tfn/wifi.h"
#include "kscroll/kscroll.h"
#include "aatext/aatext.h"

// THE TEXT: the Bungee faces of the firmware in place of the 5 x 7 dot font (libs/aatext). The views below (the Tab5,
// the round panels) draw their text with them too; the bottom clip of the file list cuts the text as well.
#define gfx_text           aat_text
#define gfx_text_width     aat_w
#define gfx_text_center    aat_text_center
#define gfx_text_center_in aat_text_center_in
#define gfx_clip_bottom    aat_clip_bottom
#define gfx_clip_reset     aat_clip_reset

// The Tab5 (640 x 360): STUDIO draws the layout of the 320 x 240 frame 1.5 times bigger on both axes (480 x 360, no
// uneven scale), and a side panel at the right (x 480..640): PLAY, the pattern, the tempo and the 6 tracks. The
// wrappers below scale the drawing; the text of scale 1 becomes scale 2 (the labels on the 0.17 mm pixels), and
// gfx_text_width gives the width of that text in the 320 frame, so the words stay in their places.
// studio_input_tab5 changes a touch on the left part back to the 320 frame.
#if BOARD_UI_TABLET
#define ST_WIDE 0
#define ST_TAB5 1
#define T5_W    480  // the 320 x 240 layout x 1.5
#define T5_PX   480  // the side panel: x 480..640
static int t5(int v)
{
    return v >= 0 ? v * 3 / 2 : -((-v * 3 + 1) / 2);
}
static int t5_scale(int sc)
{
    return sc <= 1 ? 2 : sc * 3 / 2;
}
static int t5_ty(int y, int sc)
{
    return t5(y) + (21 * sc / 2 - 7 * t5_scale(sc)) / 2;
}  // (the middle of the text stays)
static void t5_fill_rect(int x, int y, int w, int h, uint16_t c)
{
    int x0 = t5(x), y0 = t5(y);
    gfx_fill_rect(x0, y0, t5(x + w) - x0, t5(y + h) - y0, c);
}
static void t5_frame_rect(int x, int y, int w, int h, int t, uint16_t c)
{
    int x0 = t5(x), y0 = t5(y);
    gfx_frame_rect(x0, y0, t5(x + w) - x0, t5(y + h) - y0, t5(t) > 0 ? t5(t) : 1, c);
}
static void t5_fill_circle(int cx, int cy, int r, uint16_t c)
{
    gfx_fill_circle(t5(cx), t5(cy), t5(r), c);
}
static void t5_text(int x, int y, const char *s, int sc, uint16_t c)
{
    gfx_text(t5(x), t5_ty(y, sc), s, t5_scale(sc), c);
}
static void t5_text_center_in(int x, int w, int y, const char *s, int sc, uint16_t c)
{
    int x0 = t5(x), bw = t5(x + w) - x0;
    // (a word that is too wide for its box: a smaller face; its middle row stays)
    aat_text_fit(x0 + 1, bw - 2, t5_ty(y, sc), s, t5_scale(sc), c);
}
static void t5_text_center(int y, const char *s, int sc, uint16_t c)
{
    gfx_text_center_in(0, T5_W, t5_ty(y, sc), s, t5_scale(sc), c);
}
static int t5_text_width(const char *s, int sc)
{
    return (gfx_text_width(s, t5_scale(sc)) * 2 + 2) / 3;
}
static void t5_clip_bottom(int y)
{
    gfx_clip_bottom(t5(y));
}
#undef gfx_text  // (the anti-aliased names of the top of the file: the functions above use them)
#undef gfx_text_center
#undef gfx_text_center_in
#undef gfx_text_width
#undef gfx_clip_bottom
#define gfx_fill_rect      t5_fill_rect
#define gfx_frame_rect     t5_frame_rect
#define gfx_fill_circle    t5_fill_circle
#define gfx_text           t5_text
#define gfx_text_center    t5_text_center
#define gfx_text_center_in t5_text_center_in
#define gfx_text_width     t5_text_width
#define gfx_clip_bottom    t5_clip_bottom
#elif BOARD_ROUND
// THE ROUND PANELS (APP_ROUND_HI): the 320 x 240 layout in the round view (st_rv.inc): each row follows the circle.
#define ST_WIDE 0
#define ST_TAB5 0
#define ST_RND  1
#include "st_rv.inc"
#elif BOARD_BAR_SCREEN
#define ST_WIDE 1
#define ST_TAB5 0
#else
#define ST_WIDE 0
#define ST_TAB5 0
#endif

#if ST_WIDE
#define SCR_W    640
#define SCR_H    172
#define TOP_H    36  // the tabs: 58 x 36 px (7.7 x 4.8 mm; they were 22 px high)
#define LIST_W   90  // the track list: 2 columns x 3 rows of 45 x 44 px (6.0 x 5.9 mm)
#define TRACK_W  45
#define TRACK_H  44
#define LABEL_X  92
#define LABEL_W  36
#define GRID_X   128
#define GRID_Y   38
#define A_CW     32  // ALL: the whole pattern, small (16 steps x 6 rows): a tap opens ZOOM there
#define A_CH     22
#define A_ROWS   6
#define A_STEPS  16
#define Z_CW     64  // ZOOM: 8 steps x 3 rows of 64 x 44 px (8.5 x 5.9 mm)
#define Z_CH     44
#define Z_ROWS   3
#define Z_STEPS  8
#define TAB_W    58
#define PLAY_X   352  // the top bar: PLAY 352..400, the pattern 404..444, the tempo 448..516 (a tap: SONG)
#define PLAY_END 402
#define PAT_END  446
#define BPM_END  518
#define VIEW_X   520  // the GRID page: ZOOM / ALL 520..578 and STEPS 582..640 in the top bar
#define STEPS_X  580
#define MSG_Y    150
#else
// CoreS3 (320 x 240; the AMOLED shows it x 1.4: 0.111 mm a px)
#define SCR_W   320
#define SCR_H   240
#define TOP_H   38  // the tabs (45 x 38 px: AMOLED 5.0 x 4.2 mm), then the play head line under them
#define TAB_H   34
#define LIST_W  42  // the left column (GRID, SOUND): TRACK (a picker of the 6 tracks); GRID: PAT, VIEW, STEPS
#define LABEL_X 44
#if ST_TAB5
// (the Tab5: the names of the rows are 4 px wider, for 5 letters of scale 2; the cells 1 px narrower)
#define LABEL_W 40
#define GRID_X  84
#define A_CW    29
#define Z_CW    59
#else
#define LABEL_W 36
#define GRID_X  80
#define A_CW    30  // ALL: 8 steps x 6 rows (a tap opens ZOOM there)
#define Z_CW    60  // ZOOM: 4 steps x 4 rows of 60 x 50 px (AMOLED 6.7 x 5.6 mm)
#endif
#define GRID_Y   38
#define A_CH     33
#define A_ROWS   6
#define A_STEPS  8
#define Z_CH     50
#define Z_ROWS   4
#define Z_STEPS  4
#define TAB_W    45
#define PLAY_X   270  // PLAY 270..320 (50 x 38)
#define PLAY_END 320
#define PAT_END  320
#define BPM_END  320
#define MSG_Y    218
// the left column: x 0..42, the buttons (y, h)
static const int16_t COL_Y[4] = {40, 92, 142, 192}, COL_H[4] = {48, 46, 46, 48};
enum {
    COL_TRACK,
    COL_PAT,
    COL_VIEW,
    COL_STEPS
};
#endif
// the grid: ALL or ZOOM (s_zoom)
static bool s_zoom = true;
#define CELL_W          (s_zoom ? Z_CW : A_CW)
#define CELL_H          (s_zoom ? Z_CH : A_CH)
#define VIS_ROWS        (s_zoom ? Z_ROWS : A_ROWS)
#define VIS_STEPS       (s_zoom ? Z_STEPS : A_STEPS)
#define STEP_PAGES(len) (((len) + VIS_STEPS - 1) / VIS_STEPS)
#define DRAG_PX         12
#define MIDI_EVENTS     12000

enum {
    PG_GRID,
    PG_SOUND,
    PG_MIX,
    PG_SONG,
    PG_VOICE,
    PG_FILE,
    PG_COUNT
};
#ifndef ST_RND
#define ST_RND 0
#endif
#if ST_RND
// (the round view: the top row is narrow, so the tabs have names of at most 4 letters)
static const char *const PAGE_NAMES[PG_COUNT] = {"GRID", "SND", "MIX", "SONG", "VOX", "FILE"};
#else
static const char *const PAGE_NAMES[PG_COUNT] = {"GRID", "SOUND", "MIX", "SONG", "VOICE", "FILE"};
#endif
static const char *const TRACK_NAMES[ST_TRACKS] = {"DRUMS", "BASS", "CHORDS", "KEYS", "LEAD", "VOICE"};
static const char *const PART_NAMES[ST_TRACKS] = {"DRUMS", "PART 1", "PART 2", "PART 3", "PART 4", "PART 5"};

// a song from a MIDI file has parts of the file in its tracks, not bass, chords ...
static const char *track_name(int t)
{
    return (g_song->flags & ST_F_MIDI) ? PART_NAMES[t] : TRACK_NAMES[t];
}

// LOAD MIDI: the MIDI files of TILES
#define MF_MAX  48
#define MF_NAME 48
#if ST_WIDE
#define MF_X     96  // the list: 2 columns from x 96, rows of 48 px from y 38
#define MF_Y     38
#define MF_COLS  2
#define MF_COL_W 268
#define MF_RH    48
#define MF_VIS_H 134
#else
#define MF_X     2  // the list: 1 column, rows of 40 px from y 80
#define MF_Y     80
#define MF_COLS  1
#define MF_COL_W 310
#define MF_RH    40
#define MF_VIS_H 160
#endif
static char s_mf[MF_MAX][MF_NAME];
static int s_nmf;
static bool s_mf_view;           // the FILE page shows the MIDI list
static float s_mf_scroll;        // the position of the MIDI list to draw (ks_pos(&s_mf_ks), set in each update)
static kscroll_t s_mf_ks;        // the momentum scroll of the MIDI list (libs/kscroll)
static bool s_mf_drag, s_mf_on;  // s_mf_on: this touch goes to the scroll of the list
static uint32_t s_song_hash;     // the notes and the chain at the import (the stream)
static int s_hash_frames;

// a hash of the notes and the chain: a change ends the stream of the MIDI file
static uint32_t song_hash(void)
{
    uint32_t h = 2166136261u;
    const uint32_t *w = (const uint32_t *)g_song->pat;
    for (size_t i = 0; i < sizeof(g_song->pat) / 4; i++) {
        h = (h ^ w[i]) * 16777619u;
    }
    for (int i = 0; i < ST_CHAIN; i++) {
        h = (h ^ (uint8_t)g_song->chain[i]) * 16777619u;
    }
    return h;
}

enum {
    DRAG_NONE,
    DRAG_SCROLL,
    DRAG_EXTEND,
    DRAG_PAINT,
    DRAG_FADER,
    DRAG_SLIDER
};
enum {
    EXP_NONE,
    EXP_RUN,
    EXP_SAVE,
    EXP_DONE,
    EXP_FAIL
};

static int s_page, s_track;
static int s_row0[ST_TRACKS];
static int s_stpage;
static int64_t s_touch_ms = -100000;  // the last touch (the screen follows the song only 3 s after it)
static float s_meter[ST_TRACKS];
static uint32_t s_seen_hits[ST_TRACKS];
static int64_t s_last;

// touch
static bool s_down;
static int s_x0, s_y0, s_drag;
static int s_cell_row, s_cell_step;  // grid cell under the first touch
static bool s_paint_on;
static float s_scroll_acc;
static int s_press = -1;           // pressed control (for the highlight)
static int s_drag_id = -1;         // fader or slider in use
static bool s_aim_on, s_aim_used;  // ZOOM: the aim (the cell under the finger); a long press used the touch
static int s_aim_step, s_aim_row;
static bool s_pick;       // the 320 frame: the track picker shows
static bool s_copy;       // SONG: COPY mode
static bool s_song_opts;  // SONG (320 frame): the TEMPO view
static int s_chain_pg;    // SONG (320 frame): the parts 1-8 (0) or 9-16 (1)

// song page: selected chain slot (-1 = none)
static int s_chain_sel = -1;
// file page: a second tap confirms (id and time)
static int s_confirm = -1;
static int64_t s_confirm_until;
static int64_t s_taps[4];
static int s_ntaps;
static bool s_used[ST_FILES + 1];  // song files on the flash (read when the page opens)

// message line
static char s_msg[80];
static int64_t s_msg_until;

// export
static int s_exp;
static int16_t *s_exp_buf;
static uint32_t s_exp_len;
static midi_t s_exp_midi;
static char s_exp_name[48];

static uint16_t c_bg, c_panel, c_line, c_text, c_dim, c_accent;

static uint16_t track_color(int t, int v)
{
    static const int16_t HUE[ST_TRACKS] = {20, 210, 275, 130, 50, 320};
    return hsv(HUE[t % ST_TRACKS], 190, v < 0 ? 0 : v > 255 ? 255 : v);
}

static void message(const char *m, int64_t now)
{
    snprintf(s_msg, sizeof(s_msg), "%s", m);
    s_msg_until = now + 2500;
}

static st_pattern_t *edit_pat(int t)
{
    return &g_song->pat[g_st.edit][t];
}

static int max_row0(int t)
{
    int n = studio_rows(t) - VIS_ROWS;
    return n < 0 ? 0 : n;
}

// ---------------------------------------------------------------- note editing

static void note_remove(st_pattern_t *p, int step, int row)
{
    uint32_t bit = 1u << row;
    p->on[step] &= ~bit;
    for (int s = step + 1; s < ST_STEPS && (p->tie[s] & bit) && !(p->on[s] & bit); s++) {
        p->tie[s] &= ~bit;
    }
}

// the start step of the note that covers (step, row), or -1
static int note_start(const st_pattern_t *p, int step, int row)
{
    uint32_t bit = 1u << row;
    for (int s = step; s >= 0; s--) {
        if (p->on[s] & bit) {
            return s;
        }
        if (!(p->tie[s] & bit)) {
            return -1;
        }
    }
    return -1;
}

static void grid_tap(int step, int row)
{
    st_pattern_t *p = edit_pat(s_track);
    uint32_t bit = 1u << row;
    const st_track_t *tr = &g_song->track[s_track];
    if (tr->type == TT_DRUMS) {
        if (p->on[step] & bit) {
            p->on[step] &= ~bit;
            p->tie[step] &= ~bit;
        } else {
            p->on[step] |= bit;
            studio_preview(s_track, row);
        }
        return;
    }
    if (p->on[step] & bit) {
        note_remove(p, step, row);
    } else if (p->tie[step] & bit) {
        // inside a long note: it ends before this step
        for (int s = step; s < ST_STEPS && (p->tie[s] & bit) && !(p->on[s] & bit); s++) {
            p->tie[s] &= ~bit;
        }
    } else {
        p->on[step] |= bit;
        studio_preview(s_track, row);
    }
}

// drag to the right from a note: the note lasts to the step under the finger
static void grid_extend(int start, int step, int row)
{
    st_pattern_t *p = edit_pat(s_track);
    uint32_t bit = 1u << row;
    int len = g_song->len;
    if (step < start) {
        step = start;
    }
    if (step >= len) {
        step = len - 1;
    }
    p->on[start] |= bit;
    for (int s = start + 1; s <= step; s++) {
        p->on[s] &= ~bit;
        p->tie[s] |= bit;
    }
    // shorter than before: clear the old tail
    for (int s = step + 1; s < ST_STEPS && (p->tie[s] & bit) && !(p->on[s] & bit); s++) {
        p->tie[s] &= ~bit;
    }
}

static bool grid_cell(int x, int y, int *step, int *row)
{
    if (x < GRID_X || y < GRID_Y || y >= GRID_Y + VIS_ROWS * CELL_H) {
        return false;
    }
    int col = (x - GRID_X) / CELL_W;
    if (col >= VIS_STEPS) {
        return false;
    }
    int sr = (y - GRID_Y) / CELL_H;
    *step = s_stpage * VIS_STEPS + col;
    *row = s_row0[s_track] + (VIS_ROWS - 1 - sr);
    return *step < g_song->len && *row < studio_rows(s_track);
}

// ---------------------------------------------------------------- export

static void export_free(void)
{
    free(s_exp_buf);
    s_exp_buf = NULL;
    midi_end(&s_exp_midi);
}

static void export_start(int64_t now)
{
    if (audio_muted()) {
        message("TURN THE SOUND ON (SETUP) TO EXPORT", now);
        return;
    }
    if (!storage_ok()) {
        message("NO FILE STORAGE", now);
        return;
    }
    int pr = export_progress();
    if (pr >= 0 && pr < 100) {
        message("A SAVE RUNS NOW, WAIT", now);
        return;
    }
    s_exp_len = studio_export_samples();
    s_exp_buf = heap_caps_malloc(s_exp_len * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (!s_exp_buf || !midi_begin(&s_exp_midi, MIDI_EVENTS)) {
        export_free();
        message("NOT ENOUGH MEMORY FOR THE EXPORT", now);
        return;
    }
    studio_export(s_exp_buf, s_exp_len, &s_exp_midi);
    g_st.playing = true;
    s_exp = EXP_RUN;
}

static void export_cancel(void)
{
    if (s_exp == EXP_RUN) {
        studio_export_cancel();
        export_free();
    }
    s_exp = EXP_NONE;
}

static void export_update(int64_t now)
{
    if (s_exp == EXP_RUN) {
        int st = studio_export_state();
        if (st == SEXP_DONE && !audio_capturing()) {
            g_st.playing = false;
            studio_export_cancel();
            export_next_name(g_song->song_mode ? "song" : "loop", s_exp_name, sizeof(s_exp_name));
            bool ok = export_save_async(s_exp_name, s_exp_buf, s_exp_len, AUDIO_SAMPLE_RATE, &s_exp_midi, g_song->bpm);
            s_exp_buf = NULL;
            s_exp = ok ? EXP_SAVE : EXP_FAIL;
            if (!ok) {
                message("COULD NOT SAVE THE EXPORT", now);
            }
        } else if (st == SEXP_OFF) {
            export_free();
            s_exp = EXP_NONE;
        }
    } else if (s_exp == EXP_SAVE) {
        int p = export_progress();
        if (p >= 100) {
            s_exp = EXP_DONE;
            sfx_play(SFX_POWERUP);
        } else if (p < 0) {
            s_exp = EXP_FAIL;
            message("COULD NOT WRITE THE FILE", now);
        }
    }
}

// ---------------------------------------------------------------- app

static void studio_app_init(void)
{
    c_bg = rgb(12, 13, 26);
    c_panel = rgb(26, 29, 52);
    c_line = rgb(44, 48, 80);
    c_text = rgb(255, 255, 255);
    c_dim = rgb(140, 150, 190);
    c_accent = rgb(255, 220, 60);
    studio_init();
    for (int t = 0; t < ST_TRACKS; t++) {
        s_row0[t] = 0;
    }
    s_row0[1] = 0;  // bass: from the key note
    s_row0[3] = 3;
    s_row0[4] = 0;
}

// SAVE TO: the action that waits for the answer of the question (PEND_SAVE + n = the save to song n)
enum {
    PEND_NONE,
    PEND_EXPORT,
    PEND_SAVE
};
static int s_pend;
static volatile bool s_pend_go;
static const pitems_t PANEL;
static const media_local_t MEDIA;
static void studio_enter(int64_t now)
{
    s_last = now;
    s_pend = PEND_NONE;
    s_pend_go = false;
    sysui_panel_items(&PANEL);
    media_local(&MEDIA);
    s_down = false;
    s_drag = DRAG_NONE;
    s_press = -1;
    s_chain_sel = -1;
    s_exp = EXP_NONE;
    s_aim_on = s_pick = s_copy = s_song_opts = false;
    if (!g_song) {
        return;
    }
    for (int t = 0; t < ST_TRACKS; t++) {
        s_seen_hits[t] = g_st.hits[t];
    }
    studio_start();
}

static void studio_leave(void)
{
    if (!g_song) {
        return;
    }
    export_cancel();
    if (studio_recording()) {
        studio_rec_stop();
    }
    studio_stop();
    studio_save(0);
}

// ---------------------------------------------------------------- input: top bar and track list

// the step pages of the grid (of VIS_STEPS steps)
static void step_page_next(void)
{
    int pages = STEP_PAGES(g_song->len);
    s_stpage = pages > 1 ? (s_stpage + 1) % pages : 0;
    sfx_play(SFX_TICK);
}

// ZOOM or ALL: the first step and the middle row on the screen stay on the screen
static void set_zoom(bool z, int step, int row)
{
    if (step < 0) {
        step = s_stpage * VIS_STEPS;
    }
    if (row < 0) {
        row = s_row0[s_track] + VIS_ROWS / 2;
    }
    s_zoom = z;
    s_stpage = step / VIS_STEPS;
    if (s_stpage >= STEP_PAGES(g_song->len)) {
        s_stpage = 0;
    }
    int r = row - (VIS_ROWS - 1) / 2;
    s_row0[s_track] = r < 0 ? 0 : r > max_row0(s_track) ? max_row0(s_track) : r;
    s_aim_on = false;
}

static void top_input(const input_event_t *ev)
{
    int x = ev->x;
    if (x < PG_COUNT * TAB_W) {
        s_page = x / TAB_W;
        s_chain_sel = -1;
        s_copy = false;
        s_pick = false;
        if (s_page == PG_FILE) {
            for (int n = 1; n <= ST_FILES; n++) {
                s_used[n] = studio_file_used(n);
            }
            s_mf_view = false;
        }
        sfx_play(SFX_TICK);
    } else if (x >= PLAY_X && x < PLAY_END) {
        if (s_exp == EXP_RUN) {
            export_cancel();
        }
        g_st.playing = !g_st.playing;
    }
#if ST_WIDE
    else if (x >= PLAY_END && x < PAT_END) {
        // the pattern letter: the next pattern
        g_st.edit = (int8_t)((g_st.edit + 1) % ST_PATTERNS);
        sfx_play(SFX_TICK);
    } else if (x >= PAT_END && x < BPM_END) {
        s_page = PG_SONG;
        s_song_opts = false;
    } else if (s_page == PG_GRID && x >= VIEW_X && x < STEPS_X - 2) {
        set_zoom(!s_zoom, -1, -1);
        sfx_play(SFX_TICK);
    } else if (s_page == PG_GRID && x >= STEPS_X) {
        step_page_next();
    }
#endif
}

#if ST_WIDE
// the track list: 2 columns x 3 rows; a tap selects, a long press mutes
static int list_at(int x, int y)
{
    if (x < 0 || x >= LIST_W || y < GRID_Y) {
        return -1;
    }
    int c = x / TRACK_W, r = (y - GRID_Y) / TRACK_H;
    if (c > 1 || r > 2) {
        return -1;
    }
    return r * 2 + c;
}

static void list_input(const input_event_t *ev)
{
    int t = list_at(ev->x, ev->y);
    if (t < 0) {
        return;
    }
    if (ev->kind == IN_TAP) {
        s_track = t;
        s_aim_on = false;
        if (s_page != PG_GRID && s_page != PG_SOUND) {
            s_page = PG_GRID;
        }
        sfx_play(SFX_TICK);
    } else if (ev->kind == IN_LONG) {
        g_song->track[t].mute = !g_song->track[t].mute;
        sfx_play(SFX_SWITCH);
    }
}
#else
// the track picker (a tap on TRACK): 2 columns x 3 rows of 136 x 64 px over the page
#define PK_X 46
#define PK_Y 40
#define PK_W 136
#define PK_H 60
static int pick_at(int x, int y)
{
    if (x < PK_X || y < PK_Y) {
        return -1;
    }
    int c = (x - PK_X) / (PK_W + 2), r = (y - PK_Y) / (PK_H + 2);
    if (c > 1 || r > 2) {
        return -1;
    }
    return r * 2 + c;
}

// the left column: TRACK (both pages); PAT, VIEW, STEPS (GRID)
static int col_at(int y)
{
    for (int i = 0; i < 4; i++) {
        if (y >= COL_Y[i] - 2 && y < COL_Y[i] + COL_H[i] + 2) {
            return i;
        }
    }
    return -1;
}

static void list_input(const input_event_t *ev)
{
    if (ev->kind != IN_TAP) {
        return;
    }
    int b = col_at(ev->y);
    if (b == COL_TRACK) {
        s_pick = !s_pick;
        sfx_play(SFX_TICK);
        return;
    }
    if (s_page != PG_GRID || b < 0) {
        return;
    }
    s_pick = false;
    if (b == COL_PAT) {
        g_st.edit = (int8_t)((g_st.edit + 1) % ST_PATTERNS);
        sfx_play(SFX_TICK);
    } else if (b == COL_VIEW) {
        set_zoom(!s_zoom, -1, -1);
        sfx_play(SFX_TICK);
    } else if (b == COL_STEPS) {
        step_page_next();
    }
}

// a touch while the picker shows: a tap picks a track, a long press mutes it, a tap elsewhere closes it
static void pick_input(const input_event_t *ev)
{
    int t = pick_at(ev->x, ev->y);
    if (ev->kind == IN_TAP) {
        if (t >= 0) {
            s_track = t;
            s_aim_on = false;
            sfx_play(SFX_TICK);
        }
        s_pick = false;
    } else if (ev->kind == IN_LONG && t >= 0) {
        g_song->track[t].mute = !g_song->track[t].mute;
        sfx_play(SFX_SWITCH);
    }
}
#endif

// ---------------------------------------------------------------- input: grid

// THE AIM (ZOOM): the cell under the finger lights while the finger is down (its row name and step show at the top);
// the note goes in (or out) when the finger comes off the glass, in the cell of the aim. A finger that slides moves
// the aim; a finger that leaves the cells does nothing. So a person sees the cell before the note changes.
static void aim_at(int x, int y)
{
    int step, row;
    if (grid_cell(x, y, &step, &row)) {
        s_aim_on = true;
        s_aim_step = step;
        s_aim_row = row;
    } else {
        s_aim_on = false;
    }
}

static void grid_input(const input_event_t *ev)
{
    int step, row;
    const st_track_t *tr = &g_song->track[s_track];
    bool drums = tr->type == TT_DRUMS;
    // the row names: a drag up or down scrolls the rows (both views)
    bool on_names = s_x0 >= LABEL_X && s_x0 < GRID_X;
    switch (ev->kind) {
    case IN_DOWN:
        s_cell_row = s_cell_step = -1;
        s_aim_on = false;
        s_aim_used = false;
        if (grid_cell(ev->x, ev->y, &step, &row)) {
            s_cell_step = step;
            s_cell_row = row;
            if (s_zoom) {
                aim_at(ev->x, ev->y);
            }
        }
        s_scroll_acc = 0;
        break;
    case IN_MOVE: {
        int dx = ev->x - s_x0, dy = ev->y - s_y0;
        if (s_zoom && !on_names) {
            if (!s_aim_used) {
                aim_at(ev->x, ev->y);  // ZOOM: a slide moves the aim
            }
            break;
        }
        if (s_drag == DRAG_NONE) {
            if (abs(dy) > DRAG_PX && abs(dy) > abs(dx)) {
                s_drag = DRAG_SCROLL;
                input_tap_cancel();  // (the drag wins: no tap on the grid at the lift)
            } else if (!s_zoom && abs(dx) > DRAG_PX && s_cell_row >= 0) {
                input_tap_cancel();
                if (drums) {
                    s_drag = DRAG_PAINT;
                    s_paint_on = !(edit_pat(s_track)->on[s_cell_step] & (1u << s_cell_row));
                } else {
                    s_drag = DRAG_EXTEND;
                    int st = note_start(edit_pat(s_track), s_cell_step, s_cell_row);
                    if (st < 0) {
                        st = s_cell_step;
                        studio_preview(s_track, s_cell_row);
                    }
                    s_cell_step = st;
                }
            }
        }
        if (s_drag == DRAG_SCROLL) {
            // finger down = see lower rows (the top row is the highest)
            s_scroll_acc += (float)(ev->y - s_y0) / CELL_H;
            s_y0 = ev->y;
            int n = (int)s_scroll_acc;
            if (n) {
                s_scroll_acc -= n;
                int r = s_row0[s_track] + n;
                s_row0[s_track] = r < 0 ? 0 : r > max_row0(s_track) ? max_row0(s_track) : r;
            }
        } else if (s_drag == DRAG_EXTEND) {
            int col = (ev->x - GRID_X) / CELL_W;
            if (col < 0) {
                col = 0;
            }
            if (col >= VIS_STEPS) {
                col = VIS_STEPS - 1;
            }
            grid_extend(s_cell_step, s_stpage * VIS_STEPS + col, s_cell_row);
        } else if (s_drag == DRAG_PAINT) {
            if (grid_cell(ev->x, s_y0, &step, &row) && row == s_cell_row) {
                st_pattern_t *p = edit_pat(s_track);
                uint32_t bit = 1u << row;
                if (s_paint_on && !(p->on[step] & bit)) {
                    p->on[step] |= bit;
                    studio_preview(s_track, row);
                } else if (!s_paint_on) {
                    p->on[step] &= ~bit;
                    p->tie[step] &= ~bit;
                }
            }
        }
        break;
    }
    case IN_UP:
        // ZOOM: the note at the aim (the lift point must be on the cells too)
        if (s_zoom && !on_names && s_aim_on && !s_aim_used && grid_cell(ev->x, ev->y, &step, &row)) {
            aim_at(ev->x, ev->y);
            if (s_aim_on) {
                grid_tap(s_aim_step, s_aim_row);
            }
        }
        s_aim_on = false;
        break;
    case IN_TAP:
        // ALL: a tap opens ZOOM round the cell (no note: the cells of ALL are too small for a thumb)
        if (!s_zoom && s_drag == DRAG_NONE && grid_cell(ev->x, ev->y, &step, &row)) {
            set_zoom(true, step, row);
            sfx_play(SFX_TICK);
        }
        break;
    case IN_LONG:
        // a still finger on a drum hit (ZOOM): the accent; nothing more for this touch
        if (s_zoom && drums && !on_names && s_aim_on) {
            st_pattern_t *p = edit_pat(s_track);
            uint32_t bit = 1u << s_aim_row;
            if (p->on[s_aim_step] & bit) {
                p->tie[s_aim_step] ^= bit;
                studio_preview(s_track, s_aim_row);
                sfx_play(SFX_TICK);
                s_aim_used = true;
            }
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- input: sound page

#if ST_WIDE
// sliders at the right of the sound page: id 0..3
#define SL_X 450
#define SL_W 184
#define SL_Y 38
#define SL_H 33

static void slider_set(int id, int x)
{
    st_track_t *tr = &g_song->track[s_track];
    int v = (x - SL_X - 4) * 100 / (SL_W - 8);
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    switch (id) {
    case 0:
        tr->vol = (uint8_t)v;
        break;
    case 1:
        if (tr->type == TT_DRUMS || tr->type == TT_VOICE) {
            tr->tune = (int8_t)(v * 24 / 100 - 12);
        } else {
            tr->tone = (uint8_t)v;
        }
        break;
    case 2:
        if (tr->type != TT_DRUMS && tr->type != TT_VOICE) {
            tr->gate = (uint8_t)(v < 10 ? 10 : v);
        }
        break;
    default:
        break;
    }
}

static void sound_input(const input_event_t *ev)
{
    st_track_t *tr = &g_song->track[s_track];
    int x = ev->x, y = ev->y;
    if (ev->kind == IN_DOWN) {
        s_drag_id = -1;
        if (x >= SL_X && y >= SL_Y && y < SL_Y + 3 * SL_H) {
            s_drag_id = (y - SL_Y) / SL_H;
            s_drag = DRAG_SLIDER;
            slider_set(s_drag_id, x);
        }
        return;
    }
    if (ev->kind == IN_MOVE && s_drag_id >= 0) {
        slider_set(s_drag_id, x);
        return;
    }
    if (ev->kind == IN_UP && s_drag_id >= 0) {
        if (tr->type != TT_DRUMS) {
            studio_preview(s_track, studio_row_home(s_track, s_row0[s_track]) ? s_row0[s_track] : 0);
        }
        s_drag_id = -1;
        return;
    }
    if (ev->kind != IN_TAP) {
        return;
    }
    // the last row of the right side: octave / colour steppers
    if (x >= SL_X && y >= SL_Y + 3 * SL_H) {
        if (tr->type == TT_SYNTH || tr->type == TT_CHORDS) {
            if (x < SL_X + 60) {
                if (tr->octave > 1) {
                    tr->octave--;
                }
            } else if (x < SL_X + 120) {
                if (tr->octave < 6) {
                    tr->octave++;
                }
            } else if (tr->type == TT_CHORDS) {
                tr->color = (uint8_t)((tr->color + 1) % 4);
            }
            studio_preview(s_track, 0);
        }
        return;
    }
    if (x < LIST_W || x >= SL_X - 4) {
        return;
    }
    if (tr->type == TT_DRUMS) {
        // kits in the upper part, drum pads below
        if (y < 70) {
            int k = (x - 94) / 70;
            if (k >= 0 && k < KIT_COUNT) {
                tr->instr = (uint8_t)k;
                drum_play(k, DK_KICK, 110, tr->tune);
                drum_play(k, DK_CHAT, 80, tr->tune);
            }
        } else {
            int c = (x - 94) / 58, r = (y - 72) / 50;
            int d = r * 6 + c;
            if (c >= 0 && c < 6 && r >= 0 && r < 2 && d < DK_COUNT) {
                studio_preview(s_track, d);
            }
        }
        return;
    }
    if (tr->type == TT_VOICE) {
        int slot = (x - 94) / 88;
        if (slot >= 0 && slot < ST_SLOTS) {
            studio_preview(s_track, slot + (y > 106 ? 4 : 0));
        }
        return;
    }
    int col = (x - 94) / 59, r = (y - 38) / 44;  // 3 rows of 6 (57 x 42 px: 7.6 x 5.6 mm)
    int i = r * 6 + col;
    if (col >= 0 && col < 6 && r >= 0 && r < 3 && i < ST_INSTRS) {
        tr->instr = (uint8_t)i;
        studio_preview(s_track, s_row0[s_track] + 2 < studio_rows(s_track) ? s_row0[s_track] + 2 : 0);
    }
}

#else
// the controls under the instruments: sliders 0..2 and the octave row (3)
#define SB_W 136
#define SB_H 38
static const int16_t SB_X[4] = {44, 182, 44, 182};
static const int16_t SB_Y[4] = {160, 160, 200, 200};

static void slider_set(int id, int x)
{
    st_track_t *tr = &g_song->track[s_track];
    int v = (x - SB_X[id] - 6) * 100 / (SB_W - 12);
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    switch (id) {
    case 0:
        tr->vol = (uint8_t)v;
        break;
    case 1:
        if (tr->type == TT_DRUMS || tr->type == TT_VOICE) {
            tr->tune = (int8_t)(v * 24 / 100 - 12);
        } else {
            tr->tone = (uint8_t)v;
        }
        break;
    case 2:
        if (tr->type != TT_DRUMS && tr->type != TT_VOICE) {
            tr->gate = (uint8_t)(v < 10 ? 10 : v);
        }
        break;
    default:
        break;
    }
}

static int slider_at(int x, int y)
{
    for (int i = 0; i < 3; i++) {
        if (x >= SB_X[i] && x < SB_X[i] + SB_W && y >= SB_Y[i] && y < SB_Y[i] + SB_H) {
            return i;
        }
    }
    return -1;
}

static void sound_input(const input_event_t *ev)
{
    st_track_t *tr = &g_song->track[s_track];
    int x = ev->x, y = ev->y;
    if (ev->kind == IN_DOWN) {
        s_drag_id = slider_at(x, y);
        if (s_drag_id >= 0) {
            s_drag = DRAG_SLIDER;
            slider_set(s_drag_id, x);
        }
        return;
    }
    if (ev->kind == IN_MOVE && s_drag_id >= 0) {
        slider_set(s_drag_id, x);
        return;
    }
    if (ev->kind == IN_UP && s_drag_id >= 0) {
        if (tr->type != TT_DRUMS) {
            studio_preview(s_track, studio_row_home(s_track, s_row0[s_track]) ? s_row0[s_track] : 0);
        }
        s_drag_id = -1;
        return;
    }
    if (ev->kind != IN_TAP) {
        return;
    }
    // the octave row: OCT -, OCT +, chord colour
    if (x >= SB_X[3] && y >= SB_Y[3] && y < SB_Y[3] + SB_H) {
        if (tr->type == TT_SYNTH || tr->type == TT_CHORDS) {
            if (x < SB_X[3] + 46) {
                if (tr->octave > 1) {
                    tr->octave--;
                }
            } else if (x < SB_X[3] + 92) {
                if (tr->octave < 6) {
                    tr->octave++;
                }
            } else if (tr->type == TT_CHORDS) {
                tr->color = (uint8_t)((tr->color + 1) % 4);
            }
            studio_preview(s_track, 0);
        }
        return;
    }
    if (x < 44 || y < 40 || y >= 158) {
        return;
    }
    if (tr->type == TT_DRUMS) {
        // kits in the upper part, drum pads below
        if (y < 70) {
            int k = (x - 44) / 55;
            if (k < KIT_COUNT) {
                tr->instr = (uint8_t)k;
                drum_play(k, DK_KICK, 110, tr->tune);
                drum_play(k, DK_CHAT, 80, tr->tune);
            }
        } else {
            int c = (x - 44) / 46, r = (y - 72) / 42;
            int d = r * 6 + c;
            if (y >= 72 && c < 6 && r < 2 && d < DK_COUNT) {
                studio_preview(s_track, d);
            }
        }
        return;
    }
    if (tr->type == TT_VOICE) {
        int slot = (x - 44) / 69;
        if (slot < ST_SLOTS) {
            studio_preview(s_track, slot + (y >= 100 ? 4 : 0));
        }
        return;
    }
    int col = (x - 44) / 69, r = (y - 40) / 29;
    int i = r * 4 + col;
    if (col < 4 && r < 4 && i < ST_INSTRS) {
        tr->instr = (uint8_t)i;
        studio_preview(s_track, s_row0[s_track] + 2 < studio_rows(s_track) ? s_row0[s_track] + 2 : 0);
    }
}

#endif

// ---------------------------------------------------------------- input: mixer

#if ST_WIDE
#define STRIP_W 90
#define FADER_Y 52
#define FADER_H 78
#define MB_Y    138  // the mute and solo buttons: 32 px high (they were 20)

static void mix_set(int strip, int y)
{
    int v = (FADER_Y + FADER_H - y) * 100 / FADER_H;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (strip < ST_TRACKS) {
        g_song->track[strip].vol = (uint8_t)v;
    } else {
        g_song->master = (uint8_t)v;
    }
}

static void mix_input(const input_event_t *ev)
{
    int strip = ev->x < 0 ? 0 : ev->x / STRIP_W;  // a touch left of the screen edge: the first strip
    if (strip > ST_TRACKS) {
        strip = ST_TRACKS;
    }
    if (ev->kind == IN_DOWN) {
        s_drag_id = -1;
        if (ev->y >= FADER_Y - 6 && ev->y < FADER_Y + FADER_H + 6 && ev->x % STRIP_W < 60) {
            s_drag_id = strip;
            s_drag = DRAG_FADER;
            mix_set(strip, ev->y);
        }
    } else if (ev->kind == IN_MOVE && s_drag_id >= 0) {
        mix_set(s_drag_id, ev->y);
    } else if (ev->kind == IN_UP) {
        s_drag_id = -1;
    } else if (ev->kind == IN_TAP && ev->y >= MB_Y - 2) {
        if (strip < ST_TRACKS) {
            st_track_t *tr = &g_song->track[strip];
            if (ev->x % STRIP_W < STRIP_W / 2) {
                tr->mute = !tr->mute;
            } else {
                tr->solo = !tr->solo;
            }
            sfx_play(SFX_TICK);
        } else {
            // master strip: swing - / +
            int sw = g_song->swing + (ev->x % STRIP_W < STRIP_W / 2 ? -2 : 2);
            g_song->swing = (uint8_t)(sw < 50 ? 50 : sw > 75 ? 75 : sw);
        }
    }
}

#else
#define STRIP_W 45
#define FADER_Y 64
#define FADER_H 90
#define MS_Y    166  // the M and S buttons (master: swing - and +): 43 x 36 px
#define MS_H    36

static void mix_set(int strip, int y)
{
    int v = (FADER_Y + FADER_H - y) * 100 / FADER_H;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (strip < ST_TRACKS) {
        g_song->track[strip].vol = (uint8_t)v;
    } else {
        g_song->master = (uint8_t)v;
    }
}

static void mix_input(const input_event_t *ev)
{
    int strip = ev->x < 0 ? 0 : ev->x / STRIP_W;  // a touch left of the screen edge: the first strip
    if (strip > ST_TRACKS) {
        strip = ST_TRACKS;
    }
    if (ev->kind == IN_DOWN) {
        s_drag_id = -1;
        // all the width of a strip moves its fader
        if (ev->y >= FADER_Y - 10 && ev->y < FADER_Y + FADER_H + 10) {
            s_drag_id = strip;
            s_drag = DRAG_FADER;
            mix_set(strip, ev->y);
        }
    } else if (ev->kind == IN_MOVE && s_drag_id >= 0) {
        mix_set(s_drag_id, ev->y);
    } else if (ev->kind == IN_UP) {
        s_drag_id = -1;
    } else if (ev->kind == IN_TAP && ev->y >= MS_Y) {
        bool second = ev->y >= MS_Y + MS_H + 2;
        if (strip < ST_TRACKS) {
            st_track_t *tr = &g_song->track[strip];
            if (!second) {
                tr->mute = !tr->mute;
            } else {
                tr->solo = !tr->solo;
            }
            sfx_play(SFX_TICK);
        } else {
            // master strip: swing - / +
            int sw = g_song->swing + (second ? 2 : -2);
            g_song->swing = (uint8_t)(sw < 50 ? 50 : sw > 75 ? 75 : sw);
        }
    }
}

#endif

// ---------------------------------------------------------------- input: song page

static void tap_tempo(int64_t now)
{
    if (s_ntaps > 0 && now - s_taps[s_ntaps - 1] > 2000) {
        s_ntaps = 0;
    }
    if (s_ntaps == 4) {
        memmove(s_taps, s_taps + 1, 3 * sizeof(s_taps[0]));
        s_ntaps = 3;
    }
    s_taps[s_ntaps++] = now;
    if (s_ntaps >= 2) {
        int64_t span = s_taps[s_ntaps - 1] - s_taps[0];
        int bpm = (int)(60000 * (s_ntaps - 1) / (span > 0 ? span : 1));
        g_song->bpm = (uint8_t)(bpm < 50 ? 50 : bpm > 200 ? 200 : bpm);
    }
}

// THE THUMB (round 3): no long press here. A tap on a pattern edits it (or puts it into the selected part). COPY is a
// mode: COPY, then the pattern to write over, then the same pattern again within 2.5 s (TAP AGAIN). A part of the
// chain: a tap selects it; END (in place of COPY while a part is selected) ends the song there.

#if ST_WIDE
#define PAT_Y   38  // patterns A..H: 8 x 80 px, 40 high
#define PAT_H   40
#define CHAIN_Y 82  // the 16 parts: 16 x 40 px, 42 high (zones 40 x 46: 5.3 x 6.1 mm)
#define CHAIN_H 42
#define OPT_Y   128  // the options: one row of 44 px
#define OPT_H   44
// the options (x, w): MODE, -5, the tempo (no action), +5, TAP, STEPS, SWING, KEY -, KEY +, the scale, COPY / END
enum {
    OP_MODE,
    OP_BPM_DN,
    OP_BPM,
    OP_BPM_UP,
    OP_TAP,
    OP_STEPS,
    OP_SWING,
    OP_KEY_DN,
    OP_KEY_UP,
    OP_SCALE,
    OP_COPY,
    OP_N
};
static const int16_t OPT_X[OP_N] = {0, 82, 124, 178, 220, 272, 338, 410, 454, 498, 578};
static const int16_t OPT_W[OP_N] = {80, 40, 52, 40, 50, 64, 70, 42, 42, 78, 62};
#else
#define PAT_Y       40  // patterns A..H: 2 rows of 4 (66 x 46 zones: AMOLED 7.3 x 5.1 mm)
#define PAT_H       42
#define PAT_W       66
#define ROW_STEP    46
#define CHAIN_ROW_Y 134  // 8 parts of the chain at a time: 2 rows of 4 (PAGE: 1-8 / 9-16)
#define CHAIN_H     42
#define SIDE_X      266  // the right column: COPY / END, OPTIONS, PAGE
#define OPT_Y       40   // the OPTIONS view: 3 rows of 46 px
#define OPT_H       46
enum {
    OP_MODE,
    OP_BPM_DN,
    OP_BPM,
    OP_BPM_UP,
    OP_BACK,
    OP_TAP,
    OP_STEPS,
    OP_SWING,
    OP_KEY_DN,
    OP_KEY_UP,
    OP_SCALE,
    OP_N
};
static const int16_t OPT_X[OP_N] = {0, 108, 160, 216, 268, 0, 108, 216, 0, 108, 216};
static const int16_t OPT_W[OP_N] = {104, 48, 52, 48, 52, 104, 104, 104, 104, 104, 104};
static const int8_t OPT_R[OP_N] = {0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2};
#endif

static int64_t s_copy_until;  // COPY: the target waits for its second tap until this time
static int s_copy_to = -1;

// a pattern: edit it, put it into the selected part, or (COPY) write the edited pattern over it
static void song_pattern(int p, int64_t now)
{
    if (s_copy) {
        if (p == g_st.edit) {
            message("TAP ANOTHER PATTERN (THE COPY GOES THERE)", now);
            return;
        }
        if (s_copy_to == p && now < s_copy_until) {
            studio_copy_pattern(g_st.edit, p);
            char m[40];
            snprintf(m, sizeof(m), "PATTERN %c COPIED TO %c", 'A' + g_st.edit, 'A' + p);
            message(m, now);
            sfx_play(SFX_POWERUP);
            s_copy = false;
            s_copy_to = -1;
            return;
        }
        s_copy_to = p;
        s_copy_until = now + 2500;
        char m[48];
        snprintf(m, sizeof(m), "TAP %c AGAIN: %c GOES OVER %c", 'A' + p, 'A' + g_st.edit, 'A' + p);
        message(m, now);
        sfx_play(SFX_TICK);
        return;
    }
    if (s_chain_sel >= 0) {
        g_song->chain[s_chain_sel] = (int8_t)p;
        s_chain_sel = s_chain_sel + 1 < ST_CHAIN ? s_chain_sel + 1 : -1;
#if !ST_WIDE
        if (s_chain_sel >= 0) {
            s_chain_pg = s_chain_sel / 8;
        }
#endif
        studio_preview(0, DK_RIM);
    } else {
        g_st.edit = (int8_t)p;
        sfx_play(SFX_TICK);
    }
}

// COPY (no part selected) or END (a part selected)
static void song_copy_end(int64_t now)
{
    if (s_chain_sel >= 0) {
        g_song->chain[s_chain_sel] = -1;
        s_chain_sel = -1;
        sfx_play(SFX_CUT);
        return;
    }
    s_copy = !s_copy;
    s_copy_to = -1;
    if (s_copy) {
        char m[48];
        snprintf(m, sizeof(m), "COPY %c: TAP THE PATTERN TO WRITE OVER", 'A' + g_st.edit);
        message(m, now);
    }
    sfx_play(SFX_TICK);
}

static void song_part(int i, int64_t now)
{
    if (i < 0 || i >= ST_CHAIN) {
        return;
    }
    s_copy = false;
    s_chain_sel = s_chain_sel == i ? -1 : i;
#if ST_WIDE
    if (s_chain_sel >= 0) {
        message("TAP A PATTERN FOR THIS PART (END: THE SONG ENDS HERE)", now);
    }
#endif
    sfx_play(SFX_TICK);
}

// the options (both layouts)
static void song_option(int o, int64_t now)
{
    switch (o) {
    case OP_MODE:
        g_song->song_mode ^= 1;
        break;
    case OP_BPM_DN:
        g_song->bpm = (uint8_t)(g_song->bpm > 55 ? g_song->bpm - 5 : 50);
        break;
    case OP_BPM_UP:
        g_song->bpm = (uint8_t)(g_song->bpm < 195 ? g_song->bpm + 5 : 200);
        break;
    case OP_TAP:
        tap_tempo(now);
        studio_preview(0, DK_RIM);
        break;
    case OP_STEPS:
        g_song->len = g_song->len == 32 ? 16 : 32;
        if (s_stpage >= STEP_PAGES(g_song->len)) {
            s_stpage = 0;
        }
        break;
    case OP_SWING:
        g_song->swing = (uint8_t)(g_song->swing >= 74 ? 50 : g_song->swing + 4);
        break;
    case OP_KEY_DN:
        g_song->key = (uint8_t)((g_song->key + 11) % 12);
        studio_preview(2, 0);
        break;
    case OP_KEY_UP:
        g_song->key = (uint8_t)((g_song->key + 1) % 12);
        studio_preview(2, 0);
        break;
    case OP_SCALE:
        g_song->scale = (uint8_t)((g_song->scale + 1) % SC_COUNT);
        studio_preview(2, 0);
        break;
#if ST_WIDE
    case OP_COPY:
        song_copy_end(now);
        return;
#else
    case OP_BACK:
        s_song_opts = false;
        break;
#endif
    default:
        return;  // (the tempo number: nothing)
    }
    sfx_play(SFX_TICK);
}

#if ST_WIDE
static void song_input(const input_event_t *ev)
{
    int x = ev->x, y = ev->y;
    if (ev->kind != IN_TAP) {
        return;
    }
    if (y >= PAT_Y - 2 && y < CHAIN_Y - 2) {
        int p = x / 80;
        if (p < ST_PATTERNS) {
            song_pattern(p, ev->t_ms);
        }
        return;
    }
    if (y >= CHAIN_Y - 2 && y < OPT_Y - 2) {
        song_part(x / 40, ev->t_ms);
        return;
    }
    if (y < OPT_Y - 2) {
        return;
    }
    for (int o = 0; o < OP_N; o++) {
        if (x >= OPT_X[o] - 1 && x < OPT_X[o] + OPT_W[o] + 1) {
            song_option(o, ev->t_ms);
            return;
        }
    }
}

#else
static void song_input(const input_event_t *ev)
{
    int x = ev->x, y = ev->y;
    if (ev->kind != IN_TAP) {
        return;
    }
    if (s_song_opts) {
        int r = (y - OPT_Y + 2) / (OPT_H + 4);
        if (y < OPT_Y - 2 || r > 2) {
            return;
        }
        for (int o = 0; o < OP_N; o++) {
            if (OPT_R[o] == r && x >= OPT_X[o] - 2 && x < OPT_X[o] + OPT_W[o] + 2) {
                song_option(o, ev->t_ms);
                return;
            }
        }
        return;
    }
    if (x >= SIDE_X - 1) {
        // the right column: COPY / END, OPTIONS; PAGE (the parts 1-8 or 9-16)
        if (y < PAT_Y + ROW_STEP - 2) {
            song_copy_end(ev->t_ms);
        } else if (y < CHAIN_ROW_Y - 3) {
            s_song_opts = true;
            s_copy = false;
            s_chain_sel = -1;
            sfx_play(SFX_TICK);
        } else {
            s_chain_pg ^= 1;
            sfx_play(SFX_TICK);
        }
        return;
    }
    int c = x / PAT_W;
    if (c > 3) {
        c = 3;
    }
    if (y >= PAT_Y - 2 && y < CHAIN_ROW_Y - 3) {
        int r = (y - PAT_Y + 2) / ROW_STEP;
        song_pattern((r > 1 ? 1 : r) * 4 + c, ev->t_ms);
        return;
    }
    if (y >= CHAIN_ROW_Y - 3 && y < CHAIN_ROW_Y + 2 * ROW_STEP) {
        int r = (y - CHAIN_ROW_Y + 3) / ROW_STEP;
        song_part(s_chain_pg * 8 + (r > 1 ? 1 : r) * 4 + c, ev->t_ms);
    }
}

#endif

// ---------------------------------------------------------------- input: voice page

#if ST_WIDE
#define SLOT_W 156

static void voice_input(const input_event_t *ev)
{
    if (ev->kind != IN_TAP) {
        return;
    }
    int slot = (ev->x - 4) / SLOT_W;
    if (slot < 0 || slot >= ST_SLOTS) {
        return;
    }
    int y = ev->y;
    if (y >= 112 && y < 148) {
        bool rec_btn = (ev->x - 4) % SLOT_W < SLOT_W / 2;
        if (rec_btn) {
            if (studio_recording()) {
                studio_rec_stop();
                if (!g_samples[slot].len) {
                    message("TOO QUIET: TRY AGAIN, NEARER", ev->t_ms);
                }
            } else if (!studio_rec_start(slot)) {
                message("NO MICROPHONE", ev->t_ms);
            }
        } else {
            studio_preview(ST_TRACKS - 1, slot);
        }
    } else if (y >= 150) {
        st_track_t *tr = &g_song->track[ST_TRACKS - 1];
        if (ev->x < 320) {
            if (tr->tune > -12) {
                tr->tune--;
            }
        } else if (tr->tune < 12) {
            tr->tune++;
        }
        studio_preview(ST_TRACKS - 1, 4);
    }
}

#else
#define SLOT_W  159  // 4 slots in 2 rows of 2
#define SLOT_H  80
#define VOICE_Y 40
#define REC_Y   48   // the REC and PLAY buttons, from the top of a slot
#define ALT_Y   202  // ALT PITCH - and +

static void voice_input(const input_event_t *ev)
{
    if (ev->kind != IN_TAP) {
        return;
    }
    int x = ev->x, y = ev->y;
    if (y >= ALT_Y) {
        st_track_t *tr = &g_song->track[ST_TRACKS - 1];
        if (x < SCR_W / 2) {
            if (tr->tune > -12) {
                tr->tune--;
            }
        } else if (tr->tune < 12) {
            tr->tune++;
        }
        studio_preview(ST_TRACKS - 1, 4);
        return;
    }
    if (y < VOICE_Y || y >= VOICE_Y + 2 * SLOT_H) {
        return;
    }
    int col = x / SLOT_W;
    if (col > 1) {
        col = 1;
    }
    int slot = (y - VOICE_Y) / SLOT_H * 2 + col;
    int ly = (y - VOICE_Y) % SLOT_H;
    if (ly < REC_Y || ly >= REC_Y + 28) {
        return;
    }
    bool rec_btn = x - col * SLOT_W < SLOT_W / 2;
    if (rec_btn) {
        if (studio_recording()) {
            studio_rec_stop();
            if (!g_samples[slot].len) {
                message("TOO QUIET: TRY AGAIN, NEARER", ev->t_ms);
            }
        } else if (!studio_rec_start(slot)) {
            message("NO MICROPHONE", ev->t_ms);
        }
    } else {
        studio_preview(ST_TRACKS - 1, slot);
    }
}

#endif

// ---------------------------------------------------------------- input: file page

// SAVE TO (export.h): the first save or export with a card in asks CARD / BOARD; the answer does the waiting action.
static void save_song(int n, int64_t now)
{
    bool ok = studio_save(n);
    s_used[n] = s_used[n] || ok;
    message(ok ? "SAVED" : "COULD NOT SAVE", now);
    sfx_play(SFX_COIN);
}

static void place_done(int a)
{
    if (a < 0) {
        s_pend = PEND_NONE;
        return;
    }
    export_place_set(a == 1);
    s_pend_go = true;
}

static bool place_ask(int what)
{
    if (!export_place_ask()) {
        return false;
    }
    s_pend = what;
    sysui_ask("SAVE YOUR SONGS TO?", "THE SD CARD OR THE BOARD (THE PANEL CAN CHANGE IT)", "CARD", "BOARD", 30,
              place_done);
    sfx_play(SFX_TICK);
    return true;
}

static void place_run(int64_t now)
{
    if (!s_pend_go) {
        return;
    }
    s_pend_go = false;
    int w = s_pend;
    s_pend = PEND_NONE;
    if (w == PEND_EXPORT && s_exp != EXP_RUN && s_exp != EXP_SAVE) {
        export_start(now);
    } else if (w > PEND_SAVE && w - PEND_SAVE <= ST_FILES) {
        save_song(w - PEND_SAVE, now);
    }
}

// the panel: SAVE TO (the store key sv_place of export.h; a choice here is an answer too)
static const char *const PLACE_VALS[] = {"CARD", "כרטיס", "BOARD", "לוח"};
static const pitem_t ITEMS[] = {
        {PI_PICK, 0, 2, 0, {"SAVE TO", "שמירה אל"}, PLACE_VALS, "sv_place"},
};
static void item_set(int id, int v)
{
    (void)id;
    export_place_set(v == 0);
}
static const pitems_t PANEL = {ITEMS, 1, NULL, NULL, item_set, NULL, NULL};

// NOW PLAYING of the drawer (tfn/media.h): the song, or the pattern that loops
static void media_now(media_now_t *m)
{
    snprintf(m->player, sizeof m->player, "STUDIO");
    if (!g_song) {
        return;
    }
    if (g_song->song_mode) {
        snprintf(m->title, sizeof m->title, "THE SONG");
    } else {
        snprintf(m->title, sizeof m->title, "PATTERN %c", 'A' + g_st.edit);
    }
    m->state = g_st.playing ? MEDIA_PLAYING : MEDIA_PAUSED;
}
static void media_key(int cmd)
{
    if (cmd == MEDIA_NEXT || cmd == MEDIA_PREV) {
        g_st.edit = (int8_t)((g_st.edit + (cmd == MEDIA_NEXT ? 1 : ST_PATTERNS - 1)) % ST_PATTERNS);
        return;
    }
    if (s_exp == EXP_RUN) {
        export_cancel();
    }
    g_st.playing = cmd == MEDIA_PLAY || (cmd == MEDIA_TOGGLE && !g_st.playing);
}
static const media_local_t MEDIA = {media_now, media_key};

static bool confirm(int id, int64_t now, const char *ask)
{
    if (s_confirm == id && now < s_confirm_until) {
        s_confirm = -1;
        return true;
    }
    s_confirm = id;
    s_confirm_until = now + 2500;
    message(ask, now);
    return false;
}

static bool is_midi_name(const char *n)
{
    size_t l = strlen(n);
    if (n[0] == '.' || l < 5 || l >= MF_NAME) {
        return false;
    }
    if (l > 5 && !strcasecmp(n + l - 5, ".midi")) {
        return true;
    }
    return !strcasecmp(n + l - 4, ".mid");
}

static int cmp_name(const void *a, const void *b)
{
    return strcasecmp((const char *)a, (const char *)b);
}

static void mf_scan(void)
{
    s_nmf = 0;
    DIR *d = opendir(STORAGE_MIDI);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL && s_nmf < MF_MAX) {
            if (is_midi_name(e->d_name)) {
                snprintf(s_mf[s_nmf++], MF_NAME, "%s", e->d_name);
            }
        }
        closedir(d);
    }
    qsort(s_mf, s_nmf, MF_NAME, cmp_name);
    ks_init(&s_mf_ks, MF_VIS_H, 0);  // (studio_update sets the length of the list)
    s_mf_scroll = 0;
    s_mf_on = false;
}

static float mf_max_scroll(void)
{
    int rows = (s_nmf + MF_COLS - 1) / MF_COLS;
    float m = (float)(rows * MF_RH - MF_VIS_H);
    return m > 0 ? m : 0;
}

// the first row of each track in view: the lowest note of the track
static void view_notes(void)
{
    for (int t = 0; t < ST_TRACKS; t++) {
        uint32_t any = 0;
        for (int p = 0; p < ST_PATTERNS; p++) {
            for (int st = 0; st < ST_STEPS; st++) {
                any |= g_song->pat[p][t].on[st];
            }
        }
        int r = 0;
        while (r < 31 && !(any & (1u << r))) {
            r++;
        }
        s_row0[t] = any ? r : 0;
        if (s_row0[t] > max_row0(t)) {
            s_row0[t] = max_row0(t);
        }
    }
}

static void mf_load(int i, int64_t now)
{
    char path[96], info[60];
    snprintf(path, sizeof(path), "%s/%s", STORAGE_MIDI, s_mf[i]);
    g_st.playing = false;
    if (studio_import_midi(path, info, sizeof(info))) {
        g_st.edit = 0;
        s_track = 0;
        s_stpage = 0;
        view_notes();
        s_song_hash = song_hash();
        s_mf_view = false;
        g_st.playing = true;  // it plays at once
        message(info, now);
        sfx_play(SFX_COIN);
    } else {
        char m[80];
        snprintf(m, sizeof(m), "CANNOT LOAD: %s", info);
        message(m, now);
    }
}

// the MIDI list: drag up or down to scroll, tap a file twice to load it, BACK to close
static void mf_input(const input_event_t *ev)
{
    int x = ev->x, y = ev->y;
    int64_t now = ev->t_ms;
#if ST_WIDE
    bool back = x < MF_X - 4;
#else
    bool back = y < MF_Y - 2 && x < 84;
#endif
    if (ev->kind == IN_DOWN) {
        s_mf_drag = false;
        // a touch on the list goes to the scroll (a touch that stops a glide gives no tap)
        s_mf_on = !back && y >= MF_Y;
        if (s_mf_on) {
            ks_down(&s_mf_ks, (float)y, now);
        }
    } else if (ev->kind == IN_MOVE) {
        if (s_mf_on && ks_move(&s_mf_ks, (float)y, now)) {
            s_mf_drag = true;
            input_tap_cancel();
        }
        if (s_mf_drag) {
            s_mf_scroll = ks_pos(&s_mf_ks);
        }
    } else if (ev->kind == IN_UP) {
        if (s_mf_on) {
            ks_up(&s_mf_ks, now);
        }
    } else if (ev->kind == IN_TAP && !s_mf_drag && (!s_mf_on || ks_tap_ok(&s_mf_ks))) {
        if (back) {
            s_mf_view = false;
            sfx_play(SFX_BACK);
            return;
        }
        if (y < MF_Y || x < MF_X) {
            return;
        }
        int row = (int)((y - MF_Y + s_mf_scroll) / MF_RH);
        int col = (x - MF_X) / MF_COL_W;
        if (col >= MF_COLS) {
            return;
        }
        int i = row * MF_COLS + col;
        if (i < 0 || i >= s_nmf) {
            return;
        }
        if (!confirm(100 + i, now, "TAP AGAIN TO LOAD (THE SONG NOW IS LOST)")) {
            sfx_play(SFX_TICK);
            return;
        }
        mf_load(i, now);
    }
}

#if ST_WIDE
static void file_input(const input_event_t *ev)
{
    if (s_mf_view) {
        mf_input(ev);
        return;
    }
    if (ev->kind != IN_TAP) {
        return;
    }
    int x = ev->x, y = ev->y;
    int64_t now = ev->t_ms;
    if (y >= 36 && y < 75) {
        int n = x / 160 + 1;
        if (n > ST_FILES) {
            return;
        }
        if (s_used[n] && !confirm(10 + n, now, "SONG IS USED: TAP AGAIN TO OVERWRITE")) {
            return;
        }
        if (place_ask(PEND_SAVE + n)) {
            return;  // (the first save: SAVE TO, then the save goes on)
        }
        save_song(n, now);
    } else if (y >= 75 && y < 114) {
        int n = x / 160 + 1;
        if (n > ST_FILES) {
            return;
        }
        if (!s_used[n]) {
            message("THIS SONG IS EMPTY", now);
            return;
        }
        if (!confirm(20 + n, now, "TAP AGAIN TO LOAD (THE SONG NOW IS LOST)")) {
            return;
        }
        g_st.playing = false;
        message(studio_load(n) ? "LOADED" : "COULD NOT LOAD", now);
    } else if (y >= 114) {
        if (x < 98) {
            if (!confirm(1, now, "TAP AGAIN FOR AN EMPTY SONG")) {
                return;
            }
            g_st.playing = false;
            studio_clear();
            g_st.edit = 0;
            message("NEW SONG", now);
        } else if (x < 196) {
            if (!confirm(2, now, "TAP AGAIN TO LOAD THE DEMO")) {
                return;
            }
            g_st.playing = false;
            studio_demo();
            g_st.edit = 0;
            message("DEMO LOADED", now);
        } else if (x < 294) {
            mf_scan();
            s_mf_view = true;
            sfx_play(SFX_TICK);
        } else if (x < 412) {
            if (s_exp == EXP_RUN) {
                export_cancel();
                message("EXPORT STOPPED", now);
            } else if (s_exp != EXP_SAVE && !place_ask(PEND_EXPORT)) {
                export_start(now);
            }
        }
    }
}

#else
static void file_input(const input_event_t *ev)
{
    if (s_mf_view) {
        mf_input(ev);
        return;
    }
    if (ev->kind != IN_TAP) {
        return;
    }
    int x = ev->x, y = ev->y;
    int64_t now = ev->t_ms;
    if (y >= 40 && y < 76) {
        int n = x / 80 + 1;
        if (n > ST_FILES) {
            return;
        }
        if (s_used[n] && !confirm(10 + n, now, "SONG IS USED: TAP AGAIN TO OVERWRITE")) {
            return;
        }
        if (place_ask(PEND_SAVE + n)) {
            return;  // (the first save: SAVE TO, then the save goes on)
        }
        save_song(n, now);
    } else if (y >= 80 && y < 116) {
        int n = x / 80 + 1;
        if (n > ST_FILES) {
            return;
        }
        if (!s_used[n]) {
            message("THIS SONG IS EMPTY", now);
            return;
        }
        if (!confirm(20 + n, now, "TAP AGAIN TO LOAD (THE SONG NOW IS LOST)")) {
            return;
        }
        g_st.playing = false;
        message(studio_load(n) ? "LOADED" : "COULD NOT LOAD", now);
    } else if (y >= 120 && y < 156) {
        if (x < 80) {
            if (!confirm(1, now, "TAP AGAIN FOR AN EMPTY SONG")) {
                return;
            }
            g_st.playing = false;
            studio_clear();
            g_st.edit = 0;
            message("NEW SONG", now);
        } else if (x < 159) {
            if (!confirm(2, now, "TAP AGAIN TO LOAD THE DEMO")) {
                return;
            }
            g_st.playing = false;
            studio_demo();
            g_st.edit = 0;
            message("DEMO LOADED", now);
        } else if (x < 238) {
            mf_scan();
            s_mf_view = true;
            sfx_play(SFX_TICK);
        } else {
            if (s_exp == EXP_RUN) {
                export_cancel();
                message("EXPORT STOPPED", now);
            } else if (s_exp != EXP_SAVE && !place_ask(PEND_EXPORT)) {
                export_start(now);
            }
        }
    }
}

#endif

// ---------------------------------------------------------------- input dispatch

static void studio_input(const input_event_t *ev)
{
    if (!g_song) {
        return;
    }
    int x = ev->x, y = ev->y;
    s_touch_ms = ev->t_ms;
    if (ev->kind == IN_DOWN) {
        s_down = true;
        s_x0 = x;
        s_y0 = y;
        s_drag = DRAG_NONE;
        s_press = y < TOP_H ? 100 + x / TAB_W : -1;
    }
    bool top = s_y0 < TOP_H;
    bool list = !top && s_x0 < LIST_W && (s_page == PG_GRID || s_page == PG_SOUND);
    if (top) {
        if (ev->kind == IN_TAP) {
            top_input(ev);
        }
    } else if (list) {
        list_input(ev);
    }
#if !ST_WIDE
    else if (s_pick && (s_page == PG_GRID || s_page == PG_SOUND)) {
        pick_input(ev);
    }
#endif
    else {
        switch (s_page) {
        case PG_GRID:
            grid_input(ev);
            break;
        case PG_SOUND:
            sound_input(ev);
            break;
        case PG_MIX:
            mix_input(ev);
            break;
        case PG_SONG:
            song_input(ev);
            break;
        case PG_VOICE:
            voice_input(ev);
            break;
        default:
            file_input(ev);
            break;
        }
    }
    if (ev->kind == IN_MOVE && s_drag == DRAG_NONE && (abs(x - s_x0) > DRAG_PX || abs(y - s_y0) > DRAG_PX)) {
        s_press = -1;
    }
    if (ev->kind == IN_UP) {
        s_down = false;
        s_drag = DRAG_NONE;
        s_press = -1;
    }
}

static void studio_update(int64_t now)
{
    if (!g_song) {
        return;
    }
    place_run(now);
    if (s_mf_view) {  // the MIDI list: the momentum scroll (libs/kscroll)
        ks_set_max(&s_mf_ks, mf_max_scroll());
        ks_update(&s_mf_ks, now);
        s_mf_scroll = ks_pos(&s_mf_ks);
    }
    float dt = (now - s_last) / 1000.0f;
    s_last = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    for (int t = 0; t < ST_TRACKS; t++) {
        if (g_st.hits[t] != s_seen_hits[t]) {
            s_seen_hits[t] = g_st.hits[t];
            s_meter[t] = 0.3f + 0.7f * g_song->track[t].vol / 100.0f;
        }
        s_meter[t] -= dt * 2.5f;
        if (s_meter[t] < 0) {
            s_meter[t] = 0;
        }
    }
    if (studio_recording() && (!audio_mic_recording() && studio_rec_seconds() > 0.1f)) {
        studio_rec_stop();  // the buffer is full
    }
    if (s_row0[s_track] > max_row0(s_track)) {
        s_row0[s_track] = max_row0(s_track);
    }
    // the whole MIDI file plays until the notes or the chain change
    if (studio_stream_on() && ++s_hash_frames >= 8) {
        s_hash_frames = 0;
        if (song_hash() != s_song_hash) {
            studio_stream_drop();
            message("EDITED: NOW THE PATTERNS PLAY", now);
        }
    }
    if (s_stpage >= STEP_PAGES(g_song->len)) {
        s_stpage = 0;  // a loaded song can be shorter
    }
    // SONG mode: the screen follows the part that plays (the pattern and its page of steps),
    // but not for 3 s after a touch, so that an edit is not pulled away
    if (g_st.playing && g_song->song_mode && g_st.pattern >= 0 && g_st.pattern < ST_PATTERNS &&
        now - s_touch_ms > 3000) {
        if (g_st.edit != g_st.pattern) {
            g_st.edit = g_st.pattern;
        }
        int pages = STEP_PAGES(g_song->len);
        if (s_page == PG_GRID && g_st.step >= 0 && pages > 0) {
            int pg = g_st.step / VIS_STEPS;
            s_stpage = pg < pages ? pg : pages - 1;
        }
    }
    export_update(now);
}

// ---------------------------------------------------------------- drawing

#if ST_WIDE
static void draw_top(int64_t now)
{
    gfx_fill_rect(0, 0, 640, TOP_H, rgb(18, 20, 40));
    for (int i = 0; i < PG_COUNT; i++) {
        bool on = s_page == i;
        bool hot = s_press == 100 + i;
        gfx_fill_rect(i * TAB_W + 1, 1, TAB_W - 2, TOP_H - 3, hot ? c_accent : on ? rgb(60, 70, 130) : c_panel);
        gfx_text_center_in(i * TAB_W, TAB_W, (TOP_H - 8) / 2, PAGE_NAMES[i], 1,
                           hot  ? rgb(0, 0, 0)
                           : on ? c_text
                                : c_dim);
    }
    // play / stop
    int px = PLAY_X, cy = TOP_H / 2 - 1;
    bool play = g_st.playing;
    gfx_fill_rect(px, 1, PLAY_END - 2 - px, TOP_H - 3, play ? rgb(40, 160, 80) : c_panel);
    if (play) {
        gfx_fill_rect(px + 18, cy - 6, 12, 12, c_text);
    } else {
        for (int j = 0; j < 14; j++) {
            int w = j < 7 ? j : 14 - j;
            gfx_fill_rect(px + 20, cy - 7 + j, w + 1, 1, c_text);
        }
    }
    // the edited pattern, then tempo
    char buf[24];
    snprintf(buf, sizeof(buf), "%c", 'A' + g_st.edit);
    gfx_fill_rect(PLAY_END, 1, PAT_END - 2 - PLAY_END, TOP_H - 3, c_panel);
    gfx_text(PLAY_END + 4, cy - 3, "PAT", 1, c_dim);
    gfx_text(PLAY_END + 24, cy - 7, buf, 2, c_accent);
    int bar = studio_stream_bar();
    if (bar > 0) {
        snprintf(buf, sizeof(buf), "BAR %d", bar);
        gfx_text(PAT_END + 2, cy - 9, buf, 1, c_accent);
        snprintf(buf, sizeof(buf), "OF %d", studio_stream_bars());
        gfx_text(PAT_END + 2, cy + 2, buf, 1, c_dim);
    } else {
        snprintf(buf, sizeof(buf), "%d", g_song->bpm);
        gfx_text(PAT_END + 2, cy - 7, buf, 2, c_text);
        gfx_text(PAT_END + 4 + gfx_text_width(buf, 2), cy, "BPM", 1, c_dim);
    }
    int len = g_song->len;
    if (s_page == PG_GRID) {
        // ZOOM / ALL and the step page; the play head: a line under them
        gfx_fill_rect(VIEW_X, 1, STEPS_X - 2 - VIEW_X, TOP_H - 6, c_panel);
        gfx_text_center_in(VIEW_X, STEPS_X - 2 - VIEW_X, cy - 3, s_zoom ? "ALL" : "ZOOM", 1, c_accent);
        gfx_fill_rect(STEPS_X, 1, 640 - STEPS_X, TOP_H - 6, STEP_PAGES(len) > 1 ? rgb(70, 60, 20) : c_panel);
        snprintf(buf, sizeof(buf), "%d-%d", s_stpage * VIS_STEPS + 1,
                 (s_stpage + 1) * VIS_STEPS > len ? len : (s_stpage + 1) * VIS_STEPS);
        gfx_text_center_in(STEPS_X, 640 - STEPS_X, cy - 3, buf, 1, STEP_PAGES(len) > 1 ? c_accent : c_dim);
        int w = (640 - VIEW_X) / len;
        for (int s = 0; s < len; s++) {
            bool on = g_st.step == s, seen = s / VIS_STEPS == s_stpage;
            gfx_fill_rect(VIEW_X + s * w, TOP_H - 4, w - 1, 3,
                          on     ? c_accent
                          : seen ? rgb(120, 130, 200)
                                 : rgb(46, 50, 84));
        }
        return;
    }
    // the play head: 16 or 32 steps
    int w = len == 32 ? 3 : 7;
    int x0 = 640 - len * (w + 1) - 2;
    for (int s = 0; s < len; s++) {
        bool on = g_st.step == s;
        gfx_fill_rect(x0 + s * (w + 1), cy - 4, w, 8,
                      on ? c_accent : (s % 4 == 0 ? rgb(80, 86, 130) : rgb(46, 50, 84)));
    }
}

#else
static void draw_top(int64_t now)
{
    gfx_fill_rect(0, 0, SCR_W, TOP_H, rgb(18, 20, 40));
    for (int i = 0; i < PG_COUNT; i++) {
        bool on = s_page == i;
        bool hot = s_press == 100 + i;
        gfx_fill_rect(i * TAB_W + 1, 1, TAB_W - 2, TAB_H - 2, hot ? c_accent : on ? rgb(60, 70, 130) : c_panel);
        gfx_text_center_in(i * TAB_W, TAB_W, (TAB_H - 7) / 2, PAGE_NAMES[i], 1,
                           hot  ? rgb(0, 0, 0)
                           : on ? c_text
                                : c_dim);
    }
    // play / stop
    int px = PLAY_X;
    bool play = g_st.playing;
    gfx_fill_rect(px + 1, 1, PLAY_END - px - 2, TAB_H - 2, play ? rgb(40, 160, 80) : c_panel);
    int cx = px + (PLAY_END - px) / 2, cy = TAB_H / 2;
    if (play) {
        gfx_fill_rect(cx - 6, cy - 6, 12, 12, c_text);
    } else {
        for (int j = 0; j < 15; j++) {
            int w = j < 7 ? j : 14 - j;
            gfx_fill_rect(cx - 4, cy - 7 + j, w + 1, 1, c_text);
        }
    }
    // the play head: all the steps in a line under the tabs; the steps of the grid page on the screen are brighter
    int len = g_song->len;
    int w = SCR_W / len;
    for (int s = 0; s < len; s++) {
        bool on = g_st.step == s;
        bool seen = s_page == PG_GRID && s / VIS_STEPS == s_stpage;
        uint16_t c = on ? c_accent : seen ? rgb(120, 130, 200) : (s % 4 == 0 ? rgb(80, 86, 130) : rgb(46, 50, 84));
        gfx_fill_rect(s * w, TAB_H, w - 1, TOP_H - TAB_H - 1, c);
    }
}

#endif

#if ST_WIDE
static void draw_list(int64_t now)
{
    for (int t = 0; t < ST_TRACKS; t++) {
        const st_track_t *tr = &g_song->track[t];
        int x = (t % 2) * TRACK_W, y = GRID_Y + (t / 2) * TRACK_H;
        bool sel = t == s_track;
        gfx_fill_rect(x, y, TRACK_W - 2, TRACK_H - 2, sel ? rgb(46, 52, 96) : c_panel);
        gfx_fill_rect(x, y, TRACK_W - 2, 3, track_color(t, tr->mute ? 70 : 230));
        gfx_text_center_in(x, TRACK_W - 2, y + 10, track_name(t), 1, tr->mute ? c_dim : c_text);
        if (tr->mute) {
            gfx_text(x + 4, y + 24, "M", 1, rgb(255, 90, 90));
        }
        if (tr->solo) {
            gfx_text(x + 14, y + 24, "S", 1, c_accent);
        }
        if (sel) {
            gfx_frame_rect(x, y, TRACK_W - 2, TRACK_H - 2, 1, c_accent);
        }
        int mw = (int)(s_meter[t] * (TRACK_W - 10));
        if (mw > 0) {
            gfx_fill_rect(x + 4, y + TRACK_H - 7, mw, 2, track_color(t, 255));
        }
    }
}

#else
// the left column (GRID: TRACK, PAT, VIEW, STEPS; SOUND: TRACK)
static void col_button(int i, const char *a, const char *b, uint16_t ca, bool hot)
{
    gfx_fill_rect(0, COL_Y[i], LIST_W, COL_H[i], hot ? rgb(60, 70, 130) : c_panel);
    gfx_text_center_in(0, LIST_W, COL_Y[i] + COL_H[i] / 2 - 9, a, 1, ca);
    gfx_text_center_in(0, LIST_W, COL_Y[i] + COL_H[i] / 2 + 3, b, 1, c_text);
}

static void draw_list(int64_t now)
{
    const st_track_t *tr = &g_song->track[s_track];
    char buf[32];
    gfx_fill_rect(0, GRID_Y, LIST_W, SCR_H - GRID_Y, c_bg);
    col_button(COL_TRACK, track_name(s_track), "TRACK", track_color(s_track, 240), s_pick);
    gfx_fill_rect(0, COL_Y[0], 3, COL_H[0], track_color(s_track, tr->mute ? 70 : 230));
    if (tr->mute) {
        gfx_text(LIST_W - 8, COL_Y[0] + 3, "M", 1, rgb(255, 90, 90));
    }
    int mw = (int)(s_meter[s_track] * (LIST_W - 8));
    if (mw > 0) {
        gfx_fill_rect(4, COL_Y[0] + COL_H[0] - 5, mw, 2, track_color(s_track, 255));
    }
    if (s_page != PG_GRID) {
        return;
    }
    snprintf(buf, sizeof(buf), "%c", 'A' + g_st.edit);
    gfx_fill_rect(0, COL_Y[COL_PAT], LIST_W, COL_H[COL_PAT], c_panel);
    gfx_text_center_in(0, LIST_W, COL_Y[COL_PAT] + 6, "PAT", 1, c_dim);
    gfx_text_center_in(0, LIST_W, COL_Y[COL_PAT] + 20, buf, 2, c_accent);
    col_button(COL_VIEW, s_zoom ? "ALL" : "ZOOM", s_zoom ? "VIEW" : "IN", c_accent, false);
    int len = g_song->len, pages = STEP_PAGES(len);
    snprintf(buf, sizeof(buf), "%d-%d", s_stpage * VIS_STEPS + 1,
             (s_stpage + 1) * VIS_STEPS > len ? len : (s_stpage + 1) * VIS_STEPS);
    col_button(COL_STEPS, "STEPS", buf, pages > 1 ? c_accent : c_dim, false);
}

// the track picker over the page (a tap on TRACK)
static void draw_pick(void)
{
    gfx_fill_rect(LIST_W + 2, GRID_Y, SCR_W - LIST_W - 2, SCR_H - GRID_Y, rgb(12, 13, 28));
    for (int t = 0; t < ST_TRACKS; t++) {
        const st_track_t *tr = &g_song->track[t];
        int x = PK_X + (t % 2) * (PK_W + 2), y = PK_Y + (t / 2) * (PK_H + 2);
        bool sel = t == s_track;
        gfx_fill_rect(x, y, PK_W, PK_H, sel ? rgb(46, 52, 96) : c_panel);
        gfx_fill_rect(x, y, 5, PK_H, track_color(t, tr->mute ? 70 : 230));
        gfx_text(x + 12, y + 12, track_name(t), 2, tr->mute ? c_dim : c_text);
        const char *sub = tr->type == TT_DRUMS   ? KIT_NAMES[tr->instr % KIT_COUNT]
                          : tr->type == TT_VOICE ? "MIC"
                                                 : ST_INSTR[tr->instr % ST_INSTRS].name;
        gfx_text(x + 12, y + 36, sub, 1, track_color(t, 190));
        if (tr->mute) {
            gfx_text(x + PK_W - 26, y + 36, "M", 1, rgb(255, 90, 90));
        }
        if (tr->solo) {
            gfx_text(x + PK_W - 14, y + 36, "S", 1, c_accent);
        }
        if (sel) {
            gfx_frame_rect(x, y, PK_W, PK_H, 2, c_accent);
        }
    }
    gfx_text_center_in(LIST_W, SCR_W - LIST_W, SCR_H - 12, "HOLD A TRACK: MUTE", 1, c_dim);
}

#endif

static void draw_grid(int64_t now)
{
    const st_track_t *tr = &g_song->track[s_track];
    const st_pattern_t *p = edit_pat(s_track);
    int rows = studio_rows(s_track);
    int len = g_song->len;
    bool drums = tr->type == TT_DRUMS;
    int play_col = (g_st.playing && g_st.pattern == g_st.edit && g_st.step >= 0 && g_st.step / VIS_STEPS == s_stpage)
                           ? g_st.step % VIS_STEPS
                           : -1;
    const bool aim = s_zoom && s_aim_on;
    char name[12];
    gfx_fill_rect(LABEL_X, GRID_Y, SCR_W - LABEL_X, SCR_H - GRID_Y, c_bg);
    for (int sr = 0; sr < VIS_ROWS; sr++) {
        int row = s_row0[s_track] + (VIS_ROWS - 1 - sr);
        int y = GRID_Y + sr * CELL_H;
        if (row >= rows) {
            continue;
        }
        bool home = studio_row_home(s_track, row);
        bool hit_now = g_st.playing && g_st.row_hit[s_track] == row && s_meter[s_track] > 0.5f;
        bool aim_row = aim && s_aim_row == row;
        studio_row_name(s_track, row, name, sizeof(name));
        gfx_fill_rect(LABEL_X, y, LABEL_W - 2, CELL_H - 1, aim_row ? c_accent : home ? rgb(40, 44, 78) : c_panel);
        gfx_text(LABEL_X + 2, y + (CELL_H - 7) / 2, name, 1,
                 aim_row   ? rgb(0, 0, 0)
                 : hit_now ? c_accent
                 : home    ? c_text
                           : c_dim);
        for (int c = 0; c < VIS_STEPS; c++) {
            int step = s_stpage * VIS_STEPS + c;
            int x = GRID_X + c * CELL_W;
            if (step >= len) {
                continue;
            }
            uint32_t bit = 1u << row;
            bool on = p->on[step] & bit;
            bool tie = !drums && (p->tie[step] & bit) && !on;
            uint16_t bg = (step % 4 == 0) ? rgb(30, 33, 60) : rgb(22, 25, 46);
            if (home) {
                bg = (step % 4 == 0) ? rgb(36, 40, 72) : rgb(28, 31, 58);
            }
            if (c == play_col) {
                bg = rgb(50, 54, 92);
            }
            gfx_fill_rect(x, y, CELL_W - 1, CELL_H - 1, bg);
            if (on || tie) {
                bool accent = drums && (p->tie[step] & bit);
                // a long note: the cells join; the start has a bright edge
                bool next_tie = !drums && step + 1 < len && (p->tie[step + 1] & bit) && !(p->on[step + 1] & bit);
                int w = next_tie ? CELL_W : CELL_W - 3;
                int v = c == play_col ? 255 : (accent ? 250 : 200);
                int iy = s_zoom ? 6 : 3;
                gfx_fill_rect(x + (tie ? 0 : 2), y + iy, w - (tie ? 0 : 2), CELL_H - 2 * iy - 1,
                              track_color(s_track, v));
                if (on) {
                    gfx_fill_rect(x + 2, y + iy, 3, CELL_H - 2 * iy - 1, rgb(255, 255, 255));
                }
                if (accent) {
                    gfx_fill_rect(x + CELL_W / 2 - 3, y + CELL_H / 2 - 3, 6, 6, rgb(255, 255, 255));
                }
            }
            if (s_zoom && sr == 0) {
                // the step numbers (ZOOM): small, at the top of the first row
                char sn[12];
                snprintf(sn, sizeof(sn), "%d", step + 1);
                gfx_text(x + CELL_W - 4 - gfx_text_width(sn, 1), y + 2, sn, 1, rgb(110, 116, 160));
            }
            if (aim && s_aim_step == step && s_aim_row == row) {
                gfx_frame_rect(x - 2, y - 2, CELL_W + 3, CELL_H + 3, 3, c_accent);
            }
        }
    }
    // scroll marks
    if (s_row0[s_track] < max_row0(s_track)) {
        gfx_text(LABEL_X + 26, GRID_Y + 1, "^", 1, c_accent);
    }
    if (s_row0[s_track] > 0) {
        gfx_text(LABEL_X + 26, GRID_Y + VIS_ROWS * CELL_H - 9, "v", 1, c_accent);
    }
    // the aim in words, where the thumb does not cover it (at the far side of the grid)
    if (aim) {
        char b[48];
        studio_row_name(s_track, s_aim_row, name, sizeof(name));
        bool has = edit_pat(s_track)->on[s_aim_step] & (1u << s_aim_row);
        snprintf(b, sizeof(b), "%s  STEP %d  %s", name, s_aim_step + 1, has ? "- OFF" : "+ ON");
        int w = gfx_text_width(b, 1) + 12;
        int left_half = GRID_X + (s_aim_step % VIS_STEPS) * CELL_W < (GRID_X + SCR_W) / 2;
        int bx = left_half ? SCR_W - w - 4 : GRID_X + 4;
        int by = (s_row0[s_track] + VIS_ROWS - 1 - s_aim_row) >= VIS_ROWS / 2 ? GRID_Y + 4 : SCR_H - 18;
        gfx_fill_rect(bx, by, w, 14, rgb(250, 215, 30));
        gfx_text(bx + 6, by + 4, b, 1, rgb(0, 0, 0));
    }
}

#if ST_WIDE
static void draw_bar(int x, int y, int w, const char *label, int v, int vmin, int vmax, const char *val, uint16_t col,
                     bool hot)
{
    gfx_fill_rect(x, y, w, SL_H - 4, hot ? rgb(50, 56, 100) : c_panel);
    gfx_text(x + 4, y + 3, label, 1, c_dim);
    gfx_text(x + w - 4 - gfx_text_width(val, 1), y + 3, val, 1, c_text);
    int bw = w - 8;
    gfx_fill_rect(x + 4, y + 16, bw, 10, rgb(16, 18, 34));
    int f = (v - vmin) * bw / (vmax - vmin);
    if (f > 0) {
        gfx_fill_rect(x + 4, y + 16, f, 10, col);
    }
}

static void draw_sound(int64_t now)
{
    st_track_t *tr = &g_song->track[s_track];
    gfx_fill_rect(LIST_W, GRID_Y, 640 - LIST_W, 172 - GRID_Y, c_bg);
    char buf[24];
    if (tr->type == TT_DRUMS) {
        for (int k = 0; k < KIT_COUNT; k++) {
            bool on = tr->instr == k;
            gfx_fill_rect(94 + k * 70, 38, 66, 30, on ? track_color(s_track, 220) : c_panel);
            gfx_text_center_in(94 + k * 70, 66, 49, KIT_NAMES[k], 1, on ? rgb(0, 0, 0) : c_text);
        }
        for (int d = 0; d < DK_COUNT; d++) {
            int c = d % 6, r = d / 6;
            int x = 94 + c * 58, y = 72 + r * 50;
            gfx_fill_rect(x, y, 54, 46, track_color(s_track, 90 + d * 12));
            gfx_text_center_in(x, 54, y + 20, DRUM_NAMES[d], 1, c_text);
        }
    } else if (tr->type == TT_VOICE) {
        gfx_text(94, 38, "TAP A SLOT TO HEAR IT (LOWER HALF: ALT PITCH)", 1, c_dim);
        for (int s = 0; s < ST_SLOTS; s++) {
            int x = 94 + s * 88;
            gfx_fill_rect(x, 48, 84, 122, c_panel);
            snprintf(buf, sizeof(buf), "%c", 'A' + s);
            gfx_text(x + 4, 52, buf, 2, track_color(s_track, 230));
            for (int i = 0; i < 38; i++) {
                int h = (int)(studio_sample_peak(s, i, 38) * 18);
                if (h) {
                    gfx_fill_rect(x + 4 + i * 2, 88 - h, 1, 2 * h, track_color(s_track, 200));
                }
            }
            gfx_fill_rect(x, 106, 84, 1, c_line);
            gfx_text(x + 4, 114, "ALT", 1, c_dim);
        }
    } else {
        for (int i = 0; i < ST_INSTRS; i++) {
            int c = i % 6, r = i / 6;
            int x = 94 + c * 59, y = 38 + r * 44;
            bool on = tr->instr == i;
            uint16_t cat = hsv(ST_INSTR[i].cat * 70 + 20, 150, on ? 240 : 110);
            gfx_fill_rect(x, y, 57, 42, on ? cat : c_panel);
            gfx_fill_rect(x, y, 4, 42, cat);
            gfx_text_center_in(x + 4, 53, y + 17, ST_INSTR[i].name, 1, on ? rgb(0, 0, 0) : c_text);
        }
    }
    // the sliders
    bool drumish = tr->type == TT_DRUMS || tr->type == TT_VOICE;
    snprintf(buf, sizeof(buf), "%d", tr->vol);
    draw_bar(SL_X, SL_Y, SL_W, "VOLUME", tr->vol, 0, 100, buf, track_color(s_track, 220), s_drag_id == 0);
    if (drumish) {
        snprintf(buf, sizeof(buf), "%+d", tr->tune);
        draw_bar(SL_X, SL_Y + SL_H, SL_W, tr->type == TT_DRUMS ? "TUNE" : "ALT PITCH", tr->tune, -12, 12, buf,
                 rgb(90, 200, 255), s_drag_id == 1);
    } else {
        snprintf(buf, sizeof(buf), "%d", tr->tone);
        draw_bar(SL_X, SL_Y + SL_H, SL_W, "TONE", tr->tone, 0, 100, buf, rgb(90, 200, 255), s_drag_id == 1);
        snprintf(buf, sizeof(buf), "%d%%", tr->gate);
        draw_bar(SL_X, SL_Y + 2 * SL_H, SL_W, "NOTE LENGTH", tr->gate, 0, 100, buf, rgb(120, 230, 140), s_drag_id == 2);
        int y = SL_Y + 3 * SL_H;
        gfx_fill_rect(SL_X, y, 56, SL_H - 4, c_panel);
        gfx_text_center_in(SL_X, 56, y + 11, "OCT -", 1, c_text);
        gfx_fill_rect(SL_X + 60, y, 56, SL_H - 4, c_panel);
        gfx_text_center_in(SL_X + 60, 56, y + 11, "OCT +", 1, c_text);
        if (tr->type == TT_CHORDS) {
            gfx_fill_rect(SL_X + 120, y, 64, SL_H - 4, rgb(60, 50, 110));
            gfx_text_center_in(SL_X + 120, 64, y + 11, ST_CHORD_COLORS[tr->color % 4], 1, c_text);
        } else {
            snprintf(buf, sizeof(buf), "OCT %d", tr->octave);
            gfx_text(SL_X + 126, y + 11, buf, 1, c_dim);
        }
    }
}

#else
static void draw_bar(int x, int y, int w, const char *label, int v, int vmin, int vmax, const char *val, uint16_t col,
                     bool hot)
{
    gfx_fill_rect(x, y, w, SB_H, hot ? rgb(50, 56, 100) : c_panel);
    gfx_text(x + 6, y + 5, label, 1, c_dim);
    gfx_text(x + w - 6 - gfx_text_width(val, 1), y + 5, val, 1, c_text);
    int bw = w - 12;
    gfx_fill_rect(x + 6, y + 20, bw, 12, rgb(16, 18, 34));
    int f = (v - vmin) * bw / (vmax - vmin);
    if (f > 0) {
        gfx_fill_rect(x + 6, y + 20, f, 12, col);
    }
}

static void draw_sound(int64_t now)
{
    st_track_t *tr = &g_song->track[s_track];
    gfx_fill_rect(LIST_W, GRID_Y, SCR_W - LIST_W, SCR_H - GRID_Y, c_bg);
    char buf[24];
    if (tr->type == TT_DRUMS) {
        for (int k = 0; k < KIT_COUNT; k++) {
            bool on = tr->instr == k;
            gfx_fill_rect(44 + k * 55, 40, 52, 28, on ? track_color(s_track, 220) : c_panel);
            gfx_text_center_in(44 + k * 55, 52, 51, KIT_NAMES[k], 1, on ? rgb(0, 0, 0) : c_text);
        }
        for (int d = 0; d < DK_COUNT; d++) {
            int c = d % 6, r = d / 6;
            int x = 44 + c * 46, y = 72 + r * 42;
            gfx_fill_rect(x, y, 44, 40, track_color(s_track, 90 + d * 12));
            gfx_text_center_in(x, 44, y + 16, DRUM_NAMES[d], 1, c_text);
        }
    } else if (tr->type == TT_VOICE) {
        for (int s = 0; s < ST_SLOTS; s++) {
            int x = 44 + s * 69;
            gfx_fill_rect(x, 40, 66, 116, c_panel);
            snprintf(buf, sizeof(buf), "%c", 'A' + s);
            gfx_text(x + 4, 44, buf, 2, track_color(s_track, 230));
            for (int i = 0; i < 29; i++) {
                int h = (int)(studio_sample_peak(s, i, 29) * 16);
                if (h) {
                    gfx_fill_rect(x + 4 + i * 2, 80 - h, 1, 2 * h, track_color(s_track, 200));
                }
            }
            gfx_fill_rect(x, 99, 66, 1, c_line);
            gfx_text(x + 4, 106, "ALT", 1, c_dim);
        }
    } else {
        for (int i = 0; i < ST_INSTRS; i++) {
            int c = i % 4, r = i / 4;
            int x = 44 + c * 69, y = 40 + r * 29;
            bool on = tr->instr == i;
            uint16_t cat = hsv(ST_INSTR[i].cat * 70 + 20, 150, on ? 240 : 110);
            gfx_fill_rect(x, y, 66, 27, on ? cat : c_panel);
            gfx_fill_rect(x, y, 3, 27, cat);
            gfx_text_center_in(x + 3, 63, y + 10, ST_INSTR[i].name, 1, on ? rgb(0, 0, 0) : c_text);
        }
    }
    // the sliders
    bool drumish = tr->type == TT_DRUMS || tr->type == TT_VOICE;
    snprintf(buf, sizeof(buf), "%d", tr->vol);
    draw_bar(SB_X[0], SB_Y[0], SB_W, "VOLUME", tr->vol, 0, 100, buf, track_color(s_track, 220), s_drag_id == 0);
    if (drumish) {
        snprintf(buf, sizeof(buf), "%+d", tr->tune);
        draw_bar(SB_X[1], SB_Y[1], SB_W, tr->type == TT_DRUMS ? "TUNE" : "ALT PITCH", tr->tune, -12, 12, buf,
                 rgb(90, 200, 255), s_drag_id == 1);
        gfx_text_center_in(SB_X[2], SB_X[3] + SB_W - SB_X[2], SB_Y[2] + 15,
                           tr->type == TT_DRUMS ? "TAP A PAD TO HEAR IT"
                                                : "TAP A SLOT TO HEAR IT. LOWER HALF: ALT PITCH",
                           1, c_dim);
    } else {
        snprintf(buf, sizeof(buf), "%d", tr->tone);
        draw_bar(SB_X[1], SB_Y[1], SB_W, "TONE", tr->tone, 0, 100, buf, rgb(90, 200, 255), s_drag_id == 1);
        snprintf(buf, sizeof(buf), "%d%%", tr->gate);
        draw_bar(SB_X[2], SB_Y[2], SB_W, "NOTE LENGTH", tr->gate, 0, 100, buf, rgb(120, 230, 140), s_drag_id == 2);
        int x = SB_X[3], y = SB_Y[3];
        gfx_fill_rect(x, y, 44, SB_H, c_panel);
        gfx_text_center_in(x, 44, y + 15, "OCT -", 1, c_text);
        gfx_fill_rect(x + 46, y, 44, SB_H, c_panel);
        gfx_text_center_in(x + 46, 44, y + 15, "OCT +", 1, c_text);
        if (tr->type == TT_CHORDS) {
            gfx_fill_rect(x + 92, y, 44, SB_H, rgb(60, 50, 110));
            gfx_text_center_in(x + 92, 44, y + 15, ST_CHORD_COLORS[tr->color % 4], 1, c_text);
        } else {
            snprintf(buf, sizeof(buf), "OCT %d", tr->octave);
            gfx_text_center_in(x + 92, 44, y + 15, buf, 1, c_dim);
        }
    }
}

#endif

#if ST_WIDE
static void draw_mix(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, 640, 172 - GRID_Y, c_bg);
    char buf[16];
    for (int s = 0; s <= ST_TRACKS; s++) {
        int x = s * STRIP_W;
        bool master = s == ST_TRACKS;
        int vol = master ? g_song->master : g_song->track[s].vol;
        uint16_t col = master ? c_accent : track_color(s, 220);
        int w = master ? 640 - x : STRIP_W - 4;
        gfx_fill_rect(x, GRID_Y, w, 172 - GRID_Y, c_panel);
        gfx_text(x + 4, GRID_Y + 3, master ? "MASTER" : track_name(s), 1, master ? c_accent : c_text);
        // fader track and knob
        gfx_fill_rect(x + 24, FADER_Y, 6, FADER_H, rgb(14, 16, 30));
        int fy = FADER_Y + FADER_H - vol * FADER_H / 100;
        gfx_fill_rect(x + 25, fy, 4, FADER_Y + FADER_H - fy, col);
        gfx_fill_rect(x + 12, fy - 4, 30, 8, s_drag_id == s ? c_accent : rgb(200, 205, 225));
        gfx_fill_rect(x + 12, fy, 30, 1, rgb(40, 40, 60));
        snprintf(buf, sizeof(buf), "%d", vol);
        gfx_text(x + 48, FADER_Y + FADER_H - 8, buf, 1, c_dim);
        if (!master) {
            const st_track_t *tr = &g_song->track[s];
            int mh = (int)(s_meter[s] * FADER_H);
            gfx_fill_rect(x + 50, FADER_Y, 8, FADER_H - 12, rgb(14, 16, 30));
            if (mh > FADER_H - 12) {
                mh = FADER_H - 12;
            }
            if (mh > 0) {
                gfx_fill_rect(x + 50, FADER_Y + FADER_H - 12 - mh, 8, mh,
                              mh > 70 ? rgb(255, 120, 80) : rgb(90, 230, 120));
            }
            gfx_fill_rect(x + 2, MB_Y, STRIP_W / 2 - 4, 32, tr->mute ? rgb(200, 50, 60) : rgb(40, 44, 80));
            gfx_text_center_in(x + 2, STRIP_W / 2 - 4, MB_Y + 13, "M", 1, c_text);
            gfx_fill_rect(x + STRIP_W / 2, MB_Y, STRIP_W / 2 - 6, 32, tr->solo ? rgb(220, 180, 40) : rgb(40, 44, 80));
            gfx_text_center_in(x + STRIP_W / 2, STRIP_W / 2 - 6, MB_Y + 13, "S", 1, tr->solo ? rgb(0, 0, 0) : c_text);
        } else {
            snprintf(buf, sizeof(buf), "SWING %d%%", g_song->swing);
            gfx_text(x + 4, MB_Y - 9, buf, 1, c_dim);
            gfx_fill_rect(x + 2, MB_Y, 44, 32, rgb(40, 44, 80));
            gfx_text_center_in(x + 2, 44, MB_Y + 13, "-", 1, c_text);
            gfx_fill_rect(x + 50, MB_Y, 44, 32, rgb(40, 44, 80));
            gfx_text_center_in(x + 50, 44, MB_Y + 13, "+", 1, c_text);
        }
    }
}

#else
static void draw_mix(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, SCR_W, SCR_H - GRID_Y, c_bg);
    char buf[16];
    for (int s = 0; s <= ST_TRACKS; s++) {
        int x = s * STRIP_W;
        bool master = s == ST_TRACKS;
        int vol = master ? g_song->master : g_song->track[s].vol;
        uint16_t col = master ? c_accent : track_color(s, 220);
        int w = master ? SCR_W - x - 1 : STRIP_W - 2;
        gfx_fill_rect(x + 1, GRID_Y + 2, w, SCR_H - GRID_Y - 2, c_panel);
#if ST_RND
        // (the round view: the names of 3 letters in the narrow row)
        static const char *const SHORT[ST_TRACKS] = {"DRM", "BAS", "CHD", "KEY", "LED", "VOX"};
        char pn[4] = {'P', (char)('0' + s), 0, 0};
        const char *nm = master ? "MST" : (g_song->flags & ST_F_MIDI) ? (s ? pn : "DRM") : SHORT[s];
        gfx_text_center_in(x + 1, w, GRID_Y + 5, nm, 1, master ? c_accent : c_text);
#else
        gfx_text_center_in(x + 1, w, GRID_Y + 5, master ? "MASTER" : track_name(s), 1, master ? c_accent : c_text);
#endif
        // fader track and knob
        int fx = x + 12;
        gfx_fill_rect(fx, FADER_Y, 6, FADER_H, rgb(14, 16, 30));
        int fy = FADER_Y + FADER_H - vol * FADER_H / 100;
        gfx_fill_rect(fx + 1, fy, 4, FADER_Y + FADER_H - fy, col);
        gfx_fill_rect(fx - 9, fy - 4, 24, 8, s_drag_id == s ? c_accent : rgb(200, 205, 225));
        gfx_fill_rect(fx - 9, fy, 24, 1, rgb(40, 40, 60));
        snprintf(buf, sizeof(buf), "%d", vol);
        gfx_text_center_in(x + 1, w, FADER_Y + FADER_H + 5, buf, 1, c_dim);
        if (!master) {
            const st_track_t *tr = &g_song->track[s];
            int mh = (int)(s_meter[s] * FADER_H);
            gfx_fill_rect(x + 31, FADER_Y, 7, FADER_H, rgb(14, 16, 30));
            if (mh > FADER_H) {
                mh = FADER_H;
            }
            if (mh > 0) {
                gfx_fill_rect(x + 31, FADER_Y + FADER_H - mh, 7, mh, mh > 70 ? rgb(255, 120, 80) : rgb(90, 230, 120));
            }
            gfx_fill_rect(x + 3, MS_Y, w - 4, MS_H, tr->mute ? rgb(200, 50, 60) : rgb(40, 44, 80));
            gfx_text_center_in(x + 3, w - 4, MS_Y + MS_H / 2 - 3, "M", 1, c_text);
            gfx_fill_rect(x + 3, MS_Y + MS_H + 2, w - 4, MS_H, tr->solo ? rgb(220, 180, 40) : rgb(40, 44, 80));
            gfx_text_center_in(x + 3, w - 4, MS_Y + MS_H + 2 + MS_H / 2 - 3, "S", 1, tr->solo ? rgb(0, 0, 0) : c_text);
        } else {
            snprintf(buf, sizeof(buf), "SW %d%%", g_song->swing);
            gfx_text_center_in(x + 1, w, GRID_Y + 15, buf, 1, c_dim);
            gfx_fill_rect(x + 3, MS_Y, w - 4, MS_H, rgb(40, 44, 80));
            gfx_text_center_in(x + 3, w - 4, MS_Y + MS_H / 2 - 3, "-", 1, c_text);
            gfx_fill_rect(x + 3, MS_Y + MS_H + 2, w - 4, MS_H, rgb(40, 44, 80));
            gfx_text_center_in(x + 3, w - 4, MS_Y + MS_H + 2 + MS_H / 2 - 3, "+", 1, c_text);
        }
    }
}

#endif

static bool pattern_empty(int p)
{
    for (int t = 0; t < ST_TRACKS; t++) {
        for (int s = 0; s < ST_STEPS; s++) {
            if (g_song->pat[p][t].on[s]) {
                return false;
            }
        }
    }
    return true;
}

static void button(int x, int y, int w, int h, const char *label, bool on, uint16_t on_col)
{
    gfx_fill_rect(x, y, w, h, on ? on_col : c_panel);
    gfx_text_center_in(x, w, y + (h - 7) / 2, label, 1, on ? rgb(0, 0, 0) : c_text);
}

// a pattern button: the letter, the tracks that have notes; COPY: the target that waits for its second tap
static void pattern_button(int p, int x, int y, int w, int h, int64_t now)
{
    char buf[4];
    bool ed = g_st.edit == p;
    bool playing = g_st.playing && g_st.pattern == p;
    bool empty = pattern_empty(p);
    bool target = s_copy && s_copy_to == p && now < s_copy_until;
    gfx_fill_rect(x, y, w, h,
                  target ? (((now / 250) & 1) ? rgb(170, 50, 60) : rgb(120, 36, 46))
                  : ed   ? rgb(60, 70, 140)
                         : c_panel);
    if (playing && ((now / 200) & 1)) {
        gfx_frame_rect(x, y, w, h, 2, rgb(120, 240, 140));
    }
    if (s_copy && ed) {
        gfx_frame_rect(x, y, w, h, 2, c_accent);
    }
    buf[0] = (char)('A' + p);
    buf[1] = 0;
    gfx_text(x + 6, y + 5, buf, h >= 40 ? 3 : 2, ed ? c_accent : empty ? c_dim : c_text);
    if (target) {
        gfx_text(x + w - 4 - gfx_text_width("AGAIN", 1), y + 6, "AGAIN", 1, rgb(255, 255, 255));
    } else if (empty) {
        gfx_text(x + w - 4 - gfx_text_width("EMPTY", 1), y + 6, "EMPTY", 1, c_dim);
    }
    for (int t = 0; t < ST_TRACKS; t++) {
        bool any = false;
        for (int s = 0; s < ST_STEPS && !any; s++) {
            any = g_song->pat[p][t].on[s] != 0;
        }
        gfx_fill_rect(x + w - 4 - (ST_TRACKS - t) * 6, y + h - 12, 5, 8, any ? track_color(t, 230) : rgb(40, 44, 70));
    }
}

static void chain_part(int i, int x, int y, int w, int h)
{
    char buf[12];
    int8_t c = g_song->chain[i];
    bool sel = s_chain_sel == i;
    bool playing = g_st.playing && g_song->song_mode && g_st.part == i;
    gfx_fill_rect(x, y, w, h, playing ? rgb(40, 150, 80) : c >= 0 ? rgb(40, 46, 86) : rgb(22, 24, 40));
    if (sel) {
        gfx_frame_rect(x, y, w, h, 2, c_accent);
    }
    snprintf(buf, sizeof(buf), "%d", i + 1);
    gfx_text(x + 3, y + 3, buf, 1, rgb(110, 116, 160));
    buf[0] = c >= 0 ? (char)('A' + c) : '-';
    buf[1] = 0;
    gfx_text_center_in(x, w, y + h / 2 - 5, buf, 2, c >= 0 ? c_text : c_dim);
}

// the text of an option
static void option_label(int o, char *buf, int n, bool *on, uint16_t *col)
{
    static const char *const KEYS[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    *on = false;
    *col = 0;
    switch (o) {
    case OP_MODE:
        snprintf(buf, n, "%s", g_song->song_mode ? "SONG" : "PATTERN");
        *on = g_song->song_mode;
        *col = rgb(120, 240, 140);
        break;
    case OP_BPM_DN:
        snprintf(buf, n, "-5");
        break;
    case OP_BPM:
        snprintf(buf, n, "%d BPM", g_song->bpm);
        break;
    case OP_BPM_UP:
        snprintf(buf, n, "+5");
        break;
    case OP_TAP:
        snprintf(buf, n, "TAP");
        break;
    case OP_STEPS:
        snprintf(buf, n, "%d STEPS", g_song->len);
        break;
    case OP_SWING:
        snprintf(buf, n, "SWING %d%%", g_song->swing);
        *on = g_song->swing > 50;
        *col = rgb(220, 180, 40);
        break;
    case OP_KEY_DN:
        snprintf(buf, n, "KEY -");
        break;
    case OP_KEY_UP:
        snprintf(buf, n, "KEY +");
        break;
    case OP_SCALE:
        snprintf(buf, n, "%s %s", KEYS[g_song->key % 12], ST_SCALE_NAMES[g_song->scale % SC_COUNT]);
        *on = true;
        *col = rgb(160, 130, 255);
        break;
#if ST_WIDE
    case OP_COPY:
        snprintf(buf, n, "%s", s_chain_sel >= 0 ? "END" : "COPY");
        *on = s_copy || s_chain_sel >= 0;
        *col = s_chain_sel >= 0 ? rgb(230, 120, 120) : c_accent;
        break;
#else
    case OP_BACK:
        snprintf(buf, n, "BACK");
        break;
#endif
    default:
        buf[0] = 0;
        break;
    }
}

#if ST_WIDE
static void draw_song(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, 640, 172 - GRID_Y, c_bg);
    for (int p = 0; p < ST_PATTERNS; p++) {
        pattern_button(p, p * 80 + 2, PAT_Y, 76, PAT_H - 2, now);
    }
    for (int i = 0; i < ST_CHAIN; i++) {
        chain_part(i, i * 40 + 2, CHAIN_Y, 36, CHAIN_H - 2);
    }
    char buf[24];
    for (int o = 0; o < OP_N; o++) {
        bool on;
        uint16_t col;
        option_label(o, buf, sizeof(buf), &on, &col);
        if (o == OP_BPM) {
            gfx_text_center_in(OPT_X[o], OPT_W[o], OPT_Y + OPT_H / 2 - 4, buf, 1, c_text);
        } else {
            button(OPT_X[o], OPT_Y, OPT_W[o], OPT_H, buf, on, col);
        }
    }
}

#else
static void draw_song(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, SCR_W, SCR_H - GRID_Y, c_bg);
    char buf[24];
    if (s_song_opts) {
        for (int o = 0; o < OP_N; o++) {
            bool on;
            uint16_t col;
            option_label(o, buf, sizeof(buf), &on, &col);
            int y = OPT_Y + OPT_R[o] * (OPT_H + 4);
            if (o == OP_BPM) {
                gfx_text_center_in(OPT_X[o], OPT_W[o], y + OPT_H / 2 - 4, buf, 1, c_text);
            } else {
                button(OPT_X[o], y, OPT_W[o], OPT_H, buf, on, col);
            }
        }
        gfx_text_center(OPT_Y + 3 * (OPT_H + 4) + 8, "THE SONG: TEMPO, LENGTH, SWING, KEY", 1, c_dim);
        return;
    }
    for (int p = 0; p < ST_PATTERNS; p++) {
        pattern_button(p, (p % 4) * PAT_W + 1, PAT_Y + (p / 4) * ROW_STEP, PAT_W - 4, PAT_H, now);
    }
    for (int k = 0; k < 8; k++) {
        int i = s_chain_pg * 8 + k;
        chain_part(i, (k % 4) * PAT_W + 1, CHAIN_ROW_Y + (k / 4) * ROW_STEP, PAT_W - 4, CHAIN_H);
    }
    // the right column
    button(SIDE_X + 2, PAT_Y, SCR_W - SIDE_X - 2, PAT_H, s_chain_sel >= 0 ? "END" : "COPY", s_copy || s_chain_sel >= 0,
           s_chain_sel >= 0 ? rgb(230, 120, 120) : c_accent);
    button(SIDE_X + 2, PAT_Y + ROW_STEP, SCR_W - SIDE_X - 2, PAT_H, "TEMPO", false, 0);
    gfx_fill_rect(SIDE_X + 2, CHAIN_ROW_Y, SCR_W - SIDE_X - 2, ROW_STEP + CHAIN_H, c_panel);
    gfx_text_center_in(SIDE_X + 2, SCR_W - SIDE_X - 2, CHAIN_ROW_Y + 30, "PARTS", 1, c_dim);
    gfx_text_center_in(SIDE_X + 2, SCR_W - SIDE_X - 2, CHAIN_ROW_Y + 44, s_chain_pg ? "9-16" : "1-8", 1, c_accent);
    gfx_text_center_in(SIDE_X + 2, SCR_W - SIDE_X - 2, CHAIN_ROW_Y + 58, s_chain_pg ? "(1-8)" : "(9-16)", 1, c_dim);
    const char *h = s_copy             ? "COPY: TAP A PATTERN, THEN AGAIN"
                    : s_chain_sel >= 0 ? "TAP A PATTERN FOR THIS PART"
                                       : "SONG: TAP A PART, THEN A PATTERN";
    gfx_text(4, CHAIN_ROW_Y + ROW_STEP + CHAIN_H + 4, h, 1, s_copy || s_chain_sel >= 0 ? c_accent : c_dim);
}

#endif

#if ST_WIDE
static void draw_voice(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, 640, 172 - GRID_Y, c_bg);
    char buf[32];
    for (int s = 0; s < ST_SLOTS; s++) {
        int x = 4 + s * SLOT_W;
        const st_sample_t *sm = &g_samples[s];
        gfx_fill_rect(x, 38, SLOT_W - 6, 110, c_panel);
        snprintf(buf, sizeof(buf), "SLOT %c", 'A' + s);
        gfx_text(x + 4, 42, buf, 1, track_color(5, 230));
        snprintf(buf, sizeof(buf), "%.1f S", sm->len / (float)AUDIO_SAMPLE_RATE);
        gfx_text(x + SLOT_W - 12 - gfx_text_width(buf, 1), 42, buf, 1, c_dim);
        for (int i = 0; i < 70; i++) {
            int h = (int)(studio_sample_peak(s, i, 70) * 26);
            if (h) {
                gfx_fill_rect(x + 5 + i * 2, 82 - h, 1, 2 * h + 1, track_color(5, 210));
            }
        }
        if (!sm->len) {
            gfx_text_center_in(x, SLOT_W - 6, 78, "EMPTY", 1, c_dim);
        }
        bool rec = studio_rec_slot() == s;
        gfx_fill_rect(x + 4, 114, SLOT_W / 2 - 8, 32, rec ? rgb(255, 60, 70) : rgb(160, 30, 40));
        gfx_fill_circle(x + 16, 130, 5, rec && ((now / 250) & 1) ? c_text : rgb(255, 90, 90));
        gfx_text(x + 26, 127, rec ? "STOP" : "REC", 1, c_text);
        gfx_fill_rect(x + SLOT_W / 2, 114, SLOT_W / 2 - 10, 32, rgb(40, 90, 60));
        gfx_text(x + SLOT_W / 2 + 10, 127, "PLAY", 1, c_text);
    }
    if (studio_recording()) {
        float lv = audio_mic_level() * 6;
        if (lv > 1) {
            lv = 1;
        }
        gfx_fill_rect(0, 38, 640, 18, rgb(120, 20, 30));
        snprintf(buf, sizeof(buf), "RECORDING %.1f / %d S", studio_rec_seconds(), ST_SAMPLE_SEC);
        gfx_text(8, 43, buf, 1, ((now / 300) & 1) ? c_text : rgb(255, 150, 150));
        gfx_fill_rect(200, 43, (int)(lv * 300), 8, rgb(255, 200, 80));
    }
    const st_track_t *tr = &g_song->track[ST_TRACKS - 1];
    gfx_fill_rect(0, 150, 318, 20, c_panel);
    gfx_text_center_in(0, 318, 157, "ALT PITCH -", 1, c_text);
    gfx_fill_rect(322, 150, 318, 20, c_panel);
    snprintf(buf, sizeof(buf), "ALT PITCH +   (NOW %+d)", tr->tune);
    gfx_text_center_in(322, 318, 157, buf, 1, c_text);
}

#else
static void draw_voice(int64_t now)
{
    gfx_fill_rect(0, GRID_Y, SCR_W, SCR_H - GRID_Y, c_bg);
    char buf[32];
    for (int s = 0; s < ST_SLOTS; s++) {
        int x = 2 + (s % 2) * SLOT_W, y = VOICE_Y + (s / 2) * SLOT_H;
        const st_sample_t *sm = &g_samples[s];
        gfx_fill_rect(x, y, SLOT_W - 4, SLOT_H - 3, c_panel);
        snprintf(buf, sizeof(buf), "SLOT %c", 'A' + s);
        gfx_text(x + 4, y + 4, buf, 1, track_color(5, 230));
        snprintf(buf, sizeof(buf), "%.1f S", sm->len / (float)AUDIO_SAMPLE_RATE);
        gfx_text(x + SLOT_W - 10 - gfx_text_width(buf, 1), y + 4, buf, 1, c_dim);
        for (int i = 0; i < 70; i++) {
            int h = (int)(studio_sample_peak(s, i, 70) * 12);
            if (h) {
                gfx_fill_rect(x + 6 + i * 2, y + 30 - h, 1, 2 * h + 1, track_color(5, 210));
            }
        }
        if (!sm->len) {
            gfx_text_center_in(x, SLOT_W - 4, y + 26, "EMPTY", 1, c_dim);
        }
        bool rec = studio_rec_slot() == s;
        gfx_fill_rect(x + 3, y + REC_Y, 72, 26, rec ? rgb(255, 60, 70) : rgb(160, 30, 40));
        gfx_fill_circle(x + 16, y + REC_Y + 13, 5, rec && ((now / 250) & 1) ? c_text : rgb(255, 90, 90));
        gfx_text(x + 27, y + REC_Y + 10, rec ? "STOP" : "REC", 1, c_text);
        gfx_fill_rect(x + 79, y + REC_Y, 72, 26, rgb(40, 90, 60));
        gfx_text_center_in(x + 79, 72, y + REC_Y + 10, "PLAY", 1, c_text);
    }
    if (studio_recording()) {
        float lv = audio_mic_level() * 6;
        if (lv > 1) {
            lv = 1;
        }
        gfx_fill_rect(0, VOICE_Y, SCR_W, 18, rgb(120, 20, 30));
        snprintf(buf, sizeof(buf), "RECORDING %.1f / %d S", studio_rec_seconds(), ST_SAMPLE_SEC);
        gfx_text(6, VOICE_Y + 5, buf, 1, ((now / 300) & 1) ? c_text : rgb(255, 150, 150));
        gfx_fill_rect(150, VOICE_Y + 5, (int)(lv * 164), 8, rgb(255, 200, 80));
    }
    const st_track_t *tr = &g_song->track[ST_TRACKS - 1];
    gfx_fill_rect(0, ALT_Y, SCR_W / 2 - 2, SCR_H - ALT_Y - 2, c_panel);
    gfx_text_center_in(0, SCR_W / 2 - 2, ALT_Y + 15, "ALT PITCH -", 1, c_text);
    gfx_fill_rect(SCR_W / 2 + 2, ALT_Y, SCR_W / 2 - 2, SCR_H - ALT_Y - 2, c_panel);
    snprintf(buf, sizeof(buf), "ALT PITCH + (NOW %+d)", tr->tune);
    gfx_text_center_in(SCR_W / 2 + 2, SCR_W / 2 - 2, ALT_Y + 15, buf, 1, c_text);
}

#endif

// a file name without ".mid", cut to max letters ("..." at the end)
static void mf_label(const char *name, char *buf, int len, int max)
{
    snprintf(buf, len, "%s", name);
    char *dot = strrchr(buf, '.');
    if (dot) {
        *dot = 0;
    }
    // "_" is a space; one space for a group of them; the font has capital letters
    char *o = buf;
    for (const char *c = buf; *c; c++) {
        char ch = *c == '_' ? ' ' : *c;
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 32);
        }
        if (ch == ' ' && (o == buf || o[-1] == ' ')) {
            continue;
        }
        *o++ = ch;
    }
    while (o > buf && o[-1] == ' ') {
        o--;
    }
    *o = 0;
    if ((int)strlen(buf) > max && max > 3) {
        buf[max - 2] = '.';
        buf[max - 1] = '.';
        buf[max] = 0;
    }
}

static void draw_mf_list(int64_t now)
{
    char buf[MF_NAME + 8];
    gfx_fill_rect(0, GRID_Y, SCR_W, SCR_H - GRID_Y, c_bg);
#if ST_WIDE
    button(2, MF_Y, MF_X - 8, SCR_H - MF_Y - 2, "< BACK", false, c_accent);
    snprintf(buf, sizeof(buf), "%d FILES", s_nmf);
    gfx_text_center_in(2, MF_X - 8, SCR_H - 22, buf, 1, c_dim);
#else
    button(2, 40, 80, 36, "< BACK", false, c_accent);
    snprintf(buf, sizeof(buf), "MIDI FILES: %d", s_nmf);
    gfx_text(92, 46, buf, 2, c_text);
    gfx_text(92, 64, "TAP TWICE TO LOAD", 1, c_dim);
#endif
    if (s_nmf == 0) {
        int x = MF_X + 6, y = MF_Y + 10;
        gfx_text(x, y, "NO MIDI FILES", 2, c_text);
        gfx_text(x, y + 24, "UPLOAD THEM ON THE WEB PAGE (MIDI SONGS)", 1, c_dim);
        if (wifi_web_ip()) {
            snprintf(buf, sizeof(buf), "http://%s", wifi_web_ip());
            gfx_text(x, y + 38, buf, 1, c_accent);
        } else {
            gfx_text(x, y + 38, "WEB PAGE: SETUP > WIFI OR HOTSPOT", 1, c_dim);
        }
        return;
    }
    // the rows: cut at the top of the list (by hand) and at its bottom (gfx_clip_bottom)
    gfx_clip_bottom(MF_Y + MF_VIS_H);
    int sc = (int)lroundf(s_mf_scroll);
    int first = sc > 0 ? sc / MF_RH * MF_COLS : 0;  // (past the top the rubber band moves the rows down)
    for (int i = first; i < s_nmf; i++) {
        int row = i / MF_COLS, col = i % MF_COLS;
        int y = MF_Y + row * MF_RH - sc;
        if (y >= MF_Y + MF_VIS_H) {
            break;
        }
        int x = MF_X + col * MF_COL_W;
        bool sel = s_confirm == 100 + i;
        int top = y < MF_Y ? MF_Y : y, h = y + MF_RH - 4 - top;
        if (h <= 0) {
            continue;
        }
        gfx_fill_rect(x, top, MF_COL_W - 6, h, sel ? rgb(255, 180, 60) : c_panel);
        gfx_fill_rect(x, top, 4, h, rgb(120, 200, 255));
        int ty = y + (MF_RH - 4 - 14) / 2;
        if (ty >= MF_Y) {
            int max = (MF_COL_W - 24) / 12;
            mf_label(s_mf[i], buf, sizeof(buf), max);
            gfx_text(x + 12, ty, buf, 2, sel ? rgb(0, 0, 0) : c_text);
        }
    }
    gfx_clip_reset();
    // the scroll bar
    float ms = mf_max_scroll();
    if (ms > 0) {
        int bh = MF_VIS_H * MF_VIS_H / (MF_VIS_H + (int)ms);
        if (bh < 12) {
            bh = 12;
        }
        float sp = s_mf_scroll < 0 ? 0 : s_mf_scroll > ms ? ms : s_mf_scroll;  // (the bar stays in its track)
        int by = MF_Y + (int)((MF_VIS_H - bh) * sp / ms);
        gfx_fill_rect(SCR_W - 5, MF_Y, 3, MF_VIS_H, c_line);
        gfx_fill_rect(SCR_W - 5, by, 3, bh, c_accent);
    }
    (void)now;
}

#if ST_WIDE
static void draw_file(int64_t now)
{
    if (s_mf_view) {
        draw_mf_list(now);
        return;
    }
    gfx_fill_rect(0, GRID_Y, 640, 172 - GRID_Y, c_bg);
    char buf[80];
    for (int n = 1; n <= ST_FILES; n++) {
        int x = (n - 1) * 160;
        bool used = s_used[n];
        snprintf(buf, sizeof(buf), "SAVE AS SONG %d", n);
        button(x + 2, 38, 156, 34, buf, s_confirm == 10 + n, rgb(255, 180, 60));
        snprintf(buf, sizeof(buf), used ? "LOAD SONG %d" : "SONG %d: EMPTY", n);
        button(x + 2, 77, 156, 34, buf, s_confirm == 20 + n, rgb(120, 200, 255));
    }
    button(2, 116, 92, 54, "NEW SONG", s_confirm == 1, rgb(255, 120, 120));
    button(100, 116, 92, 54, "LOAD DEMO", s_confirm == 2, rgb(255, 120, 120));
    button(198, 116, 92, 54, "LOAD MIDI", false, rgb(120, 200, 255));
    const char *exp = s_exp == EXP_RUN ? "STOP EXPORT" : (g_song->song_mode ? "EXPORT SONG" : "EXPORT LOOP");
    button(296, 116, 112, 54, exp, s_exp == EXP_RUN, rgb(255, 90, 90));
    // export status and the web page
    int x = 414;
    gfx_fill_rect(x, 116, 224, 54, c_panel);
    switch (s_exp) {
    case EXP_RUN:
        if (studio_export_state() == SEXP_WAIT) {
            gfx_text(x + 6, 120, "EXPORT STARTS AT THE TOP", 1, c_text);
        } else {
            int pct = (int)((uint64_t)audio_captured() * 100 / (s_exp_len ? s_exp_len : 1));
            snprintf(buf, sizeof(buf), "RECORDING %d%%", pct);
            gfx_text(x + 6, 120, buf, 1, ((now / 250) & 1) ? rgb(255, 90, 90) : c_text);
            gfx_fill_rect(x + 6, 131, 212 * pct / 100, 6, rgb(255, 80, 80));
        }
        break;
    case EXP_SAVE: {
        int p = export_progress();
        snprintf(buf, sizeof(buf), "SAVING %d%%", p < 0 ? 0 : p);
        gfx_text(x + 6, 120, buf, 1, c_text);
        gfx_fill_rect(x + 6, 131, 212 * (p < 0 ? 0 : p) / 100, 6, c_accent);
        break;
    }
    case EXP_DONE: {
        const char *nm = strrchr(s_exp_name, '/');
        snprintf(buf, sizeof(buf), "SAVED %s (WAV+MIDI)", nm ? nm + 1 : s_exp_name);
        gfx_text(x + 6, 120, buf, 1, rgb(120, 240, 140));
        break;
    }
    default:
        gfx_text(x + 6, 120, "EXPORT: WAV + MIDI FILES", 1, c_dim);
        break;
    }
    if (wifi_web_ip()) {
        gfx_text(x + 6, 144, "DOWNLOAD (ALSO MP3):", 1, c_dim);
        snprintf(buf, sizeof(buf), "http://%s", wifi_web_ip());
        gfx_text(x + 6, 156, buf, 1, c_accent);
    } else {
        gfx_text(x + 6, 144, "TO DOWNLOAD:", 1, c_dim);  // (two lines: one is wider than the box)
        gfx_text(x + 6, 156, "SETUP > WIFI OR HOTSPOT", 1, c_dim);
    }
}

#else
static void draw_file(int64_t now)
{
    if (s_mf_view) {
        draw_mf_list(now);
        return;
    }
    gfx_fill_rect(0, GRID_Y, SCR_W, SCR_H - GRID_Y, c_bg);
    char buf[80];
    for (int n = 1; n <= ST_FILES; n++) {
        int x = (n - 1) * 80;
        bool used = s_used[n];
        snprintf(buf, sizeof(buf), "SAVE %d", n);
        button(x + 2, 40, 76, 36, buf, s_confirm == 10 + n, rgb(255, 180, 60));
        snprintf(buf, sizeof(buf), used ? "LOAD %d" : "%d: EMPTY", n);
        button(x + 2, 80, 76, 36, buf, s_confirm == 20 + n, rgb(120, 200, 255));
    }
    button(2, 120, 76, 36, "NEW SONG", s_confirm == 1, rgb(255, 120, 120));
    button(81, 120, 76, 36, "LOAD DEMO", s_confirm == 2, rgb(255, 120, 120));
    button(160, 120, 76, 36, "LOAD MIDI", false, rgb(120, 200, 255));
    const char *exp = s_exp == EXP_RUN ? "STOP EXPORT" : (g_song->song_mode ? "EXPORT SONG" : "EXPORT LOOP");
    button(239, 120, 79, 36, exp, s_exp == EXP_RUN, rgb(255, 90, 90));
    // export status and the web page
    int x = 2, y = 160;
    gfx_fill_rect(x, y, SCR_W - 4, SCR_H - y - 2, c_panel);
    switch (s_exp) {
    case EXP_RUN:
        if (studio_export_state() == SEXP_WAIT) {
            gfx_text(x + 6, y + 6, "EXPORT STARTS AT THE TOP", 1, c_text);
        } else {
            int pct = (int)((uint64_t)audio_captured() * 100 / (s_exp_len ? s_exp_len : 1));
            snprintf(buf, sizeof(buf), "RECORDING %d%%", pct);
            gfx_text(x + 6, y + 6, buf, 1, ((now / 250) & 1) ? rgb(255, 90, 90) : c_text);
            gfx_fill_rect(x + 6, y + 18, (SCR_W - 16) * pct / 100, 6, rgb(255, 80, 80));
        }
        break;
    case EXP_SAVE: {
        int p = export_progress();
        snprintf(buf, sizeof(buf), "SAVING %d%%", p < 0 ? 0 : p);
        gfx_text(x + 6, y + 6, buf, 1, c_text);
        gfx_fill_rect(x + 6, y + 18, (SCR_W - 16) * (p < 0 ? 0 : p) / 100, 6, c_accent);
        break;
    }
    case EXP_DONE: {
        const char *nm = strrchr(s_exp_name, '/');
        snprintf(buf, sizeof(buf), "SAVED %s (WAV+MIDI)", nm ? nm + 1 : s_exp_name);
        gfx_text(x + 6, y + 6, buf, 1, rgb(120, 240, 140));
        break;
    }
    default:
        gfx_text(x + 6, y + 6, "EXPORT: WAV + MIDI FILES", 1, c_dim);
        break;
    }
    if (wifi_web_ip()) {
        gfx_text(x + 6, y + 34, "DOWNLOAD (ALSO MP3):", 1, c_dim);
        snprintf(buf, sizeof(buf), "http://%s", wifi_web_ip());
        gfx_text(x + 6, y + 46, buf, 1, c_accent);
    } else {
        gfx_text(x + 6, y + 34, "TO DOWNLOAD: SETUP > WIFI OR HOTSPOT", 1, c_dim);
    }
}

#endif

static void studio_render(int64_t now)
{
    gfx_fill_rect(0, TOP_H, SCR_W, SCR_H - TOP_H, c_bg);
    if (!g_song) {
        gfx_text_center(SCR_H / 2 - 6, "NOT ENOUGH MEMORY FOR STUDIO", SCR_W >= 640 ? 2 : 1, c_text);
        return;
    }
    draw_top(now);
    switch (s_page) {
    case PG_GRID:
        draw_list(now);
        draw_grid(now);
        break;
    case PG_SOUND:
        draw_list(now);
        draw_sound(now);
        break;
    case PG_MIX:
        draw_mix(now);
        break;
    case PG_SONG:
        draw_song(now);
        break;
    case PG_VOICE:
        draw_voice(now);
        break;
    default:
        draw_file(now);
        break;
    }
#if !ST_WIDE
    if (s_pick && (s_page == PG_GRID || s_page == PG_SOUND)) {
        draw_pick();
    }
#endif
    if (now < s_msg_until) {
        int w = gfx_text_width(s_msg, 1) + 16;
        int x = (SCR_W - w) / 2;
        gfx_fill_rect(x, MSG_Y, w, 18, rgb(250, 215, 30));
        gfx_text(x + 8, MSG_Y + 5, s_msg, 1, rgb(0, 0, 0));
    }
}

// the screen stays on while the song plays or a voice records
static bool studio_awake(void)
{
    return g_st.playing || studio_recording();
}

#if ST_TAB5
// ---------------------------------------------------------------- the Tab5: the side panel (x 480..640)
// (the panel draws in the real frame: no scale; its text in the anti-aliased faces too)
#undef gfx_fill_rect
#undef gfx_frame_rect
#undef gfx_fill_circle
#undef gfx_text
#undef gfx_text_center
#undef gfx_text_center_in
#undef gfx_text_width
#undef gfx_clip_bottom
#define gfx_text           aat_text
#define gfx_text_width     aat_w
#define gfx_text_center    aat_text_center
#define gfx_text_center_in aat_text_center_in
#define gfx_clip_bottom    aat_clip_bottom

#define P5_PLAY_Y 6  // PLAY / STOP: 148 x 64
#define P5_PLAY_H 64
#define P5_PAT_Y  76  // the pattern (a tap: the next one) and the tempo (a tap: SONG): 52 high
#define P5_PAT_H  52
#define P5_TR_Y   136  // the 6 tracks: 2 columns x 3 rows of 72 x 62 (a tap selects, a long press mutes)
#define P5_TR_W   76
#define P5_TR_H   66
static int s_p5_press = -1;  // the panel: the part under the finger (0 PLAY, 1 PAT, 2 TEMPO, 10 + t a track)
static bool s_p5_touch;      // this touch started on the panel

static int p5_at(int x, int y)
{
    if (x < T5_PX) {
        return -1;
    }
    if (y >= P5_PLAY_Y && y < P5_PLAY_Y + P5_PLAY_H) {
        return 0;
    }
    if (y >= P5_PAT_Y && y < P5_PAT_Y + P5_PAT_H) {
        return x < T5_PX + 80 ? 1 : 2;
    }
    if (y >= P5_TR_Y && y < P5_TR_Y + 3 * P5_TR_H) {
        int c = (x - T5_PX - 4) / P5_TR_W, r = (y - P5_TR_Y) / P5_TR_H;
        if (c < 0) {
            c = 0;
        }
        if (c > 1) {
            c = 1;
        }
        return 10 + r * 2 + c;
    }
    return -1;
}

static void panel_tab5_draw(int64_t now)
{
    (void)now;
    gfx_fill_rect(T5_PX, 0, 640 - T5_PX, 360, rgb(12, 13, 28));
    gfx_fill_rect(T5_PX, 0, 2, 360, c_line);
    if (!g_song) {
        return;
    }
    // PLAY / STOP
    bool play = g_st.playing;
    int x = T5_PX + 6, w = 640 - T5_PX - 12, cy = P5_PLAY_Y + P5_PLAY_H / 2;
    gfx_fill_rect(x, P5_PLAY_Y, w, P5_PLAY_H, s_p5_press == 0 ? c_accent : play ? rgb(40, 160, 80) : c_panel);
    if (play) {
        gfx_fill_rect(x + 22, cy - 10, 20, 20, c_text);
    } else {
        for (int j = 0; j < 25; j++) {
            int k = j < 12 ? j : 24 - j;
            gfx_fill_rect(x + 24, cy - 12 + j, k + 1, 1, c_text);
        }
    }
    gfx_text(x + 58, cy - 7, play ? "STOP" : "PLAY", 2, c_text);
    // the pattern and the tempo
    char buf[24];
    gfx_fill_rect(x, P5_PAT_Y, 70, P5_PAT_H, s_p5_press == 1 ? c_accent : c_panel);
    gfx_text_center_in(x, 70, P5_PAT_Y + 6, "PAT", 2, c_dim);
    snprintf(buf, sizeof(buf), "%c", 'A' + g_st.edit);
    gfx_text_center_in(x, 70, P5_PAT_Y + 26, buf, 3, c_accent);
    gfx_fill_rect(x + 76, P5_PAT_Y, w - 76, P5_PAT_H, s_p5_press == 2 ? c_accent : c_panel);
    gfx_text_center_in(x + 76, w - 76, P5_PAT_Y + 6, "BPM", 2, c_dim);
    snprintf(buf, sizeof(buf), "%d", g_song->bpm);
    gfx_text_center_in(x + 76, w - 76, P5_PAT_Y + 26, buf, 3, c_text);
    // the tracks
    for (int t = 0; t < ST_TRACKS; t++) {
        const st_track_t *tr = &g_song->track[t];
        int tx = T5_PX + 6 + (t % 2) * P5_TR_W, ty = P5_TR_Y + (t / 2) * P5_TR_H;
        int tw = P5_TR_W - 4, th = P5_TR_H - 4;
        bool sel = t == s_track, hot = s_p5_press == 10 + t;
        gfx_fill_rect(tx, ty, tw, th, hot ? rgb(60, 70, 130) : sel ? rgb(46, 52, 96) : c_panel);
        gfx_fill_rect(tx, ty, tw, 4, track_color(t, tr->mute ? 70 : 230));
        gfx_text_center_in(tx, tw, ty + 14, track_name(t), 2, tr->mute ? c_dim : c_text);
        if (tr->mute) {
            gfx_text(tx + 6, ty + 34, "M", 2, rgb(255, 90, 90));
        }
        if (tr->solo) {
            gfx_text(tx + 24, ty + 34, "S", 2, c_accent);
        }
        if (sel) {
            gfx_frame_rect(tx, ty, tw, th, 2, c_accent);
        }
        int mw = (int)(s_meter[t] * (tw - 12));
        if (mw > 0) {
            gfx_fill_rect(tx + 6, ty + th - 8, mw, 4, track_color(t, 255));
        }
    }
    gfx_text_center_in(T5_PX, 640 - T5_PX, 340, "HOLD: MUTE", 2, c_dim);
}

static void panel_tab5_input(const input_event_t *ev)
{
    int a = p5_at(ev->x, ev->y);
    if (ev->kind == IN_DOWN) {
        s_p5_press = a;
    }
    if (ev->kind == IN_UP) {
        s_p5_press = -1;
    }
    if (!g_song || a < 0) {
        return;
    }
    if (ev->kind == IN_TAP) {
        if (a == 0) {
            if (s_exp == EXP_RUN) {
                export_cancel();
            }
            g_st.playing = !g_st.playing;
        } else if (a == 1) {
            g_st.edit = (int8_t)((g_st.edit + 1) % ST_PATTERNS);
            sfx_play(SFX_TICK);
        } else if (a == 2) {
            s_page = PG_SONG;
            s_song_opts = false;
            s_pick = false;
            sfx_play(SFX_TICK);
        } else {
            s_track = a - 10;
            s_aim_on = false;
            s_pick = false;
            if (s_page != PG_GRID && s_page != PG_SOUND) {
                s_page = PG_GRID;
            }
            sfx_play(SFX_TICK);
        }
    } else if (ev->kind == IN_LONG && a >= 10) {
        g_song->track[a - 10].mute = !g_song->track[a - 10].mute;
        sfx_play(SFX_SWITCH);
    }
}

// a touch on the panel goes to the panel; a touch on the left part goes to the 320 frame (x and y / 1.5)
static void studio_input_tab5(const input_event_t *ev)
{
    if (ev->kind == IN_DOWN) {
        s_p5_touch = ev->x >= T5_PX;
    }
    if (s_p5_touch) {
        panel_tab5_input(ev);
        return;
    }
    input_event_t e = *ev;
    int x = e.x * 2 / 3, y = e.y * 2 / 3;
    e.x = (int16_t)(x < SCR_W ? x : SCR_W - 1);
    e.y = (int16_t)(y < SCR_H ? y : SCR_H - 1);
    studio_input(&e);
}

static void studio_render_tab5(int64_t now)
{
    studio_render(now);
    panel_tab5_draw(now);
}
#define STUDIO_INPUT  studio_input_tab5
#define STUDIO_RENDER studio_render_tab5
#elif BOARD_ROUND
// the round view: the touch back to the 320 x 240 frame
// (the bottom cap: the PLAY / STOP key, frame rows CAP_KEY_Y .. SCR_H + 36)
#define CAP_KEY_Y     (SCR_H + 4)
static void studio_input_round(const input_event_t *ev)
{
    input_event_t e = *ev;
    int x = e.x, y = e.y;
    rvw_pt(&x, &y);
    if (y >= CAP_KEY_Y && (ev->kind == IN_DOWN || ev->kind == IN_TAP)) {
        if (ev->kind == IN_TAP && g_song) {
            if (s_exp == EXP_RUN) {
                export_cancel();
            }
            g_st.playing = !g_st.playing;
        }
        return;
    }
    e.x = (int16_t)(x < 0 ? 0 : x < SCR_W ? x : SCR_W - 1);
    e.y = (int16_t)(y < 0 ? 0 : y < SCR_H ? y : SCR_H - 1);
    studio_input(&e);
}
// the round view: the whole circle each frame, the state of the song in the top cap, PLAY / STOP in the bottom cap
static void studio_render_round(int64_t now)
{
    gfx_fill(c_bg);
    studio_render(now);
    if (!g_song) {
        return;
    }
    char t[32];
    snprintf(t, sizeof(t), "PAT %c  %d BPM", 'A' + g_st.edit, g_song->bpm);
    gfx_text_center_in(0, SCR_W, -24, t, 1, c_dim);
    bool play = g_st.playing;
    gfx_fill_rect(96, CAP_KEY_Y, 128, 28, play ? rgb(40, 160, 80) : c_panel);
    gfx_text_center_in(96, 128, CAP_KEY_Y + 10, play ? "STOP" : "PLAY", 1, c_text);
}
#define STUDIO_INPUT  studio_input_round
#define STUDIO_RENDER studio_render_round
#else
#define STUDIO_INPUT  studio_input
#define STUDIO_RENDER studio_render
#endif

// (the icon comes after the Tab5 part: there gfx_fill_rect and the other calls mean the 1.5x wrappers, and the icon drew outside its box)
#include "tficon/tficon.h"
// the menu icon: a step grid of six tracks; the play line goes over it and lights the steps that it plays
static void studio_icon(int x, int y, int s)
{
    tfi_begin(x, y, s);
    tfi_tile(x, y, s, tfi_hex(0x34d6ff), tfi_hex(0x1b3fb0));
    float u = s / 100.0f, ph = tfi_ph(2);
    tfi_rbox(x + (int)(14 * u), y + (int)(16 * u), (int)(72 * u), (int)(68 * u), (int)(7 * u), tfi_hex(0x14183a),
             tfi_hex(0x0a0c22), 256);
    static const uint8_t PAT[6] = {0x88, 0x22, 0x91, 0x0c, 0x41, 0xaa};
    static const uint32_t RC[6] = {0xff4f6d, 0xffa53d, 0xffe14d, 0x4dff8a, 0x4dc3ff, 0xc77dff};
    int col = (int)(ph * 8) & 7, cw = (int)(7.5f * u), gap = (int)(8.5f * u);
    int gx = x + (int)(18 * u), gy = y + (int)(21 * u), rh = (int)(9.5f * u);
    tfi_rbox(gx + col * gap - (int)(1 * u), gy - (int)(2 * u), cw + (int)(2 * u), 6 * rh + (int)(2 * u), (int)(2 * u),
             rgb(255, 255, 255), rgb(255, 255, 255), 60);
    for (int r = 0; r < 6; r++) {
        uint16_t c = tfi_hex(RC[r]);
        for (int k = 0; k < 8; k++) {
            bool on = PAT[r] >> (7 - k) & 1;
            uint16_t pc = on ? (k == col ? tfi_light(c, 150) : c) : tfi_hex(0x272c52);
            tfd_rect(gx + k * gap, gy + r * rh, cw, rh - (int)(2 * u), pc, 256);
        }
    }
    tfi_end();
}

const app_t app_studio = {
        .name = "STUDIO",
        .landscape = true,
        .round = APP_ROUND_HI,  // (a round panel: the round view, st_rv.inc)
        .needs = 0,
        .init = studio_app_init,
        .enter = studio_enter,
        .leave = studio_leave,
        .input = STUDIO_INPUT,
        .update = studio_update,
        .render = STUDIO_RENDER,
        .draw_icon = studio_icon,
        .awake = studio_awake,
        .run = true,  // the settings panel: the song plays on under it
};
