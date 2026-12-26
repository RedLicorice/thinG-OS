// THE THEMES (CONFIG_TFN_THEMES): the active theme, its palette, the glass and the faces of the glass themes. The main task
// calls theme_init() at the start and theme_set() from SETUP; each screen reads the palette while it draws. The state
// is one static struct; the faces are const data in the flash (theme_font.inc).
#include "theme.h"
#if CONFIG_TFN_THEMES
#include <math.h>
#include "settings.h"
#include "uikit.h"
#include "theme_font.inc"
#include "theme_pal.inc"

// the glow of gold glass (phosh-glass.css: 0 0 8px gold .22): two soft bands round the box
#define GLOW_OUT_A 28
#define GLOW_IN_A  56
// the edge of glass under a finger (phosh-glass.css :active: border white .35)
#define PRESS_EDGE_A 89
// the light of the always-on variant of LCD NIGHT (DIM_K of theme_gen.py)
#define LCD_DIM_A 107

// LCD NIGHT: an LCD in negative. The backlight of an LCD panel shines through black too, and a light area makes the
// whole room bright at night. So nothing here is light but the ink: thin text and segments in a soft green-grey, no
// white, no glow. It has less contrast than white on black, and it stays easy to read with the backlight very low.
static const uint32_t PAL_LCD[THEME_R_N] = {
        [THEME_R_BG] = 0x070A06,       [THEME_R_FLOAT] = 0x10150D,    [THEME_R_CARD] = 0x12180F,
        [THEME_R_CARD_HI] = 0x1F281A,  [THEME_R_PRESS] = 0x2E3A26,    [THEME_R_STROKE] = 0x29331F,
        [THEME_R_RIM] = 0x12180F,      [THEME_R_TEXT] = 0xB4C49A,     [THEME_R_TEXT_2] = 0x7C8A68,
        [THEME_R_GOLD] = 0x9CB878,     [THEME_R_GOLD_HI] = 0xB4C49A,  [THEME_R_GOLD_TOP] = 0x34432A,
        [THEME_R_GOLD_MID] = 0x34432A, [THEME_R_GOLD_BOT] = 0x34432A, [THEME_R_GOLD_EDGE] = 0x6C8452,
        [THEME_R_GOLD_RIM] = 0x34432A, [THEME_R_TRACK] = 0x182013,    [THEME_R_FILL] = 0x7E9660,
        [THEME_R_WHITE] = 0xC2D0AA,    [THEME_R_ON_SOLID] = 0x070A06, [THEME_R_LINK] = 0x86A890,
        [THEME_R_LAPIS] = 0x6C8C86,    [THEME_R_OK] = 0x8CBC6C,       [THEME_R_WARN] = 0xC8983C,
        [THEME_R_BAD] = 0xC06048,      [THEME_R_BAD_BG] = 0x3A1C14,   [THEME_R_SCRIM] = 0x040603,
};

static struct {
    theme_id_t id;
    uint16_t pal[THEME_R_N];  // the palette of the active theme (CLASSIC uses the classic values)
    uint16_t dim[THEME_R_N];  // its always-on variant
} s_th;

static uint16_t c565(uint32_t rgb888)
{
    return rgb((uint8_t)(rgb888 >> 16), (uint8_t)(rgb888 >> 8), (uint8_t)rgb888);
}

static void load(theme_id_t t)
{
    s_th.id = t < THEME_N ? t : THEME_CLASSIC;
    for (int r = 0; r < THEME_R_N; r++) {
        if (s_th.id == THEME_LCD) {
            s_th.pal[r] = c565(PAL_LCD[r]);
            s_th.dim[r] = ui_mix(0, s_th.pal[r], LCD_DIM_A);
            continue;
        }
        s_th.pal[r] = c565(THEME_PAL_NERO[r]);
        s_th.dim[r] = c565(THEME_PAL_NERO_DIM[r]);
    }
}

#ifndef CONFIG_TFN_THEME_DEFAULT
#define CONFIG_TFN_THEME_DEFAULT 0  // (a build with no such option, as the simulator: CLASSIC)
#endif

void theme_init(void)
{
    load((theme_id_t)store_get("theme", CONFIG_TFN_THEME_DEFAULT));  // (the store key of the active theme)
}

void theme_set(theme_id_t t)
{
    load(t);
    store_set("theme", (uint32_t)s_th.id);
}

theme_id_t theme_id(void)
{
    return s_th.id;
}

const char *theme_name(theme_id_t t)
{
    return t == THEME_AMOLED_NERO ? "AMOLED NERO" : t == THEME_LCD ? "LCD NIGHT" : "CLASSIC";
}

bool theme_glass(void)
{
    return s_th.id != THEME_CLASSIC;
}

uint16_t theme_col(uint16_t classic, int role)
{
    if (s_th.id == THEME_CLASSIC || (unsigned)role >= THEME_R_N) {
        return classic;
    }
    return s_th.pal[role];
}

static uint16_t classic_role(int role)
{
    switch (role) {
#define THEME_ROLE_CASE(name, classic)                                                                                 \
    case THEME_R_##name:                                                                                               \
        return classic;
        THEME_ROLES(THEME_ROLE_CASE)
#undef THEME_ROLE_CASE
    default:
        return THEME_SETUP_TEXT;
    }
}

uint16_t theme_role(int role)
{
    if (s_th.id == THEME_CLASSIC || (unsigned)role >= THEME_R_N) {
        return classic_role(role);
    }
    return s_th.pal[role];
}

uint16_t theme_role_dim(int role)
{
    if (s_th.id == THEME_CLASSIC || (unsigned)role >= THEME_R_N) {
        return classic_role(role);
    }
    return s_th.dim[role];
}

// ---------------------------------------------------------------- the glass
// The colour of row j of h on a gradient of three stops (top, the middle at 60 %, bottom): the 170 degree gradient of
// gold glass, upright (the panel is small: the slope does not show).
static uint16_t grad(uint16_t top, uint16_t mid, uint16_t bot, int j, int h)
{
    const int k = h > 1 ? j * 255 / (h - 1) : 0, m = 153;  // (60 % of 255)
    return k < m ? ui_mix(top, mid, k * 255 / m) : ui_mix(mid, bot, (k - m) * 255 / (255 - m));
}

// A box with round corners of radius r and soft edges whose rows go from the top colour to the bottom colour.
static void grad_rrect(int x, int y, int w, int h, int r, uint16_t top, uint16_t mid, uint16_t bot)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    r = r > w / 2 ? w / 2 : r > h / 2 ? h / 2 : r;
    for (int j = 0; j < h; j++) {
        const uint16_t c = grad(top, mid, bot, j, h);
        const float dy = j < r ? r - (j + 0.5f) : j >= h - r ? (j + 0.5f) - (h - r) : 0;
        if (dy <= 0) {
            ui_rrect(x, y + j, w, 1, 0, c);
            continue;
        }
        ui_rrect(x + r, y + j, w - 2 * r, 1, 0, c);
        for (int i = 0; i < r; i++) {
            const float dx = r - (i + 0.5f), cov = r - sqrtf(dx * dx + dy * dy) + 0.5f;
            if (cov <= 0) {
                continue;
            }
            const int a = cov >= 1 ? 255 : (int)(cov * 255);
            ui_px(x + i, y + j, c, a);
            ui_px(x + w - 1 - i, y + j, c, a);
        }
    }
}

void theme_glass_ring(int x, int y, int w, int h, int r, int t, uint16_t c, int a)
{
    if (w <= 0 || h <= 0 || t <= 0 || a <= 0) {
        return;
    }
    r = r > w / 2 ? w / 2 : r > h / 2 ? h / 2 : r;
    // the four sides (out of the box, between the corners)
    ui_rrect_a(x + r, y - t, w - 2 * r, t, 0, c, a);
    ui_rrect_a(x + r, y + h, w - 2 * r, t, 0, c, a);
    ui_rrect_a(x - t, y + r, t, h - 2 * r, 0, c, a);
    ui_rrect_a(x + w, y + r, t, h - 2 * r, 0, c, a);
    // the four corners: the band from the radius r to r + t round the centre of each corner (soft edges)
    const int n = r + t + 1;
    for (int j = 0; j < n; j++) {
        for (int i = 0; i < n; i++) {
            const float dx = i + 0.5f, dy = j + 0.5f, d = sqrtf(dx * dx + dy * dy);
            const float in = d - r + 0.5f, out = r + t - d + 0.5f, cov = in < out ? in : out;
            if (cov <= 0) {
                continue;
            }
            const int k = (int)((cov >= 1 ? 1 : cov) * a);
            ui_px(x + r - 1 - i, y + r - 1 - j, c, k);
            ui_px(x + w - r + i, y + r - 1 - j, c, k);
            ui_px(x + r - 1 - i, y + h - r + j, c, k);
            ui_px(x + w - r + i, y + h - r + j, c, k);
        }
    }
}

// the lit top rim of a lens: a 1 px line under the top edge, between the corners
static void rim(int x, int y, int w, int r, uint16_t c)
{
    const int in = r / 2 + 1;
    if (w > 2 * in) {
        ui_rrect_a(x + in, y + 1, w - 2 * in, 1, 0, c, 255);
    }
}

void theme_glass_box(int x, int y, int w, int h, int r, int kind)
{
    if (w <= 2 || h <= 2) {
        return;
    }
    const uint16_t *p = s_th.pal;
    if (s_th.id == THEME_CLASSIC) {
        const int fill = kind == THEME_GLASS_GOLD    ? THEME_R_GOLD_MID
                         : kind == THEME_GLASS_PRESS ? THEME_R_PRESS
                         : kind == THEME_GLASS_KEY   ? THEME_R_CARD_HI
                         : kind == THEME_GLASS_FLOAT ? THEME_R_FLOAT
                                                     : THEME_R_CARD;
        ui_rbox(x, y, w, h, r, theme_role(fill), theme_role(THEME_R_STROKE), 1);
        return;
    }
    const int ri = r > 1 ? r - 1 : 1;
    if (s_th.id == THEME_LCD) {
        const int fill = kind == THEME_GLASS_GOLD    ? THEME_R_GOLD_MID
                         : kind == THEME_GLASS_PRESS ? THEME_R_PRESS
                         : kind == THEME_GLASS_KEY   ? THEME_R_CARD_HI
                         : kind == THEME_GLASS_FLOAT ? THEME_R_FLOAT
                                                     : THEME_R_CARD;
        ui_rrect(x, y, w, h, r, p[kind == THEME_GLASS_GOLD ? THEME_R_GOLD_EDGE : THEME_R_STROKE]);
        ui_rrect(x + 1, y + 1, w - 2, h - 2, ri, p[fill]);
        return;
    }
    switch (kind) {
    case THEME_GLASS_GOLD:
        ui_rrect_band(x - 4, y - 4, w + 8, h + 8, r + 4, p[THEME_R_GOLD], GLOW_OUT_A, 4);
        ui_rrect_band(x - 2, y - 2, w + 4, h + 4, r + 2, p[THEME_R_GOLD], GLOW_IN_A, 2);
        ui_rrect(x, y, w, h, r, p[THEME_R_GOLD_EDGE]);
        grad_rrect(x + 1, y + 1, w - 2, h - 2, ri, p[THEME_R_GOLD_TOP], p[THEME_R_GOLD_MID], p[THEME_R_GOLD_BOT]);
        rim(x, y, w, r, p[THEME_R_GOLD_RIM]);
        return;
    case THEME_GLASS_PRESS:
        ui_rrect(x, y, w, h, r, ui_mix(p[THEME_R_BG], p[THEME_R_WHITE], PRESS_EDGE_A));
        ui_rrect(x + 1, y + 1, w - 2, h - 2, ri, p[THEME_R_PRESS]);
        rim(x, y, w, r, p[THEME_R_GOLD_RIM]);
        return;
    default: {
        const int fill = kind == THEME_GLASS_KEY     ? THEME_R_CARD_HI
                         : kind == THEME_GLASS_FLOAT ? THEME_R_FLOAT
                                                     : THEME_R_CARD;
        ui_rrect(x, y, w, h, r, p[THEME_R_STROKE]);
        ui_rrect(x + 1, y + 1, w - 2, h - 2, ri, p[fill]);
        rim(x, y, w, r, p[THEME_R_RIM]);
        return;
    }
    }
}

// ---------------------------------------------------------------- the faces
const kfont_t *theme_kf(const kfont_t *f)
{
    if (s_th.id == THEME_CLASSIC) {
        return f;
    }
    return f == &KF_LABEL   ? &TL_LABEL
           : f == &KF_NAME  ? &TL_NAME
           : f == &KF_TEXT  ? &TL_TEXT
           : f == &KF_BIG   ? &TL_BIG
           : f == &KF_TITLE ? &TL_TITLE
                            : f;
}

const kfont_t *theme_kf_num(const kfont_t *f)
{
    if (s_th.id == THEME_CLASSIC) {
        return f;
    }
    return f == &KF_LABEL   ? &TN_LABEL
           : f == &KF_NAME  ? &TN_NAME
           : f == &KF_TEXT  ? &TN_TEXT
           : f == &KF_BIG   ? &TN_BIG
           : f == &KF_TITLE ? &TN_TITLE
                            : f;
}

const mfont_t *theme_mono(int size)
{
    if (s_th.id == THEME_CLASSIC) {
        return NULL;
    }
    return size == THEME_MONO_T ? &TM_T : size == THEME_MONO_V ? &TM_V : &TM_S;
}
#endif
