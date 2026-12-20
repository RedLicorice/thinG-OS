// THE DIAL GESTURES, the math: the twist detents and the knock classifier (dial_core.h tells the rules).
#include "dial_core.h"
#include <math.h>
#include <string.h>

#define RAD_DEG  57.29578f
#define LP_TAU_S 0.2f  // the slow mean of the accelerometer (the high-pass is the reading less this)

void dial_core_cfg(dial_cfg_t *c, int sens)
{
    // LOW: a larger detent and a harder knock; HIGH: a smaller detent and a softer knock
    static const dial_cfg_t CFG[3] = {
            {24.0f, 6.0f, 20.0f, 0.40f},
            {18.0f, 6.0f, 15.0f, 0.28f},
            {14.0f, 5.0f, 12.0f, 0.20f},
    };
    const int i = sens <= DIAL_LOW ? 0 : sens >= DIAL_HIGH ? 2 : 1;
    *c = CFG[i];
}

void dial_core_init(dial_core_t *d, int sens)
{
    memset(d, 0, sizeof *d);
    dial_core_cfg(&d->cfg, sens);
}

void dial_core_touch(dial_core_t *d, int64_t t_us, bool down)
{
    d->touch_us[d->touch_n % 4] = t_us;
    d->touch_n++;
    d->finger = down;
}

bool dial_core_twisting(const dial_core_t *d, int64_t t_us)
{
    return d->twist_us && t_us - d->twist_us < DIAL_TWIST_MS * 1000LL;
}

const char *dial_core_why(int why)
{
    static const char *const W[] = {"ok",        "no calm before", "no calm after", "burst too long",
                                    "too hard", "a touch",        "a twist"};
    return why >= 0 && why < (int)(sizeof W / sizeof W[0]) ? W[why] : "?";
}

// a touch of the panel near the spike at t_us (or a finger on the glass now)
static bool touched(const dial_core_t *d, int64_t t_us)
{
    if (d->finger) {
        return true;
    }
    const int n = d->touch_n < 4 ? d->touch_n : 4;
    for (int i = 0; i < n; i++) {
        const int64_t dt = d->touch_us[i] - t_us;
        if (dt > -DIAL_TOUCH_MS * 1000LL && dt < DIAL_TOUCH_MS * 1000LL) {
            return true;
        }
    }
    return false;
}

// the twist: sum the turn about the screen normal, a step at each detent
static void twist_feed(dial_core_t *d, int64_t t, float dt, const float w[3], dial_out_t *out)
{
    const float r = -w[2] * RAD_DEG, side = sqrtf(w[0] * w[0] + w[1] * w[1]) * RAD_DEG;
    const bool fast = fabsf(r) > d->cfg.dead_dps && fabsf(r) >= side;
    // (two fast samples in a row: one bad reading of the sensor is no twist)
    if (fast && d->fast) {
        d->acc += r * dt;
        d->twist_us = t;
    }
    d->fast = fast;
    if (!fast && d->twist_us && t - d->twist_us > DIAL_IDLE_MS * 1000LL) {
        d->acc = 0;  // (a pause: the next twist starts from zero)
        d->dir = 0;
    }
    for (;;) {
        const float fwd = d->cfg.step_deg + (d->dir < 0 ? d->cfg.hyst_deg : 0);
        const float back = d->cfg.step_deg + (d->dir > 0 ? d->cfg.hyst_deg : 0);
        if (d->acc >= fwd) {
            d->acc -= fwd;
            d->dir = 1;
            out->steps++;
        } else if (d->acc <= -back) {
            d->acc += back;
            d->dir = -1;
            out->steps--;
        } else {
            break;
        }
    }
}

static void refuse(dial_out_t *out, int why, float peak, int64_t spike)
{
    out->refused++;
    out->why = why;
    out->peak_g = peak;
    out->spike_us = spike;
}

// the waiting single knock goes out (a single, or refused for a touch)
static void tell_single(dial_core_t *d, dial_out_t *out)
{
    if (touched(d, d->first_us)) {
        refuse(out, DIAL_TOUCH, d->first_peak, d->first_us);
    } else {
        out->knocks++;
        out->why = DIAL_OK;
        out->peak_g = d->first_peak;
        out->spike_us = d->first_us;
    }
    d->first_us = 0;
}

// a candidate with its calm after: a knock (a single that waits for a second, or the second of a double)
static void knock_found(dial_core_t *d, dial_out_t *out)
{
    const int64_t at = d->cand_us;
    const float pk = d->cand_peak;
    d->cand_us = 0;
    if (d->twist_us && at - d->twist_us < DIAL_TWIST_MS * 1000LL) {
        refuse(out, DIAL_TWISTING, pk, at);
        return;
    }
    if (d->first_us && at - d->first_us > DIAL_DOUBLE_MS * 1000LL) {
        tell_single(d, out);  // (too late for a pair: the first is a single)
    }
    if (!d->first_us) {
        d->first_us = at;
        d->first_peak = pk;
        return;
    }
    if (at - d->first_us < DIAL_DOUBLE_MIN_MS * 1000LL) {
        return;  // (the same knock that rings)
    }
    if (touched(d, d->first_us) || touched(d, at)) {
        refuse(out, DIAL_TOUCH, pk, at);
    } else {
        out->doubles++;
        out->why = DIAL_OK;
        out->peak_g = pk;
        out->spike_us = d->first_us;
    }
    d->first_us = 0;
}

// the end of a burst at t: a candidate, a refused knock, or noise under the threshold
static void burst_end(dial_core_t *d, int64_t t, dial_out_t *out)
{
    d->burst = false;
    if (d->peak < d->cfg.knock_g) {
        return;
    }
    const int64_t need = d->first_us ? 50 : DIAL_QUIET_PRE_MS;  // (the second knock of a pair: less calm before)
    if (t - d->burst_us > DIAL_BURST_MS * 1000LL) {
        refuse(out, DIAL_TOO_LONG, d->peak, d->burst_us);
    } else if (d->peak > DIAL_MAX_G) {
        refuse(out, DIAL_TOO_HARD, d->peak, d->burst_us);
    } else if (d->pre_ms < need) {
        refuse(out, DIAL_NO_CALM_BEFORE, d->peak, d->burst_us);
    } else {
        d->cand_us = d->burst_us;
        d->cand_end_us = t;
        d->cand_peak = d->peak;
        return;
    }
    d->first_us = 0;  // (a refused burst in the window of a pair: no single either)
}

// the knock: the bursts of the high-pass, the calm before and after them, the pairs
static void knock_feed(dial_core_t *d, int64_t t, float dt, const float a[3], const float w[3], dial_out_t *out)
{
    // (the mean stops during a burst, else a knock moves it and its high-pass rings after the knock; a long burst is
    // a new position of the board: the mean follows again)
    const bool hold = d->burst && t - d->burst_us < 2 * DIAL_BURST_MS * 1000LL;
    float hp[3];
    for (int i = 0; i < 3; i++) {
        hp[i] = a[i] - d->lp[i];
        d->lp[i] += hold ? 0 : hp[i] * (dt / (LP_TAU_S + dt));
    }
    const float h = sqrtf(hp[0] * hp[0] + hp[1] * hp[1] + hp[2] * hp[2]);
    if (sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]) > DIAL_MOVE_RAD) {
        d->move_us = t;
    }
    const bool calm = h < DIAL_QUIET_G && d->move_us != t;
    if (!d->burst && h >= DIAL_QUIET_G) {
        d->burst = true;
        d->burst_us = t;
        d->pre_ms = d->calm_since_us ? (t - d->calm_since_us) / 1000 : 0;
        d->peak = h;
    } else if (d->burst) {
        d->peak = h > d->peak ? h : d->peak;
        if (h < DIAL_QUIET_G) {
            burst_end(d, t, out);
        }
    }
    if (calm && !d->calm_since_us) {
        d->calm_since_us = t;
    } else if (!calm) {
        d->calm_since_us = 0;
    }
    if (d->cand_us && d->cand_us != d->burst_us && d->burst) {
        refuse(out, DIAL_NO_CALM_AFTER, d->cand_peak, d->cand_us);  // (a new burst before the calm after)
        d->cand_us = 0;
        d->first_us = 0;
    } else if (d->cand_us && !calm && d->move_us == t) {
        refuse(out, DIAL_NO_CALM_AFTER, d->cand_peak, d->cand_us);  // (the board moves)
        d->cand_us = 0;
        d->first_us = 0;
    } else if (d->cand_us && t - d->cand_end_us >= DIAL_QUIET_POST_MS * 1000LL) {
        knock_found(d, out);
    }
    if (d->first_us && !d->cand_us && !d->burst && t - d->first_us > DIAL_DOUBLE_MS * 1000LL) {
        tell_single(d, out);
    }
}

void dial_core_feed(dial_core_t *d, int64_t t_us, const float a[3], const float w[3], dial_out_t *out)
{
    memset(out, 0, sizeof *out);
    if (!d->last_us) {
        d->last_us = t_us;
        memcpy(d->lp, a, sizeof d->lp);  // (the first sample: the mean starts at it)
        return;
    }
    float dt = (float)(t_us - d->last_us) / 1e6f;
    d->last_us = t_us;
    dt = dt < 0 ? 0 : dt > 0.012f ? 0.012f : dt;  // (a late sample of a busy task: no long time at its rate)
    twist_feed(d, t_us, dt, w, out);
    knock_feed(d, t_us, dt, a, w, out);
}
