# thinG OS API reference

> A tool makes this file. Do not change it by hand. To make it again: `python sdk/tools/gen_api_doc.py`.

**ABI version 1 rev 45: 1631 names.** An app file can call only these names. `sdk/tools/mk_app.py` stops when an app needs another name and writes a request for it ([raw.md](raw.md)). Inside one ABI version, the list only gets new names; each addition gives the next revision.

The source of each entry is the public header in `main/tfn/` and the comment above the declaration. A name that only some board kinds have shows the kinds. All 5 kinds have each other name (lcd349, cores3, am18, watcher, tab5).

The header helpers at the end (`static inline`, for example `rgb()` and `icon_time()`) are in the headers. They need no ABI name.

## Contents

- [App system](#app-system) (`app.h`)
- [Graphics](#graphics) (`gfx.h`)
- [Touch input](#touch-input) (`input.h`)
- [Board](#board) (`board.h`)
- [Motion sensor](#motion-sensor) (`imu.h`)
- [Sound](#sound) (`audio.h`)
- [Start tunes](#start-tunes) (`tunes.h`)
- [Settings and saves](#settings-and-saves) (`settings.h`)
- [Files](#files) (`storage.h`, `export.h`)
- [Fonts](#fonts) (`mfont.h`, `kfont.h`)
- [UI kit](#ui-kit) (`uikit.h`)
- [System layer](#system-layer) (`sysui.h`, `media.h`)
- [Music engine](#music-engine) (`music.h`, `midi_bg.h`, `midifile.h`, `drumkit.h`, `instr.h`)
- [MIDI ports](#midi-ports) (`usb_midi.h`, `ble_midi.h`)
- [Bluetooth gamepad](#bluetooth-gamepad) (`bt_pad.h`, `pad_config.h`)
- [Bluetooth service of an app](#bluetooth-service-of-an-app) (`gatt.h`)
- [Network and radio](#network-and-radio) (`net.h`, `wifi.h`, `link.h`, `friends.h`, `net2.h`, `duo.h`, `duel.h`, `ha.h`, `lan.h`, `walkie.h`)
- [Drawing modules](#drawing-modules) (`qr.h`)
- [Network and data modules](#network-and-data-modules) (`tfnet.h`)
- [Other: alarm.h](#other-alarmh)
- [Other: ble_scan.h](#other-ble_scanh)
- [Other: companion.h](#other-companionh)
- [Other: device_guard.h](#other-device_guardh)
- [Other: haptic.h](#other-haptich)
- [Other: irdecode.h](#other-irdecodeh)
- [Other: kbd.h](#other-kbdh)
- [Other: listen.h](#other-listenh)
- [Other: notify.h](#other-notifyh)
- [Other: rf_native.h](#other-rf_nativeh)
- [Other: rfdecode.h](#other-rfdecodeh)
- [Other: rfp_board.h](#other-rfp_boardh)
- [Other: rfpulse.h](#other-rfpulseh)
- [Other: rfsrc.h](#other-rfsrch)
- [Other: sdr_fft.h](#other-sdr_ffth)
- [Other: speech.h](#other-speechh)
- [Other: tc_ir.h](#other-tc_irh)
- [Other: tc_master.h](#other-tc_masterh)
- [Other: tfncomp.h](#other-tfncomph)
- [Other: tfsfx.h](#other-tfsfxh)
- [Other: theme.h](#other-themeh)
- [Other: tz.h](#other-tzh)
- [Other: usb_audio.h](#other-usb_audioh)
- [Other: watch.h](#other-watchh)
- [Other: web.h](#other-webh)
- [Other: wifi_capture.h](#other-wifi_captureh)
- [Raw ESP-IDF: the extra names](#raw-esp-idf-the-extra-names)
- [Compiler runtime (automatic)](#compiler-runtime-automatic)
- [FreeRTOS](#freertos)
- [ESP-IDF](#esp-idf)
- [C library: memory](#c-library-memory)
- [C library: files](#c-library-files)
- [C library: text](#c-library-text)
- [C library: other](#c-library-other)
- [C library: math](#c-library-math)
- [Types and constants](#types-and-constants)
- [Header helpers](#header-helpers)

## App system

### `app.h`

#### `app_board_caps`

```c
uint8_t app_board_caps(void);
```

The needs that this board can give (APP_NEEDS_* bits).

#### `app_menu`

```c
extern const app_t app_menu;
```

The menu: an app goes back to it with app_open(&app_menu).

#### `app_open`

```c
void app_open(const app_t *app);
```

Open an app (in main.c). The switch happens before the next frame.

#### `app_open_arg`

```c
void app_open_arg(const app_t *app, const char *arg);
```

Open an app with an argument (app_launch_arg() of that app gives it), and an app by its menu name (an installed app file first; NULL: none)

#### `app_find`

```c
const app_t *app_find(const char *name);
```

(The comment of the declarations above applies.)

#### `app_launch_arg`

```c
const char *app_launch_arg(void);
```

(The comment of the declarations above applies.)

#### `app_screen_pocket`

```c
void app_screen_pocket(int ms);
```

THE POCKET MODE of an app (ON AIR: the user puts the board in a pocket and listens): ms > 0 = the screen goes off after ms with no touch or key, whatever SCREEN SLEEP says, and a movement or the music does not wake it (a pocket moves all the time); a touch or a key wakes it. 0 = the normal screen saver. An app change sets 0.

#### `app_screen_wake`

```c
void app_screen_wake(void);
```

The web page (the manager): the screen on now (as a touch), the screen state ("on", "dim", "off"), and the names of all apps (returns the count).

#### `app_screen_state`

```c
const char *app_screen_state(void);
```

(The comment of the declarations above applies.)

#### `app_standby_hold`

```c
void app_standby_hold(bool on);
```

The open app waits for a time (an alarm at a set time): on = STANDBY does not power the board off on the battery (the setting of SETUP), the light sleep stays. app_t.background still decides when update() runs (main.c asks it each 0.1 s with the screen off). A switch of the app turns it off.

#### `app_key_presses`

```c
int app_key_presses(void);
```

The BOOT key of the 3.49 for an app with app_t.key: the presses since the last call, and the key held now (0 and false on a board without the key, and in an app without app_t.key)

#### `app_key_down`

```c
bool app_key_down(void);
```

(The comment of the declarations above applies.)

#### `app_keys_read`

```c
int app_keys_read(int *presses_a, int *presses_b);
```

THE TWO KEYS (an app with app_t.key = APP_KEY_TWO): the keys down now (bit 0 = KEY A / BOOT, bit 1 = KEY B) and the presses of each key since the last call (each pointer can be NULL). A board with one key: bit 1 is never set (the 1.75C: use the two halves of the screen).

#### `app_keys_count`

```c
int app_keys_count(void);
```

The keys that this board gives to an app with APP_KEY_TWO: 2 = KEY A and KEY B (the StopWatch), 1 = KEY A only (the BOOT key of the 3.49), 0 = none (use the screen). An app can show the keys on the screen only when they exist.

## Graphics

### `gfx.h`

#### `g_fb`

```c
extern uint16_t *g_fb;
```

Frame buffer in the LOGICAL layout: gfx_w x gfx_h pixels, row after row (a landscape frame is 640 x 172), RGB565 with the bytes swapped for the SPI bus. The LCD task turns it to the physical layout while it sends it. There are two in PSRAM: the app draws into g_fb while the LCD task sends the other one.

#### `gfx_h`, `gfx_w`

```c
extern int gfx_w, gfx_h;
```

Logical size for the current orientation

#### `gfx_native`

```c
bool gfx_native(void);
```

(No comment in the header.)

#### `gfx_hi_want`

```c
void gfx_hi_want(bool on);
```

(No comment in the header.)

#### `gfx_hi`

```c
bool gfx_hi(void);
```

(No comment in the header.)

#### `fsin`

```c
float fsin(float x);
```

Fast sine and cosine from a table (for graphics and effects; about 1e-4 error).

#### `hsv`

```c
uint16_t hsv(int h, int s, int v);
```

hue 0..359, sat and val 0..255

#### `gfx_set_orient`

```c
void gfx_set_orient(orient_t o);
```

(No comment in the header.)

#### `gfx_orient`

```c
orient_t gfx_orient(void);
```

(No comment in the header.)

#### `gfx_touch_to_logical`

```c
void gfx_touch_to_logical(int px, int py, int *x, int *y);
```

Physical touch point to logical point

#### `gfx_clip_bottom`

```c
void gfx_clip_bottom(int y);
```

A bottom clip line: nothing is drawn at logical y >= y (reset: no clip).

#### `gfx_clip_reset`

```c
void gfx_clip_reset(void);
```

(The comment of the declarations above applies.)

#### `gfx_clip_box`

```c
void gfx_clip_box(int x0, int y0, int x1, int y1);
```

A clip box: nothing is drawn outside x0 <= x < x1, y0 <= y < y1. gfx_clip_reset() does not remove it (an app icon can use the bottom line inside the box of the menu).

#### `gfx_clip_box_off`

```c
void gfx_clip_box_off(void);
```

(The comment of the declarations above applies.)

#### `gfx_fill`

```c
void gfx_fill(uint16_t c);
```

(No comment in the header.)

#### `gfx_fill_rect`

```c
void gfx_fill_rect(int x, int y, int w, int h, uint16_t c);
```

(No comment in the header.)

#### `gfx_frame_rect`

```c
void gfx_frame_rect(int x, int y, int w, int h, int t, uint16_t c);
```

(No comment in the header.)

#### `gfx_darken_rect`

```c
void gfx_darken_rect(int x, int y, int w, int h, int shift);
```

Make an area darker: 0 = no change, 1 = half, 2 = quarter.

#### `gfx_fill_circle`

```c
void gfx_fill_circle(int cx, int cy, int r, uint16_t c);
```

(The comment of the declarations above applies.)

#### `gfx_fill_ellipse`

```c
void gfx_fill_ellipse(int cx, int cy, int rx, int ry, uint16_t c);
```

(The comment of the declarations above applies.)

#### `gfx_ring`

```c
void gfx_ring(int cx, int cy, int r_out, int r_in, uint16_t c);
```

(The comment of the declarations above applies.)

#### `gfx_spike`

```c
void gfx_spike(int x, int y, int w, int h, uint16_t c);
```

Filled triangle that points up: base from x to x+w at y+h, top at (x+w/2, y)

#### `gfx_text`

```c
void gfx_text(int x, int y, const char *s, int scale, uint16_t c);
```

5x7 font, 6 pixels of advance at scale 1. Letters, digits and a few signs.

#### `gfx_text_width`

```c
int gfx_text_width(const char *s, int scale);
```

(The comment of the declarations above applies.)

#### `gfx_text_center`

```c
void gfx_text_center(int y, const char *s, int scale, uint16_t c);
```

(The comment of the declarations above applies.)

#### `gfx_text_center_in`

```c
void gfx_text_center_in(int x, int w, int y, const char *s, int scale, uint16_t c);
```

Center the text in the band x .. x+w

## Touch input

### `input.h`

#### `input_tap_cancel`

```c
void input_tap_cancel(void);
```

The drag of an app wins (the tap rule is 1.8 mm): an app calls it in its input function when it starts its own drag (a scroll, a move) for this touch. Then the IN_TAP and the IN_LONG of this touch do not come out of input_get(). The next IN_DOWN clears it.

#### `input_multitouch`

```c
bool input_multitouch(void);
```

True after the panel reported two fingers at the same time. If it is false, the panel may see only one finger: a thumb that rests on the other button can hide a press.

#### `input_touch_max`

```c
int input_touch_max(void);
```

The most fingers that the touch chip of this board reports at one time: 1 = one finger only (a second finger moves or hides the first point: give the second action to a key or to a later tap), 2 or more = two thumbs work.

#### `input_points`

```c
int input_points(int16_t *x, int16_t *y, int max);
```

The touch points now (physical coordinates, up to max, the panel gives 2 at most). For screens with many buttons at once (the gamepad). Returns the count.

#### `input_has_wheel`

```c
bool input_has_wheel(void);
```

the wheel (BOARD_WHEEL: the SenseCAP Watcher) An app with app_t.wheel reads these. For the other apps main.c makes the button a tap in the middle of the screen, and imu.c makes the wheel a left/right tilt. A hold of the button = back.

#### `input_wheel`

```c
int input_wheel(void);
```

(The comment of the declarations above applies.)

steps since the last call (+ = clockwise); 0 with no wheel

#### `input_wheel_presses`

```c
int input_wheel_presses(void);
```

(The comment of the declarations above applies.)

short pushes of the button since the last call

#### `input_wheel_down`

```c
bool input_wheel_down(void);
```

(The comment of the declarations above applies.)

the button is down now (after the power-on push)

## Board

### `board.h`

#### `board_backlight`

```c
void board_backlight(uint8_t level);
```

Backlight level 0..255 (0 = off).

#### `board_ohm_start`

```c
bool board_ohm_start(void);
```

The resistance meter of OHMS (the CoreS3 Port B): G9 is a high output that feeds the reference resistor, G8 reads the joint (reference from G9 to G8, the part from G8 to GND). board_ohm_start() returns false on a board with no free pins (the 3.49).

#### `board_ohm_stop`

```c
void board_ohm_stop(void);
```

(The comment of the declarations above applies.)

#### `board_ohm_read`

```c
bool board_ohm_read(int *mv);
```

The joint voltage in mV (the mean of 32 reads). Returns false when there is no reading.

#### `board_touch_log`

```c
void board_touch_log(bool on);
```

The reports of the touch chip for the test app TOUCH LAB (app_touchlab.c): each report as it came (the 3.49 driver; a board with no such log gives none: the weak versions of main/board_common.c). count = the count byte of the chip (no touch on the 3.49: 16); n = the points in the report; x, y = physical coordinates NOT clamped (a point off the panel shows a broken report); id, ev = the id and the event bits of the chip (0 down, 1 up, 2 contact).

start / stop the log (it is off at start)

#### `board_touch_reports`

```c
int board_touch_reports(touch_rep_t *out, int max);
```

(The comment of the declarations above applies.)

the reports since the last call (oldest first)

#### `board_touch_read_len_get`

```c
int board_touch_read_len_get(void);
```

The length of a touch read (the 3.49: 32 = up to 5 points, 14 = 2 points); 0 = no such setting on this board.

#### `board_sd_mount`

```c
bool board_sd_mount(void);
```

The microSD card (FAT) at BOARD_SD_ROOT. The 3.49: the TF slot, SDMMC 1-bit (CLK 41, CMD 39, D0 40). The CoreS3: the slot on the SPI bus of the LCD (CS 4, MISO 35 = the LCD DC line: a card command waits until the LCD is idle and turns GPIO35 to an input for that time). board_sd_mount() mounts the card if it is not mounted (no card: false, after about 0.2 s). board_sd_check() unmounts a card that does not answer (it was taken out); it returns the state. Safe from any task.

#### `board_sd_check`

```c
bool board_sd_check(void);
```

(The comment of the declarations above applies.)

#### `board_sd_mounted`

```c
bool board_sd_mounted(void);
```

(The comment of the declarations above applies.)

#### `board_sd_info`

```c
bool board_sd_info(uint32_t *total_kb, uint32_t *free_kb);
```

The size and the free space of the card in KB. False if there is no card.

## Motion sensor

### `imu.h`

#### `imu_ok`

```c
bool imu_ok(void);
```

(No comment in the header.)

#### `imu_gravity_phys`

```c
void imu_gravity_phys(float *gx, float *gy, float *gz);
```

Direction of gravity in units of g. Physical frame: +x = right, +y = down (portrait layout), +z = into the screen.

#### `imu_gravity_logical`

```c
void imu_gravity_logical(float *gx, float *gy);
```

Absolute gravity in the logical frame of the current orientation (+x right, +y down).

#### `imu_set_level`

```c
void imu_set_level(void);
```

Take the current board position as "level" (a virtual flat table). The Watcher (no sensor): the wheel position now.

#### `imu_tilt_logical`

```c
void imu_tilt_logical(float *tx, float *ty);
```

Tilt relative to the level position, logical frame, in g (0 when level). The Watcher: the wheel is a left/right tilt, but an app with app_t.wheel (it reads the wheel itself) always gets 0.

#### `imu_linear_logical`

```c
void imu_linear_logical(float *ax, float *ay, float *az);
```

Motion of the board without gravity, in g: logical x/y of the current orientation, z = into the screen.

#### `imu_shake`

```c
float imu_shake(void);
```

Shake level in g: the peak of the linear acceleration, it falls to a third in 0.25 s.

#### `imu_shake_ticks`

```c
void imu_shake_ticks(bool on);
```

Shake ticks: when on, the IMU task plays a short tick at the end of each stroke of a shake (the board stops hard and goes back), so down-up-down-up gives tick-tick-tick-tick. A harder stop gives a louder tick. main.c sets it to off before each app starts.

#### `imu_pop_hit`

```c
bool imu_pop_hit(imu_hit_t *h);
```

A hit: a sharp jerk of the board. x, y in the logical frame of the current orientation, z = into the screen; g = the peak size.

#### `imu_hits_clear`

```c
void imu_hits_clear(void);
```

(The comment of the declarations above applies.)

#### `imu_pop_snap`

```c
bool imu_pop_snap(imu_snap_t *s);
```

A snap: the board moves fast and then stops at once (like the flick of a towel). Loose things in the board then continue in the direction of the move. x, y: unit direction of the move in the logical frame; v: the top speed in m/s.

#### `imu_snaps_clear`

```c
void imu_snaps_clear(void);
```

(The comment of the declarations above applies.)

#### `imu_dial`

```c
float imu_dial(void);
```

The dial: the turn of the board around the screen normal, from the gyro (for example the board flat on a table, turned like the dial of a safe). In radians, + = clockwise as the user looks at the screen; it counts from the start-up and does not wrap. The gyro bias is removed while the board is still. imu_turn_rate() is the rate now (rad/s).

#### `imu_gyro_sum`

```c
void imu_gyro_sum(float a[3]);
```

The turn of the board about each physical axis since the start-up (rad), the bias removed while still.

#### `imu_steps`

```c
uint32_t imu_steps(void);
```

Steps of a person who walks with the board in the hand (a pedometer): the count since the start-up. Use the change of the count.

#### `imu_upright`

```c
orient_t imu_upright(bool landscape, orient_t current, float min_g);
```

Pick the upright orientation for a family (portrait or landscape). Returns `current` if the board is too flat to decide.

#### `imu_upright_any`

```c
orient_t imu_upright_any(orient_t current, float min_g);
```

Pick the upright orientation of the four (portrait or landscape, the menu). The family changes only when the other axis is clearly stronger. Returns `current` if the board is too flat to decide.

#### `imu_velocity_phys`

```c
void imu_velocity_phys(float v[3]);
```

The speed of the board in m/s, physical frame (GAMEPAD RETRO MOVE). The linear acceleration against a slow gravity filter, integrated with a leak (0.5 s); at rest it goes to 0 fast.

#### `imu_linacc_phys`

```c
void imu_linacc_phys(float a[3]);
```

The linear acceleration (gravity removed) in the physical frame, m/s2, filtered about 20 ms.

## Sound

### `audio.h`

#### `sfx_play`

```c
void sfx_play(sfx_t sfx);
```

Queue a sound effect. Safe to call from any task. Does nothing when muted.

#### `sfx_tone`

```c
void sfx_tone(uint16_t f0, uint16_t f1, uint16_t dur_ms, wave_t wave, uint8_t vol);
```

Queue one tone with a pitch sweep from f0 to f1 (Hz).

#### `sfx_ui`

```c
void sfx_ui(sfx_t sfx);
```

A sound of the system UI (the menu ticks, the clicks of the buttons, the back sound): a quarter of the level of sfx_play, and nothing when UI SOUNDS is off in SETUP (so a player can have game sound with no menu sounds). The games use sfx_play.

#### `audio_muted`

```c
bool audio_muted(void);
```

(No comment in the header.)

#### `audio_drone`

```c
void audio_drone(int ch, float hz, int vol, wave_t wave);
```

Continuous tone (engine, jetpack...). Safe from any task. ch 0..1, vol 0..100 (0 = off). Pitch and volume glide to the new values.

#### `audio_voice`

```c
void audio_voice(const audio_voice_t *v);
```

Only from the tick callback (audio task).

#### `audio_release_group`

```c
void audio_release_group(uint8_t group, uint16_t ms);
```

(The comment of the declarations above applies.)

#### `audio_set_tick`

```c
void audio_set_tick(void (*cb)(void));
```

Called by the audio task before each block (AUDIO_BLOCK frames). NULL = none. From another task (ABI rev 24 and later): when it returns, the old tick is not in a call and gets no more calls, so its data can go. The tick must not wait: no lock, no queue, no other task, no sleep. From ABI rev 24 the audio task calls it with the lock of the sounds, and a free of an app file can wait for that lock: a tick that waits for a task in a free stops both tasks.

#### `audio_play`

```c
void audio_play(const audio_voice_t *v);
```

Start a voice from any task (it goes through the queue; delay counts from the next block).

#### `audio_stop_mem`

```c
void audio_stop_mem(const void *p, size_t n);
```

Stop at once each sound that uses the n bytes at p: a sample voice (W_SAMPLE) that reads them, a tune or TIA steps in them, a capture or a record into them, and the messages for these sounds that wait in the queue. When it returns, no sound uses the memory, so it can be freed or filled again. Safe from any task: it waits for one block of the audio task at most, and never for a sleep or a wake of the sound. A voice that stops this way has no fade: for a soft end, release its group in the tick first. (ABI rev 24. The free of an app file does this stop by itself on a firmware with rev 24 or later.)

#### `audio_tune`

```c
void audio_tune(const tune_note_t *notes, int n);
```

Play a tune (the notes can be in any order). A new tune stops the old one. Safe from any task. Does nothing when muted. The notes must stay in memory (static const).

#### `audio_tune_stop`

```c
void audio_tune_stop(void);
```

Stop the tune (the notes that sound now end normally).

#### `audio_alert`

```c
void audio_alert(const tune_note_t *notes, int n, int vol);
```

An alarm: the tune plays also when the board is muted, at the volume vol (10..100; never softer than the volume of the user). After the tune the settings of the user come back (g_settings: the mute and the volume). Safe from any task. For an app file it needs the permission class sound.alert. The screen off: the app keeps the sound with app_t.background.

#### `audio_tia_play`

```c
void audio_tia_play(int ch, const tia_step_t *steps, int n, uint32_t skip);
```

Play the steps one time on channel ch (0 or 1). skip: the clocks to leave out at the start. A new call replaces the steps of the channel; after the last step the channel is silent. The steps must stay in memory (static const). Safe from any task. Does nothing when muted.

#### `audio_tia_loop`

```c
void audio_tia_loop(int ch, const tia_step_t *steps, int n, int times);
```

Play the steps 'times' times on channel ch. A call with the same steps while they play does not start them again: they only play on for 'times' more loops (a contact sound that a game sends in each frame has no break).

#### `audio_tia_off`

```c
void audio_tia_off(void);
```

Stop both channels at once (a pause, the end of a game).

#### `audio_mic_start`

```c
bool audio_mic_start(void);
```

microphone (ES7210, 2 mics mixed to mono, AUDIO_SAMPLE_RATE)

#### `audio_mic_stop`

```c
void audio_mic_stop(void);
```

(The comment of the declarations above applies.)

#### `audio_mic_on`

```c
bool audio_mic_on(void);
```

(The comment of the declarations above applies.)

#### `audio_mic_level`

```c
float audio_mic_level(void);
```

RMS level of the last 10 ms, 0..1 of full scale

#### `audio_mic_record`

```c
void audio_mic_record(int16_t *buf, uint32_t max);
```

Record mono samples into buf (up to max). Stops by itself when full. After audio_mic_record_stop or audio_mic_stop (ABI rev 24 and later) no sample goes into the buffer, so it can be freed.

#### `audio_mic_record_stop`

```c
void audio_mic_record_stop(void);
```

(The comment of the declarations above applies.)

#### `audio_mic_recording`

```c
bool audio_mic_recording(void);
```

(The comment of the declarations above applies.)

#### `audio_mic_recorded`

```c
uint32_t audio_mic_recorded(void);
```

(The comment of the declarations above applies.)

#### `audio_mic_tap`

```c
void audio_mic_tap(void (*cb)(const int16_t *s, int n));
```

The microphone tap: each block of mono samples (10 ms, AUDIO_SAMPLE_RATE) goes to cb, from the microphone task (keep it short). NULL = none. The microphone must be on (audio_mic_start). From ABI rev 24, when it returns, the old cb is not in a call and gets no more calls, so its data can go (not from cb itself).

#### `audio_midi_hz`

```c
float audio_midi_hz(float note);
```

MIDI note to Hz

#### `audio_load`

```c
int audio_load(void);
```

Synth time as percent of the 5 ms block (filtered), and the voices that play now.

#### `audio_capture`

```c
void audio_capture(int16_t *buf, uint32_t max, uint32_t skip);
```

Record the mixed output (mono) into buf, for export. skip: samples of the next block to leave out (from the tick callback: the delay of the first note). After audio_capture_stop (ABI rev 24 and later) no sample goes into the buffer, so it can be freed.

#### `audio_capture_stop`

```c
void audio_capture_stop(void);
```

(The comment of the declarations above applies.)

#### `audio_capturing`

```c
bool audio_capturing(void);
```

(The comment of the declarations above applies.)

#### `audio_captured`

```c
uint32_t audio_captured(void);
```

(The comment of the declarations above applies.)

#### `audio_stream_write`

```c
void audio_stream_write(const int16_t *s, int n);
```

the voice stream (TALKIE): samples at AUDIO_SAMPLE_RATE, mixed into the output One writer (the app) and the audio task as the reader. What does not fit is dropped.

#### `audio_stream_fill`

```c
int audio_stream_fill(void);
```

(The comment of the declarations above applies.)

samples that wait

#### `audio_stream_clear`

```c
void audio_stream_clear(void);
```

(The comment of the declarations above applies.)

#### `audio_stream_gain`

```c
void audio_stream_gain(int q8);
```

(The comment of the declarations above applies.)

256 = 1.0

## Start tunes

### `tunes.h`

#### `tune_play`

```c
void tune_play(tune_t t);
```

Play the start tune of a game. A new tune stops the old one. Safe from any task.

#### `tune_ms`

```c
int tune_ms(tune_t t);
```

The length of a tune in ms (the end of its last note).

## Settings and saves

### `settings.h`

#### `g_settings`

```c
extern settings_t g_settings;
```

(No comment in the header.)

#### `store_get`

```c
uint32_t store_get(const char *key, uint32_t def);
```

Small values in NVS (best scores and so on)

#### `store_set`

```c
void store_set(const char *key, uint32_t val);
```

(The comment of the declarations above applies.)

## Files

### `storage.h`

#### `storage_ok`

```c
bool storage_ok(void);
```

(No comment in the header.)

#### `storage_free`

```c
uint64_t storage_free(void);
```

Free space in bytes (0 if not mounted).

#### `storage_write`

```c
bool storage_write(const char *path, const void *data, size_t len);
```

Whole-file helpers. Return false on an error.

(no cut file: "<path>.tmp" first)

#### `storage_read`

```c
bool storage_read(const char *path, void *data, size_t max, size_t *len);
```

Reads up to max bytes; *len gets the size read.

### `export.h`

#### `export_next_name`

```c
void export_next_name(const char *prefix, char *out, int len);
```

Next free name, for example "/data/exports/pads_004" (no extension), in the place of SAVE TO.

#### `export_path`

```c
void export_path(const char *sub, const char *name, bool rd, char *out, int len);
```

The path <place>/<sub>/<name> (sub = "songs", "exports"). A write (rd false) makes the folder. A read (rd true) of a file that is only in the other place gives the path there (a song saved before a change of the place still loads).

#### `export_place_ask`

```c
bool export_place_ask(void);
```

true = a card is in and the user did not choose yet: the app asks SAVE TO: CARD / BOARD (sysui_ask) at the first save

#### `export_place_set`

```c
void export_place_set(bool card);
```

(The comment of the declarations above applies.)

#### `midi_begin`

```c
bool midi_begin(midi_t *m, int cap);
```

(No comment in the header.)

#### `midi_note`

```c
void midi_note(midi_t *m, uint32_t t0, uint32_t t1, int ch, int note, int vel);
```

A note from tick t0 to t1 on channel ch (0..15; 9 = drums).

#### `midi_program`

```c
void midi_program(midi_t *m, int ch, int program);
```

(The comment of the declarations above applies.)

#### `midi_end`

```c
void midi_end(midi_t *m);
```

(The comment of the declarations above applies.)

#### `export_save_async`

```c
bool export_save_async(const char *base, int16_t *samples, uint32_t n, uint32_t rate, midi_t *midi, int bpm);
```

Save base.wav (and base.mid if midi is not NULL) in a background task, because flash writes are slow. The task takes the buffers and frees them at the end. Returns false if a save runs now or there is no memory.

#### `export_progress`

```c
int export_progress(void);
```

-1 = the last save failed, 0..99 = saving now, 100 = done (or never started)

## Fonts

### `mfont.h`

#### `MF_LABEL`, `MF_N16`, `MF_N20`, `MF_N24`, `MF_N28`, `MF_N34`, `MF_SMALL`, `MF_TINY`

```c
extern const mfont_t MF_N34, MF_N28, MF_N24, MF_N20, MF_N16, MF_SMALL, MF_LABEL, MF_TINY;
```

asc: the height of the capitals over the baseline (about); line: the line height

#### `mf_glyph`

```c
const mglyph_t *mf_glyph(const mfont_t *f, int cp);
```

The simple drawer for the games. col is a gfx colour (rgb()), alpha 0..255. x is the left end, base the baseline. It writes g_fb directly: it obeys the screen edges, NOT the gfx clip box.

#### `mf_width`

```c
int mf_width(const mfont_t *f, const char *s, int spacing);
```

(The comment of the declarations above applies.)

#### `mf_text`

```c
void mf_text(const mfont_t *f, int x, int base, const char *s, uint16_t col, int alpha, int spacing);
```

(The comment of the declarations above applies.)

#### `mf_text_c`

```c
void mf_text_c(const mfont_t *f, int cx, int base, const char *s, uint16_t col, int alpha, int spacing);
```

(The comment of the declarations above applies.)

#### `mf_text_o`

```c
void mf_text_o(const mfont_t *f, int x, int base, const char *s, uint16_t col, uint16_t outline, int sh, int spacing);
```

The look of a game word: a shadow (+sh, +sh; 0 = none), a 1 px outline (4 offsets), then the colour.

#### `mf_text_oc`

```c
void mf_text_oc(const mfont_t *f, int cx, int base, const char *s, uint16_t col, uint16_t outline, int sh, int spacing);
```

(The comment of the declarations above applies.)

### `kfont.h`

#### `KF_BIG`, `KF_LABEL`, `KF_NAME`, `KF_TEXT`, `KF_TITLE`

```c
extern const kfont_t KF_LABEL, KF_TEXT, KF_NAME, KF_BIG, KF_TITLE;
```

(No comment in the header.)

## UI kit

### `uikit.h`

#### `ui_mix`

```c
uint16_t ui_mix(uint16_t a, uint16_t b, int t);
```

a mix of two gfx colours (rgb()): t = 0 gives a, t = 255 gives b

#### `ui_rrect`

```c
void ui_rrect(int x, int y, int w, int h, int r, uint16_t c);
```

a filled box with round corners of radius r (soft edges)

#### `ui_rbox`

```c
void ui_rbox(int x, int y, int w, int h, int r, uint16_t fill, uint16_t border, int t);
```

a box with a border of t px: the border colour, then the fill inside it

#### `ui_circle`

```c
void ui_circle(int cx, int cy, int r, uint16_t c, int a);
```

a filled circle (soft edge) at alpha a

#### `ui_ring`

```c
void ui_ring(int cx, int cy, int r, int t, uint16_t c, int a);
```

a ring of radius r and width t (soft edges) at alpha a

#### `ui_text_c`

```c
void ui_text_c(const kfont_t *f, int cx, int base, const char *utf8, uint16_t col);
```

Text: one line, x = the centre (ui_text_c) or the left end (ui_text); base = the baseline. A line with Hebrew is laid out from the right. ui_text_w: the width in px. ui_text_fit: the largest of the fonts (big to small) whose width of the text is w or less (the last one if none).

#### `ui_text_w`

```c
int ui_text_w(const kfont_t *f, const char *utf8);
```

(The comment of the declarations above applies.)

#### `ui_text`

```c
void ui_text(const kfont_t *f, int x, int base, const char *utf8, uint16_t col);
```

(The comment of the declarations above applies.)

#### `ui_text_fit`

```c
const kfont_t *ui_text_fit(const kfont_t *const *fonts, int n, const char *utf8, int w);
```

(The comment of the declarations above applies.)

## System layer

### `sysui.h`

#### `sysui_ask`

```c
void sysui_ask(const char *title, const char *line, const char *yes, const char *no, int secs, void (*done)(int));
```

A question over any app (a TALKIE call): a title (UTF-8, for example a name), one line, two buttons; secs = 0: until an answer. done(1) = the first button, done(0) = the second, done(-1) = closed (sysui_ask_close, or the time). The app task only.

#### `sysui_ask_close`

```c
void sysui_ask_close(void);
```

(The comment of the declarations above applies.)

#### `sysui_active`

```c
bool sysui_active(void);
```

The layer is on the screen (a message, the locate sound or a question).

#### `sysui_panel_open`

```c
void sysui_panel_open(void);
```

the settings panel A pull down from the middle of the top edge (the zone and its guard: input.h) brings the panel down over any app: VOLUME and BRIGHTNESS (they change at once; the save comes at the close), RESUME and MENU (SETUP in the menu). On the Watcher a 600 ms hold of the wheel button also opens it (main.c). The grip (a small handle at the top middle) shows for 4 s when an app opens and after each close. While the panel shows, main.c freezes the app (no update, no render, its clock stops) or lets it run with no touches (app_t.run, a radio link). The app task only.

an app button opens the panel (it comes down in the next frames)

#### `sysui_panel_on`

```c
bool sysui_panel_on(void);
```

(The comment of the declarations above applies.)

the panel is on the screen (it moves, or it is open)

#### `sysui_panel_items`

```c
void sysui_panel_items(const pitems_t *set);
```

The app (in its enter(), or at any time): its items (NULL: none). An app change clears them (before the enter of the next app). The set must stay (a static const).

### `media.h`

#### `media_local`

```c
void media_local(const media_local_t *m);
```

The music of the open app (NULL: none). The record must stay (a static const).

## Music engine

### `music.h`

#### `g_music`

```c
extern music_t g_music;
```

(No comment in the header.)

#### `MUSIC_ROMAN`

```c
extern const char *const MUSIC_ROMAN[MUSIC_CHORDS];
```

(No comment in the header.)

#### `MUSIC_KEYS`

```c
extern const char *const MUSIC_KEYS[12];
```

(No comment in the header.)

#### `MUSIC_ARP_NAMES`

```c
extern const char *const MUSIC_ARP_NAMES[ARP_MODES];
```

(No comment in the header.)

#### `MUSIC_BEAT_NAMES`

```c
extern const char *const MUSIC_BEAT_NAMES[BEAT_MODES];
```

(No comment in the header.)

#### `music_start`

```c
void music_start(void);
```

Connect to / disconnect from the audio task.

#### `music_stop`

```c
void music_stop(void);
```

(The comment of the declarations above applies.)

#### `music_chord_name`

```c
void music_chord_name(int chord, int color, char *buf, int len);
```

Name of a chord in the current key with a colour, for example "Am7".

#### `music_loop_bars`

```c
int music_loop_bars(void);
```

Bars in the loop: up to the last bar that has a chord (1..MUSIC_SLOTS).

#### `music_loop_samples`

```c
uint32_t music_loop_samples(void);
```

Length of one loop in samples at the current tempo.

#### `music_export`

```c
void music_export(int16_t *buf, uint32_t n, midi_t *midi);
```

Export: record the next full loop from bar 1. The audio goes into buf (n samples, normally music_loop_samples()), the notes into midi (GM channels: 0 pad, 1 arpeggio, 2 bass, 9 drums). The app must start the playback.

#### `music_export_cancel`

```c
void music_export_cancel(void);
```

(The comment of the declarations above applies.)

#### `music_export_state`

```c
int music_export_state(void);
```

(The comment of the declarations above applies.)

### `midi_bg.h`

#### `midi_bg_init`

```c
void midi_bg_init(const bg_track_t *tracks, int n, int voices);
```

Start: the tracks (the table stays in memory), and the voices that the music can use.

#### `midi_bg_start`

```c
void midi_bg_start(void);
```

Connect to the audio tick and play. stop: the held notes fade in fade_ms and the music is quiet (the tick stays connected; midi_bg_start plays again from the phase).

#### `midi_bg_stop`

```c
void midi_bg_stop(int fade_ms);
```

(The comment of the declarations above applies.)

#### `midi_bg_end`

```c
void midi_bg_end(void);
```

Stop at once (a short fade), disconnect the audio tick and free all the track memory. Call it from the app task before the app goes. It waits about 30 ms for the audio task.

#### `midi_bg_load_ms`

```c
int midi_bg_load_ms(void);
```

The time (ms) of the last track load (the inflate and the decode), for the log.

#### `midi_bg_set_phase`

```c
void midi_bg_set_phase(int phase);
```

The playlist: the tracks of this phase, one after the other. The first call starts the first track of the phase (in its full part); a later call changes the track on a phrase line.

#### `midi_bg_hold`

```c
void midi_bg_hold(bool hold);
```

Keep the track that plays now (it loops), or go on with the playlist.

#### `midi_bg_volume`

```c
void midi_bg_volume(int vol);
```

0..100: the master volume (up to 600: a quiet piece louder; each layer of a note stops at 255). duck: a lower level (0..100 of the master) for ms, then back.

#### `midi_bg_duck`

```c
void midi_bg_duck(int level, int ms);
```

THE NOTES OVER 100 %: the highest note volume since the last call, percent of what a voice (or a drum) can play. Over 100 = a note was cut (its dynamics are lost): the volume of the piece is too high (the console `snd`, tests).

#### `midi_bg_service`

```c
void midi_bg_service(void);
```

Call from the app task each frame: it loads the next track before it is needed.

#### `midi_bg_state`

```c
void midi_bg_state(midi_bg_state_t *st);
```

(No comment in the header.)

#### `midi_bg_play_track`

```c
bool midi_bg_play_track(int i, float at, bool hold);
```

Tests and a jukebox: play track i from beat `at` (in the app task; it loads the track).

### `midifile.h`

#### `midifile_load`

```c
bool midifile_load(const char *path, int melody_ch, midi_song_t *out, char *err, int errlen);
```

(No comment in the header.)

#### `midifile_free`

```c
void midifile_free(midi_song_t *s);
```

(No comment in the header.)

#### `midifile_note_name`

```c
void midifile_note_name(int pitch, char *buf, int len);
```

A note name, for example "C#4" (buf: 5 bytes or more).

#### `midifile_read_notes`

```c
bool midifile_read_notes(const char *path, midi_notes_t *out, char *err, int errlen);
```

Read all the notes of a file. On an error: false, and err has the reason.

#### `midifile_notes_free`

```c
void midifile_notes_free(midi_notes_t *m);
```

The same from a file in memory (MIDI_BG: a file that the ROM inflate made).

### `drumkit.h`

#### `DRUM_NAMES`

```c
extern const char *const DRUM_NAMES[DK_COUNT];
```

short names, 5 letters or less

#### `KIT_NAMES`

```c
extern const char *const KIT_NAMES[KIT_COUNT];
```

(No comment in the header.)

#### `drum_voice`

```c
void drum_voice(int kit, int drum, int vel, int tune, uint32_t delay);
```

vel 1..127. tune: semitones up or down (0 = normal). drum_voice: only from an audio tick callback; delay = samples from the block start.

#### `drum_play`

```c
void drum_play(int kit, int drum, int vel, int tune);
```

drum_play: from any task (through the audio queue).

#### `drum_gm_note`

```c
int drum_gm_note(int drum);
```

General MIDI note (channel 10) of a drum, for the MIDI export.

### `instr.h`

#### `instr_from_gm`

```c
int instr_from_gm(int prog, float mean_pitch);
```

A STUDIO instrument for a General MIDI program, from the program and the mean pitch of the channel (a low piano part becomes SUB BASS).

#### `instr_gm_drum`

```c
int instr_gm_drum(int note);
```

A drum of drumkit.h (DK_*) for a General MIDI drum note (channel 10).

#### `instr_gm`

```c
int instr_gm(int instr);
```

The General MIDI program of an instrument (for the MIDI export).

#### `instr_play`

```c
int instr_play(int instr, int midi, uint32_t delay, uint32_t dur, int vol, int tone, int max_layers, uint8_t group,
               bool short_perc, bool from_tick, uint32_t *len);
```

Play a note of an instrument. delay and dur in samples; vol 0..100; tone 0..100 (dark .. bright); max_layers 1..3; group: the voice group (audio_release_group). short_perc: a percussive instrument decays in its note length + 250 ms, not in its full decay (a fast part then does not hold many voices). from_tick: true in an audio tick callback (audio_voice), false from another task (audio_play). Returns the voices that it started, and *len (if not NULL) gets their length in samples. the highest layer volume of a note since the last call (percent; over 100 = a note was cut at the voice: tests)

## MIDI ports

### `usb_midi.h`

#### `usb_midi_open`

```c
void usb_midi_open(void);
```

(No comment in the header.)

#### `usb_midi_close`

```c
void usb_midi_close(void);
```

(No comment in the header.)

#### `usb_midi_state`

```c
um_state_t usb_midi_state(void);
```

(No comment in the header.)

#### `usb_midi_send`

```c
bool usb_midi_send(const uint8_t *msg, int len);
```

Send one channel message (2 or 3 bytes). Returns false if it is dropped (no link, or full).

#### `usb_midi_poll`

```c
void usb_midi_poll(void);
```

Read the messages from the computer (the MIDI clock). Call once per frame.

#### `usb_midi_sent`

```c
uint32_t usb_midi_sent(void);
```

(The comment of the declarations above applies.)

#### `usb_midi_clock_bpm`

```c
float usb_midi_clock_bpm(void);
```

The MIDI clock from the computer: the tempo in BPM, or 0 when no clock came in the last second. usb_midi_starts() counts Start and Continue messages.

#### `usb_midi_starts`

```c
uint32_t usb_midi_starts(void);
```

(The comment of the declarations above applies.)

### `ble_midi.h`

#### `ble_midi_open`

```c
void ble_midi_open(void);
```

The app opens and closes the MIDI device (start the stack, advertise as MIDI).

#### `ble_midi_close`

```c
void ble_midi_close(void);
```

(The comment of the declarations above applies.)

#### `ble_midi_state`

```c
bm_state_t ble_midi_state(void);
```

(The comment of the declarations above applies.)

#### `ble_midi_name`

```c
const char *ble_midi_name(void);
```

(The comment of the declarations above applies.)

the name that the computer shows

#### `ble_midi_peer`

```c
void ble_midi_peer(char *buf, int len);
```

(The comment of the declarations above applies.)

the address of the other side ("" if none)

#### `ble_midi_mtu` *(only: lcd349, tab5)*

```c
int ble_midi_mtu(void);
```

(The comment of the declarations above applies.)

the ATT MTU of the link (23 if none)

#### `ble_midi_disconnect`

```c
void ble_midi_disconnect(void);
```

(The comment of the declarations above applies.)

end the connection (for example a gamepad host)

#### `ble_midi_send`

```c
bool ble_midi_send(const uint8_t *msg, int len, uint32_t t_ms);
```

Queue one message (2 or 3 bytes: a channel message) with its time (ms, any clock that counts up). When the queue is nearly full, a new message takes the place of the older message of the same controller (the newest value wins). Returns false if it is dropped.

#### `ble_midi_flush`

```c
void ble_midi_flush(void);
```

Send the queued messages (call once per frame). Several messages go into one packet.

#### `ble_midi_sent`

```c
uint32_t ble_midi_sent(void);
```

(The comment of the declarations above applies.)

messages sent

#### `ble_midi_received` *(only: lcd349, tab5)*

```c
uint32_t ble_midi_received(void);
```

(The comment of the declarations above applies.)

messages received

#### `ble_midi_clock_bpm`

```c
float ble_midi_clock_bpm(void);
```

MIDI clock from the other side: the tempo in BPM, or 0 when no clock came in the last second. ble_midi_starts() counts Start and Continue messages (to align the beat).

#### `ble_midi_starts`

```c
uint32_t ble_midi_starts(void);
```

(The comment of the declarations above applies.)

## Bluetooth gamepad

### `bt_pad.h`

#### `bt_pad_start`

```c
bool bt_pad_start(void);
```

Start the stack and advertise (from the app task). Returns false on an error. The open app holds the stack.

#### `bt_pad_state`

```c
pad_state_t bt_pad_state(void);
```

(The comment of the declarations above applies.)

#### `bt_pad_name`

```c
const char *bt_pad_name(void);
```

(The comment of the declarations above applies.)

the name the computer shows

#### `bt_pad_set_name`

```c
void bt_pad_set_name(const char *name);
```

Change the name (1..29 characters). Before the start, or at any time: then the board advertises with the new name. A computer that has the old name can keep it until it pairs again.

#### `bt_pad_send`

```c
void bt_pad_send(const pad_report_t *r);
```

Send the state to the computer. It sends only changes, and repeats the state each 200 ms. Safe to call each frame.

#### `bt_pad_sent`

```c
uint32_t bt_pad_sent(void);
```

Reports sent since the start (for the screen).

#### `bt_pad_forget`

```c
void bt_pad_forget(void);
```

Forget all paired computers (a new pairing is necessary).

#### `bt_kbd_report`

```c
void bt_kbd_report(uint8_t mods, const uint8_t keys[6]);
```

the state of the keyboard: the modifiers and up to 6 keys (HID usage IDs: a = 0x04 .. z = 0x1D, 1 = 0x1E .. 0 = 0x27, ENTER 0x28, ESC 0x29, BACKSPACE 0x2A, TAB 0x2B, SPACE 0x2C, F1 = 0x3A .. F12 = 0x45, RIGHT 0x4F, LEFT 0x50, DOWN 0x51, UP 0x52, DELETE 0x4C, HOME 0x4A, END 0x4D, PAGE UP 0x4B, PAGE DOWN 0x4E). keys NULL = no key.

#### `bt_kbd_tap`

```c
void bt_kbd_tap(uint8_t mods, uint8_t key);
```

a press and a release of one key (with the modifiers)

#### `bt_kbd_type`

```c
int bt_kbd_type(const char *text);
```

type ASCII text with the keys of the US layout (the computer uses its own layout); returns the characters queued

#### `bt_kbd_leds`

```c
uint8_t bt_kbd_leds(void);
```

the LEDs that the computer sets: NUM LOCK 1, CAPS LOCK 2, SCROLL LOCK 4

#### `bt_media_tap`

```c
void bt_media_tap(uint16_t usage);
```

a press and a release of a media key (consumer usage: PLAY/PAUSE 0xCD, NEXT 0xB5, PREVIOUS 0xB6, MUTE 0xE2, VOLUME UP 0xE9, VOLUME DOWN 0xEA)

#### `bt_mouse_move`

```c
void bt_mouse_move(int dx, int dy, int wheel);
```

the mouse: relative motion (it adds up and goes out each 8 ms), the buttons (bit 0 left, 1 right, 2 middle)

#### `bt_mouse_buttons`

```c
void bt_mouse_buttons(uint8_t buttons);
```

(The comment of the declarations above applies.)

#### `bt_pad_boot`

```c
bool bt_pad_boot(void);
```

true: the computer uses the boot protocol (a BIOS): only the keyboard and the mouse work then

### `pad_config.h`

#### `pad_config_load`

```c
void pad_config_load(void);
```

NVS -> memory (call it at the app init). Missing or bad values get the defaults.

#### `pad_profile`

```c
const pad_profile_t *pad_profile(int i);
```

(The comment of the declarations above applies.)

the profile i (0 .. PAD_PROFILES - 1)

#### `pad_active`

```c
int pad_active(void);
```

(The comment of the declarations above applies.)

the active profile

#### `pad_set_active`

```c
void pad_set_active(int i);
```

(The comment of the declarations above applies.)

saves to NVS (the app opens with it the next time)

#### `pad_set_move_style`

```c
void pad_set_move_style(int style);
```

(The comment of the declarations above applies.)

the MOVE style of the active profile; saves to NVS

#### `pad_config_version`

```c
uint32_t pad_config_version(void);
```

(The comment of the declarations above applies.)

+1 for each change

#### `pad_cal_take`

```c
bool pad_cal_take(void);
```

The requests of the console for GAMEPAD: "padcal" (start a calibration: true one time for each request) and "padlog N" (the live values in the log until this time, ms of esp_timer; 0 = none).

#### `pad_log_until`

```c
int64_t pad_log_until(void);
```

(The comment of the declarations above applies.)

## Bluetooth service of an app

### `gatt.h`

#### `tfn_gatt_on_write` *(only: am175, f318)*

```c
bool tfn_gatt_on_write(void (*cb)(const uint8_t *d, int n));
```

The writes of the phone to rx: cb(data, n) runs on the task of the Bluetooth host for each write (n: 1 .. 512). Copy the data and return quickly (no wait, no draw). NULL: no more calls. false: no service for this app.

#### `tfn_gatt_notify` *(only: am175, f318)*

```c
int tfn_gatt_notify(const uint8_t *d, int n);
```

Send n bytes to the phone (a notification of tx): 0 = sent to the radio, < 0 = TFN_GATT_E_*.

#### `tfn_gatt_connected` *(only: am175, f318)*

```c
bool tfn_gatt_connected(void);
```

A central uses the service (it subscribed to tx, or wrote to rx), and is still connected.

#### `tfn_gatt_mtu` *(only: am175, f318)*

```c
int tfn_gatt_mtu(void);
```

The ATT MTU of that link (a notification has at most MTU - 3 bytes); 0 = no central.

#### `tfn_gatt_rssi` *(only: am175, f318)*

```c
int8_t tfn_gatt_rssi(void);
```

The signal of that central in dBm; 127 = no central (or not known).

#### `tfn_gatt_adv_data` *(only: am175, f318)*

```c
void tfn_gatt_adv_data(const uint8_t *d, int n);
```

The manufacturer data of the advertising (company 0xFFFF): up to 10 bytes (more are cut; n 0 = none). It stays until the next call or the restart of the board, also after the app closes.

#### `tfn_gatt_busy` *(only: am175, f318)*

```c
const char *tfn_gatt_busy(void);
```

NULL, or why a central cannot connect now: "max connections" (all the links of the board are in use), "radio busy" (an app has the radio as a gamepad), "bluetooth off" (the stack did not start), "no service" (not the open app).

## Network and radio

### `net.h`

#### `net_online`

```c
bool net_online(void);
```

true: there is a way to the internet now (cheap: call it in each frame)

### `wifi.h`

#### `wifi_state`

```c
wifi_state_t wifi_state(void);
```

(No comment in the header.)

#### `wifi_ip`

```c
const char *wifi_ip(void);
```

"" if not connected

#### `wifi_hotspot_ssid`

```c
const char *wifi_hotspot_ssid(void);
```

for example "G-OS-2F95"

#### `wifi_web_ip`

```c
const char *wifi_web_ip(void);
```

The address of the web page for the screens: the WiFi address, else the hotspot address, else NULL (no web page now).

#### `wifi_scan_aps`

```c
bool wifi_scan_aps(void (*cb)(const wifi_ap_seen_t *ap, int n), int after_ms);
```

THE ACCESS POINT SCAN OF AN APP (ABI rev 40, the permission wifi.scan), as an event: no task and no poll in the app. The firmware starts one short scan of the 2.4 GHz channels after_ms ms from now (a one-shot timer): active, at most 120 ms on each channel, back on the channel of the router between two channels, so the connection of the board and its web server keep working (about 2.3 s for the 13 channels). At the end of the scan the firmware calls cb on the app task (before update()) with each access point heard (one record for each BSSID, the hidden ones too), at most WIFI_APS_MAX, in the order of the driver. n = -1: no scan was possible now (the WiFi is off or connects, the board scans for itself, a capture runs): call again later. The records are valid until cb returns. To scan again, call wifi_scan_aps() again (also from cb). A new call replaces the call that waits; cb NULL stops (a scan that runs ends unseen). The callback goes when the app closes. false = no WiFi in this firmware (cb is never called).

### `link.h`

#### `link_start`

```c
bool link_start(void);
```

Start ESP-NOW (it starts the WiFi driver if it is off). Returns true when the link is ready. While the link is on, the WiFi power save is off, so that broadcasts come in fast.

#### `link_stop`

```c
void link_stop(void);
```

Stop ESP-NOW and put the WiFi power save back.

#### `link_send`

```c
bool link_send(uint8_t app, uint8_t kind, const void *data, int len);
```

Send a broadcast. Returns false if the link is off or the data is too long.

#### `link_recv`

```c
bool link_recv(link_msg_t *m);
```

The next received packet (no wait). Returns false if there is none.

#### `link_set_channel`

```c
bool link_set_channel(int ch);
```

The link finds the channel of the other board by itself: this call changes nothing (an app of an older firmware searched with it). Returns false if the link is off or ch is not 1..13.

#### `link_channel`

```c
int link_channel(void);
```

The WiFi channel now (0 = not known), and the MAC address of this board.

#### `link_my_mac`

```c
void link_my_mac(uint8_t mac[6]);
```

(The comment of the declarations above applies.)

#### `link_raw_open`

```c
bool link_raw_open(uint8_t magic0, uint8_t magic1);
```

Start the link (link_start) and take the frames that start with these 2 bytes into a queue. False: no radio.

#### `link_raw_close`

```c
void link_raw_close(void);
```

Stop the raw frames and the link (link_stop)

#### `link_raw_send`

```c
bool link_raw_send(const uint8_t *mac, const void *data, int len);
```

Send one raw frame: mac = NULL is a broadcast, else a unicast (the radio sends it again when no ACK comes).

#### `link_raw_recv`

```c
bool link_raw_recv(link_raw_t *m);
```

The next raw frame (no wait). False: none.

#### `link_quiet`

```c
void link_quiet(bool quiet);
```

QUIET (TALKIE with the screen off, no voice, the friend on the LAN / VPN): the WiFi power save comes back while the link is on; the LAN copy of each packet carries the link (an ESP-NOW packet can come late or not at all). link_start() and link_stop() end it.

### `friends.h`

#### `friends_count`

```c
int friends_count(void);
```

the number of friends

#### `friends_get`

```c
const friend_t *friends_get(int i);
```

the friend i (0 .. friends_count() - 1)

#### `friends_choose`

```c
void friends_choose(int i);
```

The friend for the next game (-1 = any friend that is near; FRIENDS_NOBODY = nobody yet: an app pairs only after a tap or a call)

#### `friends_chosen`

```c
int friends_chosen(void);
```

(The comment of the declarations above applies.)

#### `friends_find`

```c
int friends_find(const uint8_t mac[6]);
```

the index, or -1

#### `friends_beacon`

```c
void friends_beacon(int64_t now);
```

a lobby, each frame: sends the name beacon (each 1 s)

#### `friends_invite`

```c
void friends_invite(int64_t now);
```

a lobby that waits for a friend (2 BOARDS, an invite, an open table), each frame: the friends on the LAN and the VPN that have not got this app open get a notice "<name> WANTS TO PLAY WITH YOU" (lan.c; at most one for each friend and app in 90 s). A tap on it opens the app with the argument "friends" (app_launch_arg()).

#### `friends_hello_list`

```c
int friends_hello_list(uint8_t *out);
```

The HELLO of a lobby: the boards that this board accepts now ({n, n MACs}; n = 0 while the user must pick a friend). A board pairs only when the HELLO of the other board has its MAC. At most 8 MACs (the buffers of the app files): the friends in the game first, then the others.

returns the bytes

#### `friends_hello_ok`

```c
bool friends_hello_ok(const uint8_t *list, int len);
```

(The comment of the declarations above applies.)

#### `friends_name_of`

```c
const char *friends_name_of(const uint8_t mac[6]);
```

The name of a board for the screen: a friend's name, else "A BOARD"

### `net2.h`

#### `net2_open`

```c
void net2_open(uint8_t app_id, uint16_t info);
```

The app opens the lobby (app_id: one letter for each game; info: a number for the other board, for example the screen width) and closes the link (BYE when it is paired).

#### `net2_close`

```c
void net2_close(void);
```

(The comment of the declarations above applies.)

#### `net2_role`

```c
n2_role_t net2_role(void);
```

(The comment of the declarations above applies.)

#### `net2_poll`

```c
n2_event_t net2_poll(int64_t now, n2_rx_fn rx, n2_ev_fn ev);
```

Once per frame, before the game logic. Returns an event: paired, lost, or "the other board is in the lobby again" (it left the game: the app goes to its title or its start).

#### `net2_send_state`

```c
void net2_send_state(const void *data, int len, int64_t now);
```

HOST: the state of this frame (at most N2_STATE_MAX bytes); the events go with it.

#### `net2_send`

```c
void net2_send(uint8_t kind, const void *data, int len);
```

CLIENT: an input packet of the app (kind >= N2_K_APP).

#### `net2_local_ms`

```c
int64_t net2_local_ms(int64_t host_ms);
```

CLIENT: a time of the HOST in the local time (the same view: a state shows the HOST time when it came).

#### `net2_rec`

```c
void net2_rec(bool on);
```

HOST: the effects. While recording is on (in a game), each event goes to the CLIENT.

#### `net2_ev`

```c
void net2_ev(const uint8_t *b, int n);
```

(The comment of the declarations above applies.)

an event of the app: b[0] = its type (>= 16), n <= 24

#### `net2_sfx`

```c
void net2_sfx(sfx_t id);
```

(The comment of the declarations above applies.)

play here, and on the CLIENT

#### `net2_duo_send`

```c
void net2_duo_send(const duo_btn_t *mine);
```

The button of the other board in the 2-button games (duo.h). CLIENT: send the button of this board (each frame). HOST: put it into b (after duo_poll; b->cpu must be true, so that duo_poll does not read the touch for it).

#### `net2_duo_feed`

```c
void net2_duo_feed(duo_btn_t *b, int64_t now);
```

(The comment of the declarations above applies.)

#### `net2_draw_lobby`

```c
void net2_draw_lobby(const char *game);
```

Drawing (gfx): the lobby box and the message of a lost link (3 s).

#### `net2_lobby_tap`

```c
bool net2_lobby_tap(int x, int y);
```

A tap in the lobby: true if it chose a friend (the app then does nothing more with it).

#### `net2_lobby_accept`

```c
bool net2_lobby_accept(const uint8_t mac[6]);
```

For the own lobbies of PONG and FIGHT: may this board pair with mac now (the friend rule), and has the user a choice now (a friend, or the ADD badge of a new board; then net2_draw_lobby shows it)? Their lobbies also send the name beacon (friends_beacon).

#### `net2_lobby_choosing`

```c
bool net2_lobby_choosing(void);
```

(The comment of the declarations above applies.)

#### `net2_draw_lost`

```c
void net2_draw_lost(int64_t now);
```

(The comment of the declarations above applies.)

#### `net2_failed`

```c
bool net2_failed(void);
```

the radio did not start

#### `net2_peer`

```c
const uint8_t *net2_peer(void);
```

The MAC of the other board (while paired).

### `duo.h`

#### `duo_set_local`

```c
void duo_set_local(int p);
```

2 BOARDS: player p is this board, and both end buttons are its button (-1: the usual two players on one board). The other player gets its button from the radio (cpu = true).

#### `duo_reset`

```c
void duo_reset(duo_btn_t b[2], int64_t now);
```

At enter and at a new game: forget old presses. Keeps the cpu flags.

#### `duo_poll`

```c
void duo_poll(duo_btn_t b[2], int64_t now);
```

Once per frame, before the game logic.

#### `duo_cpu_press`

```c
void duo_cpu_press(duo_btn_t *b, int64_t now);
```

For a cpu player (call from update, before the game logic reads the button).

#### `duo_cpu_release`

```c
void duo_cpu_release(duo_btn_t *b, int64_t now);
```

(The comment of the declarations above applies.)

#### `duo_color`

```c
uint16_t duo_color(int player, int v);
```

Player colours: v = brightness 0..255.

#### `duo_draw_button`

```c
void duo_draw_button(int player, const duo_btn_t *b, const char *label, float glow);
```

A default end button: glow 0..1 (for example the power of a charge), label under it.

#### `duo_draw_net`

```c
void duo_draw_net(int local, const duo_btn_t *b, const char *label, float glow);
```

2 BOARDS: both end buttons of this board are the button of its player (local): both in its colour

#### `duo_multitouch`

```c
bool duo_multitouch(void);
```

True if the panel has shown that it sees two fingers at once. If not, the games tell the waiting player to lift the thumb.

### `duel.h`

#### `duel_open`

```c
void duel_open(uint8_t app);
```

the game opens (the link starts)

#### `duel_close`

```c
void duel_close(void);
```

the game closes (BYE, the link stops)

#### `duel_leave`

```c
void duel_leave(void);
```

the game closes, a standing match waits (no BYE)

#### `duel_invite`

```c
void duel_invite(void);
```

this board invites: its friends see it in their list

#### `duel_join`

```c
void duel_join(const uint8_t mac[6]);
```

join the invite of that friend

#### `duel_stop`

```c
void duel_stop(void);
```

the end of a match, or no more invite (BYE)

#### `duel_keep`

```c
void duel_keep(bool on);
```

a standing match (see above)

#### `duel_rejoin`

```c
void duel_rejoin(const uint8_t peer[6], uint32_t id);
```

back to the standing match id with that board (keep on)

#### `duel_poll`

```c
void duel_poll(int64_t now_ms);
```

each frame: the packets, the sends again, the time out

#### `duel_state`

```c
int duel_state(void);
```

DUEL_*

#### `duel_host`

```c
bool duel_host(void);
```

this board invited (in the match: it is the host)

#### `duel_peer`

```c
const uint8_t *duel_peer(void);
```

the other board

#### `duel_seed`

```c
uint32_t duel_seed(void);
```

the number of the match (the host makes it)

#### `duel_invites`

```c
int duel_invites(uint8_t mac[][6], int max);
```

the friends that invite this board now

#### `duel_send`

```c
bool duel_send(const void *data, int len);
```

false: the queue is full or the match is not on

#### `duel_recv`

```c
bool duel_recv(void *data, int *len);
```

the next message in order

#### `duel_fresh`

```c
bool duel_fresh(void);
```

true once after each time the line comes on (the app syncs then)

#### `duel_asked`

```c
bool duel_asked(uint8_t mac[6], uint32_t *id);
```

a friend wants back a match that this board has not now (once)

#### `duel_say_ended`

```c
void duel_say_ended(const uint8_t mac[6], uint32_t id, uint8_t why);
```

tell it: that match ended (why: app value)

#### `duel_ended`

```c
int duel_ended(void);
```

the standing match ended on the other board: its why + 1 (0: no)

### `ha.h`

#### `ha_items`

```c
int ha_items(ha_item_t *out, int max);
```

url: "" keeps it; token: "" keeps it. Returns false for a bad address.

a copy; returns how many

#### `ha_ready`

```c
bool ha_ready(void);
```

(The comment of the declarations above applies.)

an address and a token

#### `ha_template`

```c
int ha_template(const char *tpl, char *out, int max);
```

The calls. They return the HTTP status (200 = good) or -1 (no connection); out gets the body (cut at max - 1).

POST /api/template

#### `ha_call`

```c
int ha_call(const char *domain, const char *service, const char *entity, const char *extra_json);
```

(The comment of the declarations above applies.)

### `lan.h`

#### `lan_peers`

```c
int lan_peers(lan_peer_t *out, int max);
```

The boards on the LAN now (not this one). Returns how many.

### `walkie.h`

#### `walkie_call_take_answer`

```c
int walkie_call_take_answer(void);
```

The board that answered: the friend to pair with (the app takes it each frame while it waits; -1 = none).

#### `walkie_state_set`

```c
void walkie_state_set(const walkie_state_t *st);
```

The app gives its state to the OS each frame (NULL when it leaves): a call from another board gets BUSY while the boards are paired, and the web page of the board shows it.

#### `walkie_web_take`

```c
int walkie_web_take(int which);
```

A switch request of the web page of the board: which = 0 (I HEAR THEM) or 1 (THEY HEAR ME). Returns -1 (no request), 0 (off) or 1 (on); the request goes when the app takes it.

#### `web_audio_active`

```c
bool web_audio_active(void);
```

A browser listens to this board or talked in the last 2 s (TALKIE keeps its voice at the start; main.c keeps the speaker and the radio on while the screen is off).

## Drawing modules

### `qr.h`

#### `qr_draw`

```c
int qr_draw(int x, int y, int px, const char *text);
```

QR codes on the screen (for example: join the hotspot, open the web page). Draw the code of text at (x, y): each module is px x px pixels, with a white border of 2 modules. Returns the side in pixels (0 = the text is too long). The code is kept for the same text, so a call each frame is cheap.

#### `qr_side`

```c
int qr_side(int px, const char *text);
```

The side in pixels, with no drawing (0 = the text is too long).

## Network and data modules

### `tfnet.h`

#### `tn_url_parse`

```c
bool tn_url_parse(const char *url, tn_url_t *u);
```

"http://host[:port]/path" or "https://..."; false = not a URL that tfnet can open

#### `tn_tr_open`

```c
void *tn_tr_open(const tn_url_t *u, int timeout_ms, volatile bool *cancel, int *err);
```

the transport (the socket, the TLS): tfnet.c on the board; a PC test gives its own (TN_FAKE)

#### `tn_tr_read`

```c
int tn_tr_read(void *t, void *b, int n, int timeout_ms);
```

(The comment of the declarations above applies.)

#### `tn_tr_write`

```c
int tn_tr_write(void *t, const void *b, int n);
```

(The comment of the declarations above applies.)

#### `tn_tr_close`

```c
void tn_tr_close(void *t);
```

(The comment of the declarations above applies.)

#### `tn_open`

```c
tn_conn_t *tn_open(const tn_url_t *u, int timeout_ms, volatile bool *cancel, int *err);
```

A connection to the host of u (TLS with the roots when u->tls). NULL = an error (*err = TN_E*).

#### `tn_write`

```c
int tn_write(tn_conn_t *c, const void *b, int n);
```

(The comment of the declarations above applies.)

#### `tn_read`

```c
int tn_read(tn_conn_t *c, void *b, int n, int timeout_ms);
```

Up to n bytes: > 0 = the bytes, 0 = the server closed, TN_ETIME = nothing in timeout_ms, < 0 = an error.

#### `tn_close`

```c
void tn_close(tn_conn_t *c);
```

(The comment of the declarations above applies.)

#### `tn_request`

```c
tn_conn_t *tn_request(const char *url, const char *extra, tn_head_t *h, int timeout_ms, volatile bool *cancel, int *err,
                      char *final);
```

A GET of url: the request, the head, the redirects (5 at most). extra: more lines of the request ("Icy-MetaData: 1\r\n") or NULL. The connection is then at the start of the body (NULL = an error, *err). The last URL (after the redirects) goes to final when it is not NULL (512 bytes).

#### `tn_get`

```c
int tn_get(const char *url, char *buf, int max, int timeout_ms, volatile bool *cancel, int *status);
```

The whole body of a GET into buf (a 0 at its end; a chunked body too). The length, or TN_E* (TN_EFULL: more than max - 1 bytes). *status = the HTTP status (NULL: not needed).

#### `tn_fetch`

```c
int tn_fetch(const char *method, const char *url, const char *extra, const void *body, int nbody, char *buf, int max,
             int timeout_ms, volatile bool *cancel, int *status);
```

The same with a method ("POST", "GET" ...), the extra lines of the head ("Authorization: ...\r\n"; a User-Agent line there takes the place of the one of tfnet) and a body (NULL: none; with a body: Content-Length)

#### `tn_fetch_ca`

```c
int tn_fetch_ca(const char *roots, const char *method, const char *url, const char *extra, const void *body, int nbody,
                char *buf, int max, int timeout_ms, volatile bool *cancel, int *status);
```

The same as tn_fetch, with the root certificates of the app for the TLS links (roots: as tn_url_t.roots; NULL = the bundle). The redirects use the same roots.

#### `tn_err_name`

```c
const char *tn_err_name(int err);
```

A short name of an error, for the screen (English)

#### `tn_js_root`

```c
tn_js_t tn_js_root(const char *s, int n);
```

the JSON reader It reads the text in place (no copy). A "span" is the value of a key: from its first character to the end of the value. The keys are searched only in the object that is given (not in the objects inside it).

#### `tn_js_key`

```c
tn_js_t tn_js_key(tn_js_t o, const char *key);
```

The value of key in the object o ({...}); .p = NULL when it is not there

#### `tn_js_at`

```c
tn_js_t tn_js_at(tn_js_t a, int i);
```

The element i of an array; .p = NULL when it is not there

#### `tn_js_len`

```c
int tn_js_len(tn_js_t a);
```

(The comment of the declarations above applies.)

the elements of an array

#### `tn_js_ok`

```c
bool tn_js_ok(tn_js_t v);
```

(The comment of the declarations above applies.)

a value that is there and is not null

#### `tn_js_num`

```c
double tn_js_num(tn_js_t v, double def);
```

(The comment of the declarations above applies.)

#### `tn_js_str`

```c
bool tn_js_str(tn_js_t v, char *out, int max);
```

A string value into out (UTF-8, the escapes \" \\ \/ \n \uXXXX done); false = not a string

#### `tn_js_text`

```c
bool tn_js_text(tn_js_t v, char *out, int max);
```

The same, with the line breaks (\n) kept (a text, not a name)

#### `tn_js_nums`

```c
int tn_js_nums(tn_js_t a, float *out, int max);
```

An array of numbers into out (null = NAN); the count

#### `tn_js_ints`

```c
int tn_js_ints(tn_js_t a, int64_t *out, int max);
```

The same, for whole numbers (a unix time) (null = 0)

#### `tn_js_first`

```c
tn_js_t tn_js_first(tn_js_t v);
```

The step to the next element of an array or an object: the first value inside v, and the value after it

#### `tn_js_next`

```c
tn_js_t tn_js_next(tn_js_t v, tn_js_t cur);
```

(The comment of the declarations above applies.)

## Other: alarm.h

### `alarm.h`

#### `timer_get`

```c
int timer_get(ctimer_t *out, int max);
```

THE TIMERS (CLOCK > TIMER): up to TIMER_MAX count-downs. They ring as the alarms (the RING screen of CLOCK, also in another app or with the screen off); alarm_ringing() gives ALARM_MAX + the timer for a timer. They count on the clock of the board since its start (not the time of day), so they are not saved: a restart clears them.

the timers (always TIMER_MAX; a free one has state TIMER_FREE)

#### `timer_set`

```c
bool timer_set(const ctimer_t *t, int n);
```

(The comment of the declarations above applies.)

all the timers (n <= TIMER_MAX; the others turn free)

#### `alarm_get`

```c
int alarm_get(alarm_t *out, int max);
```

the alarms (the count)

#### `alarm_set`

```c
bool alarm_set(const alarm_t *a, int n);
```

all the alarms (saved at once)

#### `alarm_tz_get`

```c
void alarm_tz_get(char *out, int max);
```

the home zone, a POSIX TZ text ("IST-2IDT,M3.4.4/26,M10.5.0")

#### `alarm_tz_set`

```c
bool alarm_tz_set(const char *posix);
```

set and save the home zone (false = a bad or too long text)

#### `alarm_ringing`

```c
int alarm_ringing(void);
```

the alarm that rings now (its index), -1 = none

#### `alarm_stop`

```c
void alarm_stop(void);
```

stop (a once alarm turns off; a timer stays DONE)

#### `alarm_snooze`

```c
void alarm_snooze(void);
```

stop, and ring again after its snooze minutes (a timer: 1 minute more)

#### `alarm_next`

```c
int64_t alarm_next(int *idx);
```

the next ring (epoch s; a snooze too), 0 = none

#### `alarm_preview`

```c
void alarm_preview(int sound, int vol);
```

play a sound once (the edit page of CLOCK)

#### `clock_time_ok`

```c
bool clock_time_ok(void);
```

the board knows the time (the network or the clock chip)

#### `clock_sync`

```c
void clock_sync(void);
```

start SNTP (once; the time comes when the WiFi is up)

#### `clock_source`

```c
int clock_source(void);
```

0 none, 1 the clock chip, 2 the network

## Other: ble_scan.h

### `ble_scan.h`

#### `ble_scan_start`

```c
bool ble_scan_start(const char *name_prefix);
```

Start the scan. name_prefix: keep only the devices with a name that starts with it (NULL or "": all). The list starts empty. false = no Bluetooth on this board, or too little internal RAM for the start of the stack.

#### `ble_scan_stop`

```c
void ble_scan_stop(void);
```

Stop the scan (and the BLE stack when nothing else uses it: its internal RAM comes back).

#### `ble_scan_on`

```c
bool ble_scan_on(void);
```

The scan runs.

#### `ble_scan_get`

```c
int ble_scan_get(ble_seen_t *out, int max);
```

Copy the list (at most max devices) into out: returns the number of devices.

#### `ble_scan_on_adv`

```c
bool ble_scan_on_adv(void (*cb)(const ble_adv_t *a));
```

Set the callback of the raw reports (NULL: off; the queue is emptied). false = no Bluetooth on this board, or no memory for the queue (PSRAM).

## Other: companion.h

### `companion.h`

#### `comp_open`

```c
bool comp_open(void);
```

Start the radio frames of the companions (ESP-NOW on the channel of the WiFi network) and read the paired list. False: no radio.

#### `comp_poll`

```c
void comp_poll(void);
```

Each frame of the app: the received frames, the retries, the pings (it also sounds a change: a companion comes online = rising notes, goes offline = a low falling note)

#### `comp_close`

```c
void comp_close(void);
```

Stop the radio (the list is saved)

#### `comp_my_name`

```c
const char *comp_my_name(void);
```

The name of this board for a pairing ("G-OS 1A2B")

#### `comp_with_role`

```c
int comp_with_role(int role, int *pin);
```

The first companion that has a module of this role in its wiring (TC_R_*), online first; -1: none. *pin = its GPIO.

#### `comp_fw_start`

```c
bool comp_fw_start(const char *target, bool image);
```

THE FIRMWARE OF THE COMPANIONS IN THE STORE (the manager or the static store of this board): compfw/index.txt (a line "<target> <fw> <size> <sha256>" for each chip; a STORE key signs it: compfw/index.sig) and compfw/<target>.bin. A job in the background (one at a time): the index (*fw = the newest version for the target), and with image = true the file of the target into PSRAM (its size and its SHA-256 as the index says). target: "esp32", "esp32s3", "esp32c3", "esp32c6", "esp32s2". False: a job runs already.

#### `comp_fw_poll`

```c
int comp_fw_poll(int *fw, uint8_t **img, int *len, char *msg, int mlen);
```

0: the job runs; 1: done (*fw; with image: *img (free it with heap_caps_free) and *len); -1: msg has the fault

## Other: device_guard.h

### `device_guard.h`

#### `device_guard_setup_allowed`

```c
bool device_guard_setup_allowed(void);
```

true = this request may change an account (a protected board: only after an admin login)

#### `device_guard_accounts_read`

```c
int device_guard_accounts_read(char *out, size_t cap);
```

-2 means an ordinary build (use the app's existing storage). Other negative values fail closed. Account text is never returned to a generic file viewer.

#### `device_guard_accounts_write`

```c
int device_guard_accounts_write(const char *text, size_t len);
```

(The comment of the declarations above applies.)

#### `device_guard_setup_allowed`

```c
static inline bool device_guard_setup_allowed(void);
```

(The comment of the declarations above applies.)

#### `device_guard_accounts_read`

```c
static inline int device_guard_accounts_read(char *out, size_t cap);
```

(The comment of the declarations above applies.)

#### `device_guard_accounts_write`

```c
static inline int device_guard_accounts_write(const char *text, size_t len);
```

(The comment of the declarations above applies.)

## Other: haptic.h

### `haptic.h`

#### `haptic_play`

```c
void haptic_play(haptic_t h);
```

Play a pattern. A weaker pattern does not cut a stronger one that plays now.

#### `haptic_pulse`

```c
void haptic_pulse(int ms, int strength);
```

One pulse: ms 1..2000, strength 1..100 (a part of the strength that the user set)

#### `haptic_stop`

```c
void haptic_stop(void);
```

Stop the motor now.

#### `haptic_ready`

```c
bool haptic_ready(void);
```

true = the board has a motor and VIBRATION is not OFF

## Other: irdecode.h

### `irdecode.h`

#### `ird_slicer_init`

```c
void ird_slicer_init(ird_slicer_t *s, int min_pulse_us);
```

(No comment in the header.)

#### `ird_slicer_feed`

```c
void ird_slicer_feed(ird_slicer_t *s, const int32_t *d, int n, int64_t t_us);
```

The next level times; t_us = the time of the end of the last one

#### `ird_slicer_idle`

```c
void ird_slicer_idle(ird_slicer_t *s, int32_t quiet_us, int64_t t_us);
```

No edge for quiet_us and the line is a space: a frame in progress ends

#### `ird_slicer_pop`

```c
bool ird_slicer_pop(ird_slicer_t *s, ird_frame_t *out);
```

(The comment of the declarations above applies.)

#### `ird_decode`

```c
bool ird_decode(const int32_t *d, int n, bool raw_only, ird_code_t *c);
```

the decoders One frame: a known protocol, else the universal decoder, else UNKNOWN. raw_only: always UNKNOWN (the hash only). Returns false only for a frame with less than 3 level times (no code).

#### `ird_hash`

```c
uint32_t ird_hash(const int32_t *d, int n);
```

(The comment of the declarations above applies.)

#### `ird_name`

```c
const char *ird_name(int proto);
```

the text of a code

#### `ird_bit`

```c
int ird_bit(const ird_code_t *c, int i);
```

(The comment of the declarations above applies.)

#### `ird_raw_hex`

```c
void ird_raw_hex(const ird_code_t *c, char *out, int max);
```

The data as IRremote prints it (decodedRawData): the first bit on the air is bit 0 (the LSB first protocols) or the top bit (IRD_F_MSB); a code of more than 64 bits: 64-bit words, the first word first ("0x... 0x...")

#### `ird_binary`

```c
void ird_binary(const ird_code_t *c, char *out, int max);
```

The bits as 0/1 in the order on the air, in groups of 8

#### `ird_same`

```c
bool ird_same(const ird_code_t *a, const ird_code_t *b);
```

The same code: the same protocol, address, command and bits (the repeat flag and the toggle bit do not count)

#### `ird_has_fields`

```c
bool ird_has_fields(int proto);
```

A protocol with an address and a command (not the universal decoder, not UNKNOWN)

#### `ird_encode`

```c
int ird_encode(const ird_code_t *c, int32_t *out, int max);
```

the encoders (the IR LED, the demo and the tests) One frame of the code (no repeat frame, no gap after it). Returns the count of level times (0: UNKNOWN, or no room).

#### `ird_encode_press`

```c
int ird_encode_press(const ird_code_t *c, int32_t *out, int max);
```

One key press as a remote sends it: the frames of the protocol with their gaps (SONY 3 frames, DENON / SHARP the frame and the inverted frame, RC5 / RC6 the toggle bit as in c), the spaces between them as level times. Returns the count (0: UNKNOWN).

#### `ird_make`

```c
void ird_make(int proto, uint32_t address, uint32_t command, uint32_t extra, int nbits, ird_code_t *c);
```

A code of a protocol from its fields (the demo and the tests): the bits, the timing, the carrier

## Other: kbd.h

### `kbd.h`

#### `kbd_open`

```c
void kbd_open(const char *title, char *buf, int max, bool secret);
```

buf keeps the text (max - 1 characters). secret: show '*' until SHOW is on.

#### `kbd_set_ok_question`

```c
void kbd_set_ok_question(const char *q);
```

The question of OK (call it after kbd_open; the text is not copied). NULL: "USE THIS TEXT?". "": OK acts at once.

#### `kbd_set_hebrew`

```c
void kbd_set_hebrew(bool on);
```

The Hebrew letters on the SYM key (abc -> HEB -> #+=), and the keyboard opens with them (call it after kbd_open).

#### `kbd_input`

```c
int kbd_input(const input_event_t *ev);
```

Returns KBD_OK or KBD_CANCEL when the user is done (after YES on the question).

#### `kbd_wheel`

```c
int kbd_wheel(int steps, int presses);
```

The wheel (the Watcher): steps move the focus over the keys and the buttons; a push presses the key in focus. Returns as kbd_input().

#### `kbd_render`

```c
void kbd_render(int64_t now);
```

(The comment of the declarations above applies.)

#### `kbd_state`

```c
int kbd_state(void);
```

The state (for the tests and the callers): 0 = the keys, 1 = a finger on a key (its preview), 2 = the question of OK / CANCEL.

## Other: listen.h

### `listen.h`

#### `listen_offer`

```c
bool listen_offer(const listen_ops_t *ops);
```

the module (the watcher of TALK)

#### `listen_ready`

```c
bool listen_ready(void);
```

the apps

the ears are here (TALK is installed, its data is on the card)

#### `listen_start`

```c
bool listen_start(const char *brain);
```

Record from now until listen_stop (+ 0.4 s) or 10 s (start it when the finger goes down: no word start is lost). Then the text is made on the listen task. brain: NULL = text only; a TNY2 file = that brain also answers the text (listen_answer).

#### `listen_stop`

```c
void listen_stop(void);
```

(The comment of the declarations above applies.)

#### `listen_cancel`

```c
void listen_cancel(void);
```

(The comment of the declarations above applies.)

stop and drop all (no text)

#### `listen_state`

```c
int listen_state(void);
```

(The comment of the declarations above applies.)

LS_*

#### `listen_level`

```c
float listen_level(void);
```

(The comment of the declarations above applies.)

the level of the microphone now, 0..1 (while LS_REC)

#### `listen_text`

```c
void listen_text(char *out, int cap);
```

The results (LS_DONE): the heard text, the answer of the brain ("" with no brain). They stay until the next start.

#### `listen_answer`

```c
void listen_answer(char *out, int cap);
```

(The comment of the declarations above applies.)

#### `listen_ask`

```c
bool listen_ask(const char *brain, const char *text);
```

A brain answers a text with no speech (a typed text, a test): LS_THINK, then LS_DONE (listen_answer).

#### `listen_handler`

```c
void listen_handler(listen_handler_fn fn);
```

THE TALK KEY in an app: the handler gets the heard text and the code of the main brain ("@open chess", or a sentence) when it is not a command of the board. It gives true when it used it (no notice). NULL = none. An app sets it in its enter(); TFN OS clears it when the app closes.

## Other: notify.h

### `notify.h`

#### `tfn_notify`

```c
uint32_t tfn_notify(const char *title, const char *text, const char *link);
```

A store app (the ABI name, the permission class "notify"): a notice of the app that runs now.

#### `tfn_notify_alert`

```c
uint32_t tfn_notify_alert(const char *title, const char *text, const char *link, uint32_t flags);
```

AN ALERT (the permission class "sound.alert"): a notice, and what the flags ask. The flags act only when the user keeps the notices of the app ON (SETUP > NOTIFICATIONS; LIST ONLY and OFF stop them), also in DO NOT DISTURB: - TFN_NOTIFY_WAKE: the screen comes on (also from off), and a board with a motor vibrates (SETUP > VIBRATION); - TFN_NOTIFY_SOUND: the alert sound of the system, also with the sound off (not when the user turns SOUND of the app off); - TFN_NOTIFY_OPEN: the app opens with the link as its argument (app_launch_arg()); only from a watcher or its service (watch.h), and not when the app is open already. - TFN_NOTIFY_CALM: in DO NOT DISTURB there is no sound, and TFN_NOTIFY_WAKE acts only with TFN_NOTIFY_OPEN (somebody waits for an answer); no app opens over a game. The notice stays in the list. An app can send 30 alerts in an hour. Returns the id of the notice, or 0.

#### `tfn_notify_end`

```c
void tfn_notify_end(uint32_t id, uint32_t after_ms);
```

THE END OF A NOTICE: its matter is closed (a question has its answer, a download is ready), so it goes from the list by itself after after_ms (0 = now). id = the result of tfn_notify() or tfn_notify_alert(); only a notice of the same app.

## Other: rf_native.h

### `rf_native.h`

#### `rfn_available`

```c
bool rfn_available(void);
```

true: the chip has the native radio (all ESP32-S3 kinds; not the Tab5).

#### `rfn_radio_boot`

```c
bool rfn_radio_boot(void);
```

true: this start is a radio start.

#### `rfn_restart`

```c
void rfn_restart(bool radio, const char *app);
```

Restart: radio = true: a radio start that opens the app `app` (its name; NULL = the menu); false: a normal start.

#### `rfn_open`

```c
int rfn_open(const rfn_cfg_t *cfg);
```

The receiver: power, PHY calibration, the first setup.

#### `rfn_set`

```c
int rfn_set(const rfn_cfg_t *cfg, uint32_t *lo_actual);
```

A new setup; *lo_actual (can be NULL) = the real LO (the step of the PLL is about 458 Hz).

#### `rfn_tune`

```c
int rfn_tune(uint32_t lo_hz, uint32_t *lo_actual);
```

Only a new centre (the gain and the filter stay): the fast way for a sweep (a MHz that locked once: about 0.1 ms; a new MHz: the scan of the PLL, about 26 ms).

#### `rfn_capture`

```c
int rfn_capture(int16_t *iq, int n, uint8_t *gain_idx);
```

One capture of n pairs (1..RFN_MAX_PAIRS) into iq (2 * n values). *gain_idx (can be NULL) = the gain index of the samples. Returns n, or RFN_E_*.

#### `rfn_close`

```c
void rfn_close(void);
```

The receiver off.

#### `rfn_rate_hz`

```c
uint32_t rfn_rate_hz(int rate);
```

The sample rate of a rate value (pairs a second).

#### `rfn_error`

```c
const char *rfn_error(int e);
```

(The comment of the declarations above applies.)

## Other: rfdecode.h

### `rfdecode.h`

#### `rfd_slicer_init`

```c
void rfd_slicer_init(rfd_slicer_t *s, int min_pulse_us, int gap_us);
```

(No comment in the header.)

#### `rfd_slicer_feed`

```c
void rfd_slicer_feed(rfd_slicer_t *s, const int32_t *d, int n, int64_t t_us);
```

The next level times; t_us = the time of the end of the last one (for the time of a packet)

#### `rfd_slicer_idle`

```c
void rfd_slicer_idle(rfd_slicer_t *s, int32_t quiet_us, int64_t t_us);
```

The line is low with no edge for quiet_us: a packet in progress ends (its gap_after = quiet_us)

#### `rfd_slicer_pop`

```c
bool rfd_slicer_pop(rfd_slicer_t *s, rfd_packet_t *out);
```

(The comment of the declarations above applies.)

#### `rfd_rcswitch`

```c
bool rfd_rcswitch(const rfd_packet_t *p, rfd_code_t *c);
```

the decoders

#### `rfd_generic`

```c
bool rfd_generic(const rfd_packet_t *p, int force, rfd_code_t *c);
```

force: RFD_K_NONE = the coding that fits best; else RFD_K_PWM, RFD_K_PPM, RFD_K_MANCH or RFD_K_NRZ

#### `rfd_raw`

```c
void rfd_raw(const rfd_packet_t *p, rfd_code_t *c);
```

The clusters of the times only (no bits)

#### `rfd_decode`

```c
bool rfd_decode(const rfd_packet_t *p, int mode, int coding, rfd_code_t *c);
```

One packet in a mode (RFD_MODE_*); coding: as force of rfd_generic. Returns true for a code (RAW: always).

#### `rfd_kind_name`

```c
const char *rfd_kind_name(int kind);
```

the text of a code

#### `rfd_bit`

```c
int rfd_bit(const rfd_code_t *c, int i);
```

(The comment of the declarations above applies.)

#### `rfd_hex`

```c
void rfd_hex(const rfd_code_t *c, char *out, int max);
```

The bits as hex (the first bits fill the top of the first digit when nbits is not a multiple of 4: the value)

#### `rfd_dec`

```c
void rfd_dec(const rfd_code_t *c, char *out, int max);
```

The value as a decimal number (only when nbits <= 64; else "")

#### `rfd_binary`

```c
void rfd_binary(const rfd_code_t *c, char *out, int max);
```

The bits as 0/1 in groups of 4 (at most max - 1 characters)

#### `rfd_tristate`

```c
bool rfd_tristate(const rfd_code_t *c, char *out, int max);
```

The tri-state code of the PT2262 family (each bit pair: 00 = 0, 11 = 1, 01 = F); false when a pair is 10

#### `rfd_same`

```c
bool rfd_same(const rfd_code_t *a, const rfd_code_t *b);
```

The same code (the same kind, protocol and bits)

#### `rfd_enc_rcswitch`

```c
int rfd_enc_rcswitch(int proto, uint64_t value, int nbits, int pulse_us, int32_t *out, int max);
```

the encoders (the demo and the tests) One repeat of the code with its sync (RCSWITCH) or its reset gap (the others). Returns the count of level times.

#### `rfd_enc_pwm`

```c
int rfd_enc_pwm(const uint8_t *bits, int nbits, int t_short, int t_long, int gap_us, int32_t *out, int max);
```

(The comment of the declarations above applies.)

#### `rfd_enc_ppm`

```c
int rfd_enc_ppm(const uint8_t *bits, int nbits, int pulse, int g_short, int g_long, int gap_us, int32_t *out, int max);
```

(The comment of the declarations above applies.)

#### `rfd_enc_manch`

```c
int rfd_enc_manch(const uint8_t *bits, int nbits, int t_half, int gap_us, int32_t *out, int max);
```

(The comment of the declarations above applies.)

## Other: rfp_board.h

### `rfp_board.h`

#### `rfp_board_conn`

```c
const rfp_conn_t *rfp_board_conn(void);
```

The connector of this board kind

#### `rfp_board_ir`

```c
const rfp_conn_t *rfp_board_ir(void);
```

The connector of this board kind with the pins of the infrared modules (RFP_PAD_DATA = the IR receiver, RFP_PAD_TX = the IR LED)

#### `rfp_board_uart`

```c
const rfp_conn_t *rfp_board_uart(void);
```

The connector with the pins of a serial device: RFP_PAD_RX (data_gpio), RFP_PAD_TX (tx_gpio), RFP_PAD_GND

#### `rfp_board_i2c`

```c
const rfp_i2c_t *rfp_board_i2c(int i);
```

The I2C bus i of this board kind (0 = the bus of the system); NULL after the last one

## Other: rfpulse.h

### `rfpulse.h`

#### `rfp_enum`

```c
int rfp_enum(rfp_src_t *out, int max, bool tests);
```

The receivers of this board: the one on the data pin (when the board has a free pin), then the demo. tests = true: also the receivers of the tests. Returns the count.

#### `rfp_gpio`

```c
bool rfp_gpio(rfp_src_t *out);
```

(The comment of the declarations above applies.)

rfp_gpio.c: a receiver module on the data pin of this board (rfp_board.h)

#### `rfp_demo`

```c
bool rfp_demo(rfp_src_t *out);
```

(The comment of the declarations above applies.)

rfp_demo.c: made-up remotes and sensors, and the noise of a receiver

#### `rfp_enum_ir`

```c
int rfp_enum_ir(rfp_src_t *out, int max);
```

THE INFRARED RECEIVER (the IR DECODER app): an IR receiver module (TSOP38238, VS1838B: it removes the 36..40 kHz carrier) on the IR pin of the board (rfp_board_ir()). Its output is LOW while it sees the carrier: this receiver gives the levels the other way round (> 0 = a mark), so the same contract applies. The pin has the pull-up (the output of the module is high when there is no light). The state of the line: QUIET = no light (or no module), HIGH = the mark stays on (the pin stays low: check the wires).

the IR receiver on the IR pin (when the board has one), then the demo

#### `rfp_ir`

```c
bool rfp_ir(rfp_src_t *out);
```

(The comment of the declarations above applies.)

rfp_gpio.c

#### `rfp_ir_demo`

```c
bool rfp_ir_demo(rfp_src_t *out);
```

(The comment of the declarations above applies.)

rfp_irdemo.c: made-up remote controls (the encoders of libs/irdecode)

#### `rfp_ir_send`

```c
int rfp_ir_send(const int32_t *d, int n, uint32_t carrier_hz);
```

THE INFRARED LED (rfp_irtx.c): the level times (> 0 = the carrier on, < 0 = off) on the TX pin of rfp_board_ir(), with the carrier (carrier_hz, a duty of 33 %), by the RMT peripheral. It waits for the end (at most 3 s). 0 = sent; < 0 = an error (rfp_ir_send_error)

#### `rfp_ir_send_error`

```c
const char *rfp_ir_send_error(int e);
```

(The comment of the declarations above applies.)

## Other: rfsrc.h

### `rfsrc.h`

#### `rfsrc_enum`

```c
int rfsrc_enum(rfsrc_t *out, int max, bool tests);
```

All sources of this board, the real ones first, then the demo. tests = true: also the sources of the tests (the SWEEP demo). Returns the count.

#### `rfsrc_find`

```c
bool rfsrc_find(const char *id, rfsrc_t *out);
```

The source with this id (from the list with the tests), or false.

#### `rfsrc_native`

```c
bool rfsrc_native(rfsrc_t *out);
```

The sources of this library (each file gives one; rfsrc_enum calls them)

rfsrc_native.c: the WiFi receiver of the ESP32-S3 (rf_native.h of TFN OS)

#### `rfsrc_demo`

```c
bool rfsrc_demo(rfsrc_t *out);
```

(The comment of the declarations above applies.)

rfsrc_demo.c: made-up signals (the PC tests, a board with no radio)

#### `rfsrc_demo_sweep`

```c
bool rfsrc_demo_sweep(rfsrc_t *out);
```

(The comment of the declarations above applies.)

rfsrc_demo.c: made-up signals as a SWEEP source (the test of that kind)

## Other: sdr_fft.h

### `sdr_fft.h`

#### `sdr_alloc`

```c
void *sdr_alloc(size_t n);
```

The memory of sdrdsp: PSRAM on the board (the internal RAM is small in a radio start), calloc on the PC

#### `sdr_free`

```c
void sdr_free(void *p);
```

(The comment of the declarations above applies.)

#### `sdr_fft_init`

```c
bool sdr_fft_init(sdr_fft_t *f, int n);
```

n: a power of 2, 16 .. 16384. False when there is no memory.

#### `sdr_fft_free`

```c
void sdr_fft_free(sdr_fft_t *f);
```

(The comment of the declarations above applies.)

#### `sdr_fft`

```c
void sdr_fft(const sdr_fft_t *f, float *x);
```

The forward FFT in place: x = n complex values (re, im, re, im, ...)

#### `sdr_window`

```c
void sdr_window(int type, int n, float *w, float *cg, float *enbw);
```

The window of n points into w; *cg = the coherent gain (the mean of w), *enbw = the noise bandwidth in bins

## Other: speech.h

### `speech.h`

#### `speech_offer`

```c
bool speech_offer(const speech_ops_t *ops);
```

A watcher gives its voice to TFN OS (call it in the init() of the watcher; TFN OS keeps a copy of ops). The voice stays until the watcher goes (a new version, a removal). False: this board has no voice, or the call is not from the init of a watcher.

#### `speech_ready`

```c
bool speech_ready(void);
```

For the apps: a voice is ready (the app VOICE is installed, its data is on the card), and a text to say (it waits in a queue of 8 texts; the setting READ NOTICES ALOUD does not matter here). A board with no voice: false / nothing.

#### `speech_say`

```c
void speech_say(const char *text);
```

(The comment of the declarations above applies.)

#### `speech_stop`

```c
void speech_stop(void);
```

(The comment of the declarations above applies.)

stop the text of now and the queue (not the reader below)

#### `speech_make`

```c
bool speech_make(const char *text, const char *path);
```

VOICE FILES MADE AHEAD (a cache on the card). The voice is slower than real time (about 0.45 x on the 3.49), so a text that is known ahead (a line of a quest, an alarm) is made into a file before it is necessary, then played at once. The file (any name, the extension .tvc by custom) has a header with a check of its text. Queue the make of the voice of a text into a file (after the texts in the queue). False: no voice, a full queue.

#### `speech_file_ok`

```c
bool speech_file_ok(const char *path, const char *text);
```

The file has the voice of this text (text NULL: of any text). It is false while the file is made.

#### `speech_play_file`

```c
int speech_play_file(const char *path);
```

Play a voice file after the voice that plays now. Its length in ms, or 0 (no file, no memory). The app can close: the sound plays to its end. It plays also when the board is muted (an alarm uses it).

#### `speech_read_open`

```c
bool speech_read_open(const speech_read_cfg_t *c);
```

THE READER: a long text (a book, an article) that the voice reads aloud. The text is a file on the card with one sentence (or a short part, at most 400 bytes) on each line. TFN OS makes the voice of the lines AHEAD of the play into the cache folder (one file each line, kept for the next time), and plays them in order. The play starts when the rest can follow with no stop (or when hold_s seconds are ready). One reader at a time; it goes on when the app closes (in the menu and with the screen off; it waits while a game shows). The voice of line L is the file <cache>/d<L / 100 in 3 digits>/<L in 5 digits>.tvc (for example /sdcard/x/c/d012/01234.tvc): an app can make all its lines ahead (play false, a big ahead_s) and later play one line with speech_play_file (a game, where the voice is not made).

a new reader (the old one stops); false: no voice, no text

#### `speech_read_play`

```c
void speech_read_play(bool on);
```

(The comment of the declarations above applies.)

the play on / off (a pause; the make goes on)

#### `speech_read_close`

```c
void speech_read_close(void);
```

(The comment of the declarations above applies.)

stop the reader (the cache stays)

#### `speech_read_get`

```c
void speech_read_get(speech_read_t *st);
```

(The comment of the declarations above applies.)

## Other: tc_ir.h

### `tc_ir.h`

#### `tc_ir_plan`

```c
bool tc_ir_plan(const ird_code_t *c, int32_t *d, int max, tc_ir_plan_t *p);
```

A code of a known protocol (ird_decode / ird_make). False: no frame (UNKNOWN: use tc_ir_plan_raw).

#### `tc_ir_plan_raw`

```c
bool tc_ir_plan_raw(const int32_t *raw, int nraw, int carrier_khz, int32_t *d, int max, tc_ir_plan_t *p);
```

The raw level times of a captured frame (an unknown protocol, or the exact copy of a remote)

## Other: tc_master.h

### `tc_master.h`

#### `tcm_count`

```c
int tcm_count(void);
```

the paired companions

#### `tcm_get`

```c
tcm_comp_t *tcm_get(int i);
```

(The comment of the declarations above applies.)

#### `tcm_find`

```c
int tcm_find(const uint8_t mac[6]);
```

(The comment of the declarations above applies.)

#### `tcm_online`

```c
bool tcm_online(int i);
```

(The comment of the declarations above applies.)

#### `tcm_rename`

```c
void tcm_rename(int i, const char *name);
```

(The comment of the declarations above applies.)

#### `tcm_forget`

```c
void tcm_forget(int i);
```

(The comment of the declarations above applies.)

FORGET to the companion, and out of the list

#### `tcm_found`

```c
int tcm_found(tcm_found_t *out, int max);
```

the search and the pairing

the companions heard in the last 10 s (paired to this board: not here)

#### `tcm_pair_start`

```c
bool tcm_pair_start(const uint8_t mac[6], const char *name);
```

(The comment of the declarations above applies.)

#### `tcm_pair_state`

```c
int tcm_pair_state(void);
```

0: none; 1: the request goes out (the companion did not answer yet); 3: the companion waits for its BOOT key; 2: paired (tcm_pair_index); -1: no answer in time

#### `tcm_pair_index`

```c
int tcm_pair_index(void);
```

(The comment of the declarations above applies.)

#### `tcm_pair_cancel`

```c
void tcm_pair_cancel(void);
```

(The comment of the declarations above applies.)

#### `tcm_info`

```c
bool tcm_info(int i);
```

THE REQUESTS: one at a time for each companion; a new one ends the old one

#### `tcm_config`

```c
bool tcm_config(int i, const tc_wire_t *w, int n);
```

(The comment of the declarations above applies.)

#### `tcm_watch`

```c
bool tcm_watch(int i, int pin, bool on);
```

(The comment of the declarations above applies.)

#### `tcm_pulse`

```c
bool tcm_pulse(int i, int pin, int ms);
```

(The comment of the declarations above applies.)

#### `tcm_capture`

```c
bool tcm_capture(int i, int pin, int secs, int gap_ms);
```

(The comment of the declarations above applies.)

#### `tcm_capture_ready`

```c
bool tcm_capture_ready(int i);
```

(The comment of the declarations above applies.)

the companion listens now (show "press a key of the remote")

#### `tcm_send`

```c
bool tcm_send(int i, int pin, int carrier_khz, const int32_t *d, int n, int rep_at, int rep_ms);
```

Send level times (> 0 = on). carrier_khz: an IR LED (0: the wiring value); rep_ms > 0: while tcm_hold() comes, the companion sends again each rep_ms the level times from d[rep_at] (rep_at = n or 0: all of them).

#### `tcm_hold`

```c
void tcm_hold(int i);
```

(The comment of the declarations above applies.)

call it each 100 ms while the button is held

#### `tcm_set`

```c
bool tcm_set(int i, int pin, int value, int ms);
```

A switch output (a relay, an LED) on (1) or off (0); ms > 0: a "press" (back to the old value after ms)

#### `tcm_ota`

```c
bool tcm_ota(int i, const uint8_t *img, int n, int fw);
```

THE UPDATE BY RADIO: send a firmware image (img stays in memory until the request ends; tc_img_info checks it first). The companion starts again with it at the end (TCM_DONE). tcm_ota_done() = the bytes that the companion has.

#### `tcm_ota_done`

```c
int tcm_ota_done(int i);
```

(The comment of the declarations above applies.)

#### `tcm_value`

```c
bool tcm_value(int i, int pin, int *v, int *cnt);
```

The last value of a switch or analog module (TC_STATE): *v (a switch: 1 = active; analog: mV), *cnt (the count of the activations of a switch input). False: no value yet (or the companion is offline).

#### `tcm_stop`

```c
void tcm_stop(int i);
```

(The comment of the declarations above applies.)

#### `tcm_req`

```c
int tcm_req(int i);
```

(The comment of the declarations above applies.)

TCM_BUSY / TCM_DONE / TCM_FAIL (TCM_DONE when no request runs)

#### `tcm_req_type`

```c
int tcm_req_type(int i);
```

(The comment of the declarations above applies.)

TCM_R_*

#### `tcm_req_code`

```c
int tcm_req_code(int i);
```

(The comment of the declarations above applies.)

TC_E_* of a failed request

#### `tcm_cfg_result`

```c
bool tcm_cfg_result(int i, uint8_t *err, uint8_t *warn, int *n);
```

the answer of TCM_R_CONFIG (also of a failed one): the result of each pin; true = all pins OK

#### `tcm_frame`

```c
int tcm_frame(int32_t *d, int max, int *pin);
```

the frame of TCM_R_CAPTURE: the level times (> 0 a mark), the receiver pin, the gap that ended it (ms)

## Other: tfncomp.h

### `tfncomp.h`

#### `tc_role_class`

```c
int tc_role_class(int role);
```

the classes of the roles

#### `tc_role_rx`

```c
bool tc_role_rx(int role);
```

(The comment of the declarations above applies.)

TC_C_PULSE_RX

#### `tc_role_tx`

```c
bool tc_role_tx(int role);
```

(The comment of the declarations above applies.)

TC_C_PULSE_TX

#### `tc_role_pullup`

```c
bool tc_role_pullup(int role);
```

true: a switch input with the internal pull-up (BUTTON, CONTACT: active = LOW); MOTION: active = HIGH, no pull (TC_WF_INVERT turns the active level)

#### `tc_pin_adc`

```c
bool tc_pin_adc(int chip, int gpio);
```

(The comment of the declarations above applies.)

the pin has an ADC that works with the radio on

#### `tc_role_name`

```c
const char *tc_role_name(int role);
```

(The comment of the declarations above applies.)

"IR RECEIVER", ...

#### `tc_err_name`

```c
const char *tc_err_name(int e);
```

(The comment of the declarations above applies.)

a short text in English

#### `tc_chip_name`

```c
const char *tc_chip_name(int chip);
```

THE PINS OF A CHIP (tc_pin_flags)

#### `tc_chip_gpios`

```c
int tc_chip_gpios(int chip);
```

(The comment of the declarations above applies.)

the count of GPIO numbers (the highest + 1)

#### `tc_pin_flags`

```c
uint8_t tc_pin_flags(int chip, int gpio);
```

(The comment of the declarations above applies.)

#### `tc_img_info`

```c
bool tc_img_info(const uint8_t *img, int n, int *chip, int *fw);
```

The facts of a companion firmware file (an ESP-IDF app image): its chip (TC_CHIP_*) and its version (the number of the version string). False: not an app image.

#### `tc_vals_from_levels`

```c
int tc_vals_from_levels(const int32_t *d, int n, uint16_t *v, int max);
```

the level times > 0 a mark, < 0 a space (us) -> the 16-bit values. Returns the count of values (at most max).

#### `tc_levels_from_vals`

```c
int tc_levels_from_vals(const uint16_t *v, int n, int32_t *d, int max);
```

The other way: the values of one level are one time again. Returns the count of level times.

## Other: tfsfx.h

### `tfsfx.h`

#### `tfsfx_load`

```c
void tfsfx_load(const char *dir, const char *const *names, int n, uint8_t group);
```

Start to load the effects: dir = their folder on the card ("/sdcard/glass/sfx"); names[i] = a file name with no ".mp3" (i is the id of the effect; the names stay valid until tfsfx_free). A missing or bad file: that id is silent (the log says why). group: the mixer group of the effects (1..255; not a group of the other sounds of the app).

#### `tfsfx_load_mem`

```c
void tfsfx_load_mem(const uint8_t *const *data, const uint32_t *len, const char *const *names, int n, uint8_t group);
```

The same with the MP3 data in memory (for an app that has its effects in its own file, on the boards with no SD card): data[i] and len[i] = effect i (a NULL or a 0: that id is silent); the data must stay until tfsfx_free.

#### `tfsfx_ready`

```c
int tfsfx_ready(void);
```

The count of the effects that are ready; tfsfx_done(): the loader ended (all the files are read).

#### `tfsfx_done`

```c
bool tfsfx_done(void);
```

(The comment of the declarations above applies.)

#### `tfsfx_play`

```c
void tfsfx_play(int id, int vol, float rate);
```

Play effect id: vol 0..100, rate 1.0 = the pitch of the file (0.25..4). Nothing when the effect is not ready, when the board is muted, or when the same effect started less than 25 ms ago (many hits in one frame).

#### `tfsfx_play_var`

```c
void tfsfx_play_var(int id, int vol, float var);
```

The same with a small random change: the pitch 1 +- var, the volume 85..100 % (a hit that repeats).

#### `tfsfx_ms`

```c
int tfsfx_ms(int id);
```

The length of effect id in ms (0 = not ready).

#### `tfsfx_free`

```c
void tfsfx_free(void);
```

Stop the effects (a short fade), stop the loader and free the memory (the leave() of the app). When an effect can still sound, it uses the tick of the audio task for the fade (audio_set_tick, then NULL): it waits for the blocks of the fade (about 45 ms), and 0.3 s at most when the audio task does not run its blocks. Then no sound reads the samples (audio_stop_mem) and the memory goes. Call it after the app stops its own tick and its music (midi_bg_stop).

## Other: theme.h

### `theme.h`

#### `theme_id` *(only: am175, f318)*

```c
theme_id_t theme_id(void);
```

the active theme

#### `theme_name` *(only: am175, f318)*

```c
const char *theme_name(theme_id_t t);
```

the name of a theme ("CLASSIC", "AMOLED NERO", "LCD NIGHT")

#### `theme_glass` *(only: am175, f318)*

```c
bool theme_glass(void);
```

true when the active theme has the layout of glass (AMOLED NERO; LCD NIGHT: the same boxes, flat)

#### `theme_col` *(only: am175, f318)*

```c
uint16_t theme_col(uint16_t classic, int role);
```

the colour of a THEME_V name: classic in CLASSIC, else the colour of the role of the active theme

#### `theme_role` *(only: am175, f318)*

```c
uint16_t theme_role(int role);
```

the colour of a role (THEME_R_*) in the active theme

#### `theme_role_dim` *(only: am175, f318)*

```c
uint16_t theme_role_dim(int role);
```

the same, the always-on variant: less light (the standby at night). CLASSIC: the role colour

#### `theme_glass_box` *(only: am175, f318)*

```c
void theme_glass_box(int x, int y, int w, int h, int r, int kind);
```

a box of glass of the kind THEME_GLASS_* with corners of radius r (on black: no blur; the colours are the glass over black). LCD NIGHT: a flat box. CLASSIC: a plain box in the role colours

#### `theme_glass_ring` *(only: am175, f318)*

```c
void theme_glass_ring(int x, int y, int w, int h, int r, int t, uint16_t c, int a);
```

a soft ring of t px round the box x, y, w x h whose corners have the radius r (out of the box), colour c at alpha a (0..255): the gold edge and the glow of a selected thing

#### `theme_kf` *(only: am175, f318)*

```c
const kfont_t *theme_kf(const kfont_t *f);
```

the face of the theme for a system face (KF_LABEL, KF_NAME, KF_TEXT, KF_BIG, KF_TITLE): Lato in the glass themes; the same height of the capitals. Another face, or CLASSIC: f

#### `theme_kf_num` *(only: am175, f318)*

```c
const kfont_t *theme_kf_num(const kfont_t *f);
```

the face of the figures for a system face (digits, ' ', '%', '+', '-', '.', ',', ':', '/'): JetBrains Mono in the glass themes. CLASSIC: f

#### `theme_mono` *(only: am175, f318)*

```c
const mfont_t *theme_mono(int size);
```

the big figures THEME_MONO_* (JetBrains Mono: digits, ':', '-', '+', '%', ' ', the degree 0xB0); NULL in CLASSIC

#### `theme_id` *(only: am175, f318)*

```c
static inline theme_id_t theme_id(void);
```

(The comment of the declarations above applies.)

#### `theme_glass` *(only: am175, f318)*

```c
static inline bool theme_glass(void);
```

(The comment of the declarations above applies.)

#### `theme_role` *(only: am175, f318)*

```c
static inline uint16_t theme_role(int role);
```

(The comment of the declarations above applies.)

#### `theme_role_dim` *(only: am175, f318)*

```c
static inline uint16_t theme_role_dim(int role);
```

(The comment of the declarations above applies.)

#### `theme_glass_box` *(only: am175, f318)*

```c
static inline void theme_glass_box(int x, int y, int w, int h, int r, int kind);
```

(The comment of the declarations above applies.)

#### `theme_glass_ring` *(only: am175, f318)*

```c
static inline void theme_glass_ring(int x, int y, int w, int h, int r, int t, uint16_t c, int a);
```

(The comment of the declarations above applies.)

#### `theme_kf` *(only: am175, f318)*

```c
static inline const kfont_t *theme_kf(const kfont_t *f);
```

(The comment of the declarations above applies.)

#### `theme_kf_num` *(only: am175, f318)*

```c
static inline const kfont_t *theme_kf_num(const kfont_t *f);
```

(The comment of the declarations above applies.)

#### `theme_mono` *(only: am175, f318)*

```c
static inline const mfont_t *theme_mono(int size);
```

(The comment of the declarations above applies.)

## Other: tz.h

### `tz.h`

#### `tz_split`

```c
void tz_split(int64_t t, tz_tm_t *o);
```

a time (seconds, already moved to a zone) as its parts

#### `tz_parse`

```c
bool tz_parse(const char *s, tz_rule_t *z);
```

A local zone from a POSIX TZ text. Only the "Mm.w.d[/time]" rules (the rules of nearly all zones).

#### `tz_offset`

```c
int tz_offset(const tz_rule_t *z, int64_t utc, const char **name);
```

the offset east of UTC (seconds) at this time; *name = the short name of the zone then (NULL: not needed)

## Other: usb_audio.h

### `usb_audio.h`

#### `usb_audio_open`

```c
void usb_audio_open(int src);
```

(No comment in the header.)

#### `usb_audio_close`

```c
void usb_audio_close(void);
```

(No comment in the header.)

#### `usb_audio_set_src`

```c
void usb_audio_set_src(int src);
```

(No comment in the header.)

#### `usb_audio_src`

```c
int usb_audio_src(void);
```

(No comment in the header.)

#### `usb_audio_state`

```c
ua_state_t usb_audio_state(void);
```

(No comment in the header.)

#### `usb_audio_streaming`

```c
bool usb_audio_streaming(void);
```

true while the computer reads the sound (an app records, or "Listen to this device")

#### `usb_audio_level`

```c
float usb_audio_level(void);
```

the level of the sound that goes out (0 .. 1, the RMS of the last 10 ms)

#### `usb_audio_sent`

```c
uint32_t usb_audio_sent(void);
```

the samples that went out (48 kHz), and the samples that the buffer dropped (the computer did not read them)

#### `usb_audio_dropped`

```c
uint32_t usb_audio_dropped(void);
```

(The comment of the declarations above applies.)

#### `usb_audio_setting`

```c
bool usb_audio_setting(void);
```

true: the mode is 1 (a computer)

## Other: watch.h

### `watch.h`

#### `watch_service`

```c
bool watch_service(uint32_t period_ms, void (*tick)(void));
```

THE BACKGROUND SERVICE (the permission class "service", RUNS A SERVICE IN THE BACKGROUND): a watcher can ask for a short tick, also while another app runs and with the screen off. Call it in init() of the watcher (or in a check). The tick runs on the watch task (the same rules as a check: no screen, no sound, no touch), each period_ms (WATCH_SVC_MIN_MS or more). From the tick, tfn_notify_alert() (notify.h) can wake the screen, play the alert sound and open the app. The limits: WATCH_SVC_MAX services on a board; a tick of more than WATCH_SVC_BUDGET_MS is a fault, and WATCH_SVC_FAULTS faults in a row stop the service (until a new version of the app); a crash stops the watcher. The user can stop the service (SETUP > NOTIFICATIONS). A service keeps the WiFi on and the board from the automatic POWER OFF. Returns false when the board has no place for it, or the service is off after a fault.

#### `watch_service_state`

```c
int watch_service_state(void);
```

The state of the service of this app (the app or its watcher): WATCH_SVC_NONE, WATCH_SVC_RUNS, WATCH_SVC_USER_OFF (stopped in SETUP), WATCH_SVC_FAULT (off after a fault, until a new version of the app).

#### `tfn_secret_get`

```c
int tfn_secret_get(const char *key, char *out, int max);
```

THE SECRET STORE (the permission class "secret", KEEPS A SECRET KEY ON THE BOARD): a key, a token or a password of the app, for the app and for its watcher. Each app reads only its own values (the NVS namespace "tfnsec": the console storeall does not show it). Up to 400 bytes a value. A full flash read by USB can still get it (no encryption).

the length of the value, -1 = no value

#### `tfn_secret_set`

```c
bool tfn_secret_set(const char *key, const char *value);
```

(The comment of the declarations above applies.)

NULL or "" = the value goes

## Other: web.h

### `web.h`

#### `tfn_web_serve`

```c
bool tfn_web_serve(const char *kind, void (*fn)(const tfn_web_req_t *req));
```

(init() of the watcher) kind = what the address is for, 11 characters at most: "mcp" = an MCP server (the page of the board and the companion app then show how to connect an agent). false: no place, or off after a fault.

#### `tfn_web_answer`

```c
bool tfn_web_answer(uint32_t id, int status, const char *type, const char *body);
```

(in fn) the answer: an HTTP status, the content type and the text (the board copies them). In a held request the status and the type do not count: the text goes out as one message of the stream. body NULL = no body.

#### `tfn_web_hold`

```c
bool tfn_web_hold(uint32_t id, uint32_t ms);
```

(in fn, TFN_WEB_REQUEST) the answer comes later, in ms at most (TFN_WEB_TIME comes then)

#### `tfn_web_wake`

```c
void tfn_web_wake(uint32_t id);
```

(the app or its watcher) the watcher gets TFN_WEB_WAKE for this held request at once

#### `tfn_web_url`

```c
int tfn_web_url(char *out, int max);
```

the address of the app ("http://192.168.1.20/x/ping"; "" with no WiFi) and its key ("K7QM-2F9D-XH4P-T3WN"); the length, 0 = none. tfn_web_key_new(): a new key, the old one ends at once.

#### `tfn_web_key`

```c
int tfn_web_key(char *out, int max);
```

(The comment of the declarations above applies.)

#### `tfn_web_key_new`

```c
bool tfn_web_key_new(void);
```

(The comment of the declarations above applies.)

#### `tfn_shared`

```c
void *tfn_shared(size_t n);
```

THE SHARED MEMORY of an app and its watcher (they are two files, each with its own variables): one block of n bytes (32 KB at most), all zeros at first, the same for both. It stays until the restart of the board; a new version of the app gets a new block. The app runs on core 0 and the watcher on core 1: change it with atomic flags. NULL = no memory.

## Other: wifi_capture.h

### `wifi_capture.h`

#### `wifi_capture_begin`

```c
int32_t wifi_capture_begin(const wifi_capture_config_t *config, wifi_capture_rx_cb_t callback, void *context);
```

Frame bytes exclude FCS; valid only during callback. Callback runs in the Wi-Fi task: copy to a bounded queue, never block/allocate/write files here.

#### `wifi_capture_end`

```c
int32_t wifi_capture_end(void);
```

Idempotent. Drains callbacks before returning; restores normal Wi-Fi intent.

#### `wifi_capture_deauth`

```c
int32_t wifi_capture_deauth(const uint8_t client[6]);
```

One request, one selected unicast client; no broadcast. Minimum 1 s spacing. Returns local TX result only, never a guarantee of over-air delivery/reconnect.

## Raw ESP-IDF: the extra names

ESP-IDF functions that no built-in app calls. They come from `main/tfn_abi_extra.json` (see [raw.md](raw.md)). Their declarations are in the ESP-IDF headers (for example `esp_wifi.h`). A name with a permission class links only for an app whose manifest has the class: `mk_app.py` writes it, and the STORE shows its text before the install. An app that calls a name of revision N runs only on a firmware with ABI rev N or newer.

| Name | Permission class | Rev | Why |
| --- | --- | --- | --- |
| `__ledf2` | none | 41 | the compare of two doubles (a <= b): the code of gcc for any app with double math |
| `_uart_set_pin6` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `ceil` | none | 41 | the math of the C library (double): the SDR app |
| `esp_wifi_clear_ap_list` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: frees the list of a scan that the app does not read |
| `esp_wifi_get_channel` | none | 41 | the WIFI SCAN example: the channel of the board now (only a read) |
| `esp_wifi_scan_get_ap_num` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: the number of networks of the last scan |
| `esp_wifi_scan_get_ap_records` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: the networks of the last scan |
| `esp_wifi_scan_start` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: a scan of all channels or of one channel |
| `esp_wifi_scan_stop` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: stops a scan in leave() |
| `esp_wifi_sta_get_ap_info` | `wifi.scan` (SCAN THE WIFI NETWORKS) | 41 | the WIFI SCAN example: the network that the board uses now |
| `exp` | none | 41 | the math of the C library (double) |
| `fabs` | none | 41 | the math of the C library (double): the SDR app |
| `i2c_del_master_bus` | `bus` (USE THE I2C AND SPI BUSES OF THE BOARD) | 41 | the I2C master driver of ESP-IDF: the I2C SCANNER app (a probe of each address; the bus of the system by its handle, or a bus of its own on a free port) |
| `i2c_master_get_bus_handle` | `bus` (USE THE I2C AND SPI BUSES OF THE BOARD) | 41 | the I2C master driver of ESP-IDF: the I2C SCANNER app (a probe of each address; the bus of the system by its handle, or a bus of its own on a free port) |
| `i2c_master_probe` | `bus` (USE THE I2C AND SPI BUSES OF THE BOARD) | 41 | the I2C master driver of ESP-IDF: the I2C SCANNER app (a probe of each address; the bus of the system by its handle, or a bus of its own on a free port) |
| `i2c_new_master_bus` | `bus` (USE THE I2C AND SPI BUSES OF THE BOARD) | 41 | the I2C master driver of ESP-IDF: the I2C SCANNER app (a probe of each address; the bus of the system by its handle, or a bus of its own on a free port) |
| `llround` | none | 41 | the math of the C library (double): the SDR app (the frequencies in Hz) |
| `log10` | none | 41 | the math of the C library (double): the SDR app (the frequency marks) |
| `lround` | none | 41 | the math of the C library (double): the SDR app (the points of the frequencies) |
| `net2_peer_info` | none | 41 | a core app as an app file on a kind with a small app slot: the name and the state of the friend in a duel |
| `pow` | none | 41 | the math of the C library (double): the SDR app (the frequency marks) |
| `uart_driver_delete` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_driver_install` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_flush_input` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_get_baudrate` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_get_buffered_data_len` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_is_driver_installed` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_param_config` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_read_bytes` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_baudrate` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_line_inverse` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_loop_back` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_parity` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_rx_timeout` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_stop_bits` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_set_word_length` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_wait_tx_done` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |
| `uart_write_bytes` | `gpio` (USE THE PINS OF THE BOARD) | 41 | the UART driver of ESP-IDF: the SERIAL MONITOR app (a serial device on the free pins; the app deletes the driver in leave) |

## Compiler runtime (automatic)

The compiler calls these for `double` and 64-bit arithmetic. Do not call them yourself. Use `float` where you can: the ESP32-S3 has a hardware `float` unit but no `double` unit.

- `__adddf3`
- `__divdf3`
- `__divdi3`
- `__divsf3`
- `__extendsfdf2`
- `__fixdfdi`
- `__fixdfsi`
- `__fixsfdi`
- `__fixunsdfsi`
- `__floatdidf`
- `__floatdisf`
- `__floatsidf`
- `__floatundisf`
- `__floatunsidf`
- `__gedf2`
- `__gtdf2`
- `__ltdf2`
- `__moddi3`
- `__muldf3`
- `__powisf2`
- `__subdf3`
- `__truncdfsf2`
- `__udivdi3`

## FreeRTOS

The task and queue functions of FreeRTOS. A task of an app must end before the app closes (see `behave.md`, "Tasks").

- `pvTaskGetThreadLocalStoragePointer`
- `uxQueueMessagesWaiting`
- `uxQueueSpacesAvailable`
- `uxTaskGetNumberOfTasks` *(only: am175, f318)*
- `uxTaskGetStackHighWaterMark`
- `uxTaskGetSystemState` *(only: am175, f318)*
- `uxTaskPriorityGet`
- `vPortExitCritical`
- `vPortExitCriticalMultiCore` *(only: tab5)*
- `vQueueDelete`
- `vQueueDeleteWithCaps`
- `vSemaphoreDeleteWithCaps`
- `vTaskDelay`
- `vTaskDelete`: the system notes the tasks of an app file; while one runs, the code of the app stays in memory
- `vTaskDeleteWithCaps`: the system notes the tasks of an app file; while one runs, the code of the app stays in memory
- `vTaskGetInfo` *(only: am175, f318)*
- `vTaskSetTimeOutState` *(only: am175, am18, cores3, crow7, f318, lcd349, tab5)*
- `vTaskSuspendAll`
- `xPortEnterCriticalTimeout`
- `xQueueCreateCountingSemaphore`
- `xQueueCreateCountingSemaphoreStatic`
- `xQueueCreateMutex`
- `xQueueCreateMutexStatic`
- `xQueueCreateWithCaps`
- `xQueueGenericCreate`
- `xQueueGenericCreateStatic`
- `xQueueGenericGetStaticBuffers`
- `xQueueGenericReset`
- `xQueueGenericSend`
- `xQueueGetMutexHolder`
- `xQueueGiveMutexRecursive`
- `xQueuePeek` *(only: f318)*
- `xQueueReceive`
- `xQueueSemaphoreTake`
- `xQueueTakeMutexRecursive`
- `xSemaphoreCreateGenericWithCaps`
- `xTaskCheckForTimeOut`
- `xTaskCreatePinnedToCore`: the system notes the tasks of an app file; while one runs, the code of the app stays in memory
- `xTaskCreatePinnedToCoreWithCaps`: the system notes the tasks of an app file; while one runs, the code of the app stays in memory
- `xTaskDelayUntil`
- `xTaskGenericNotify`
- `xTaskGenericNotifyStateClear` *(only: f318)*
- `xTaskGenericNotifyWait` *(only: f318)*
- `xTaskGetCoreID`
- `xTaskGetCurrentTaskHandle`
- `xTaskGetCurrentTaskHandleForCore`
- `xTaskGetHandle` *(only: f318)*
- `xTaskGetSchedulerState`
- `xTaskGetStaticBuffers`
- `xTaskGetTickCount`
- `xTaskResumeAll`

## ESP-IDF

The ESP-IDF functions that apps can call (time, log, random numbers, memory, the web server of the board, the JPEG decoder and the inflate of the ROM).

- `esp_efuse_mac_get_default`
- `esp_err_to_name`
- `esp_event_handler_register`
- `esp_event_handler_unregister`
- `esp_fill_random`
- `esp_get_free_heap_size`
- `esp_http_client_add_auth`
- `esp_http_client_cleanup`
- `esp_http_client_close`
- `esp_http_client_fetch_headers`
- `esp_http_client_get_content_length`
- `esp_http_client_get_status_code`
- `esp_http_client_init`
- `esp_http_client_open` *(only: f318)*
- `esp_http_client_perform`
- `esp_http_client_prepare`
- `esp_http_client_read` *(only: f318)*
- `esp_http_client_read_response` *(only: f318)*
- `esp_http_client_request_send`
- `esp_http_client_set_header`
- `esp_http_client_set_post_field`
- `esp_http_client_set_redirection`
- `esp_http_client_set_url`
- `esp_http_client_set_user_data` *(only: f318)*
- `esp_http_client_write`
- `esp_log`
- `esp_log_buffer_hex_internal` *(only: cores3, crow7, watcher)*
- `esp_log_timestamp`
- `esp_log_va`
- `esp_log_write`
- `esp_log_writev`
- `esp_netif_get_desc`
- `esp_netif_get_event_id`
- `esp_netif_get_flags`
- `esp_netif_get_handle_from_ifkey`
- `esp_netif_get_hostname`
- `esp_netif_get_ifkey`
- `esp_netif_get_io_driver`
- `esp_netif_get_ip_info`
- `esp_netif_get_nr_of_ifs`
- `esp_netif_get_old_ip_info`
- `esp_now_add_peer`
- `esp_now_is_peer_exist`
- `esp_now_send`
- `esp_random`
- `esp_read_mac`
- `esp_sntp_enabled`
- `esp_sntp_init`
- `esp_sntp_setoperatingmode`
- `esp_sntp_setservername`
- `esp_timer_create`
- `esp_timer_delete`
- `esp_timer_get_expiry_time`
- `esp_timer_get_time`
- `esp_timer_is_active`
- `esp_timer_start_once`
- `esp_timer_start_periodic`
- `esp_timer_stop`
- `esp_tls_conn_destroy`
- `esp_tls_conn_new_async`
- `esp_tls_conn_new_sync`
- `esp_tls_conn_read`
- `esp_tls_conn_write`
- `esp_tls_get_and_clear_error_type`
- `esp_tls_get_bytes_avail`
- `esp_tls_get_conn_sockfd`
- `esp_tls_get_error_handle`
- `esp_tls_get_platform_time`
- `esp_tls_init`
- `esp_tls_plain_tcp_connect`
- `esp_transport_capture_errno`
- `esp_transport_close`
- `esp_transport_connect`
- `esp_transport_connect_async`
- `esp_transport_destroy`
- `esp_transport_get_context_data`
- `esp_transport_get_errno`
- `esp_transport_get_error_handle`
- `esp_transport_get_socket`
- `esp_transport_init`
- `esp_transport_list_add`
- `esp_transport_list_destroy`
- `esp_transport_list_get_transport`
- `esp_transport_list_init`
- `esp_transport_poll_connection_closed`
- `esp_transport_poll_read`
- `esp_transport_poll_write`
- `esp_transport_read`
- `esp_transport_set_async_connect_func`
- `esp_transport_set_context_data`
- `esp_transport_set_default_port`
- `esp_transport_set_errors`
- `esp_transport_set_func`
- `esp_transport_set_parent_transport_func`
- `esp_transport_ssl_crt_bundle_attach`
- `esp_transport_ssl_init`
- `esp_transport_ssl_set_addr_family`
- `esp_transport_ssl_set_alpn_protocol`
- `esp_transport_ssl_set_cert_data`
- `esp_transport_ssl_set_cert_data_der`
- `esp_transport_ssl_set_client_cert_data`
- `esp_transport_ssl_set_client_cert_data_der`
- `esp_transport_ssl_set_client_key_config`
- `esp_transport_ssl_set_client_key_data`
- `esp_transport_ssl_set_client_key_data_der`
- `esp_transport_ssl_set_client_key_password`
- `esp_transport_ssl_set_common_name`
- `esp_transport_ssl_set_ds_data`
- `esp_transport_ssl_set_tls_version`
- `esp_transport_ssl_skip_common_name_check`
- `esp_transport_tcp_init`
- `esp_transport_tcp_set_interface_name`
- `esp_transport_tcp_set_keep_alive`
- `esp_transport_translate_error` *(only: f318)*
- `esp_transport_utils_ms_to_timeval`
- `esp_transport_write`
- `esp_transport_ws_get_read_opcode`
- `esp_transport_ws_get_read_payload_len`
- `esp_transport_ws_init`
- `esp_transport_ws_send_raw`
- `esp_transport_ws_set_config`
- `esp_transport_ws_set_header_hook`
- `esp_transport_ws_set_response_headers`
- `esp_wifi_80211_tx`
- `esp_wifi_get_config`
- `esp_wifi_get_mac`
- `esp_wifi_get_mode`
- `esp_wifi_get_promiscuous`
- `esp_wifi_get_promiscuous_filter`
- `esp_wifi_get_ps`
- `esp_wifi_set_channel`
- `esp_wifi_set_promiscuous`
- `esp_wifi_set_promiscuous_filter`
- `esp_wifi_set_ps`
- `heap_caps_calloc`: the system notes each block of an app file and frees it when the app closes
- `heap_caps_free`: the system notes each block of an app file and frees it when the app closes
- `heap_caps_get_allocated_size`
- `heap_caps_get_free_size`
- `heap_caps_get_info`
- `heap_caps_get_largest_free_block`
- `heap_caps_get_minimum_free_size`
- `heap_caps_get_total_size` *(only: am175, cores3, crow7, f318, lcd349)*
- `heap_caps_malloc`: the system notes each block of an app file and frees it when the app closes
- `heap_caps_print_heap_info` *(only: am175, f318)*
- `httpd_query_key_value`
- `httpd_register_uri_handler`
- `httpd_req_get_url_query_len`
- `httpd_req_get_url_query_str`
- `httpd_req_recv`
- `httpd_resp_send`
- `httpd_resp_send_chunk`
- `httpd_resp_set_hdr`
- `httpd_resp_set_status`
- `httpd_resp_set_type`
- `jd_decomp`
- `jd_prepare`
- `tinfl_decompress`

## C library: memory

The memory functions. For an app file, the system notes each block and frees it when the app closes.

- `calloc`: the system notes each block of an app file and frees it when the app closes
- `free`: the system notes each block of an app file and frees it when the app closes
- `malloc`: the system notes each block of an app file and frees it when the app closes
- `realloc`: the system notes each block of an app file and frees it when the app closes

## C library: files

The file functions. The board storage is at `/data`, the SD card at `/sdcard`. For an app file, the system closes the files that are open when the app closes.

- `closedir`
- `fclose`: the system closes the open files of an app file when the app closes
- `fopen`: the system closes the open files of an app file when the app closes
- `fread`
- `fseek`
- `ftell`
- `fwrite`
- `mkdir`
- `opendir`
- `readdir`
- `remove`
- `rename`
- `stat`
- `unlink`

## C library: text

The string, memory and number-text functions of the C library.

- `_ctype_b`
- `atof`
- `atoi`
- `memchr`
- `memcmp`
- `memcpy`
- `memmove`
- `memset`
- `snprintf`
- `sprintf`
- `strcasecmp`
- `strcat`
- `strchr`
- `strcmp`
- `strcpy`
- `strlen`
- `strncasecmp`
- `strncat`
- `strncmp`
- `strpbrk`
- `strrchr`
- `strstr`
- `strtof`
- `strtok`
- `strtol`
- `tolower`
- `toupper`

## C library: other

Other functions of the C library: `qsort` (a sort) and `time` (the clock in seconds; it is correct only after the board got the time from the network, see `esp_sntp_*`).

- `qsort`
- `time`

## C library: math

The math functions of the C library. Use the `float` versions (`sinf`, `sqrtf`) and `fsin()` / `fcos()` of `gfx.h` for graphics.

- `acosf`
- `adc_cali_create_scheme_curve_fitting` *(only: cores3, crow7, lcd349, watcher)*
- `adc_cali_delete_scheme_curve_fitting` *(only: cores3, crow7, lcd349)*
- `adc_cali_raw_to_voltage` *(only: cores3, crow7, lcd349, watcher)*
- `adc_oneshot_config_channel` *(only: cores3, crow7, f318, lcd349, watcher)*
- `adc_oneshot_del_unit` *(only: cores3, crow7, lcd349)*
- `adc_oneshot_new_unit` *(only: cores3, crow7, f318, lcd349, watcher)*
- `adc_oneshot_read` *(only: cores3, crow7, f318, lcd349, watcher)*
- `asinf`
- `atan2f`
- `atanf`
- `ble_gap_adv_active`
- `ble_gap_adv_rsp_set_data`
- `ble_gap_adv_rsp_set_fields`
- `ble_gap_adv_set_data`
- `ble_gap_adv_set_fields`
- `ble_gap_adv_start`
- `ble_gap_adv_stop`
- `ble_gap_conn_active`
- `ble_gap_conn_find`
- `ble_gap_disc` *(only: f318)*
- `ble_gap_disc_active`
- `ble_gap_disc_cancel` *(only: f318)*
- `ble_gap_read_le_phy` *(only: f318)*
- `ble_gap_security_initiate`
- `ble_gap_set_data_len` *(only: f318)*
- `ble_gap_set_prefered_le_phy` *(only: f318)*
- `ble_gap_terminate`
- `ble_gap_unpair`
- `ble_gap_update_params`
- `ble_gattc_disc_all_chrs` *(only: f318)*
- `ble_gattc_disc_all_dscs` *(only: f318)*
- `ble_gattc_disc_all_svcs` *(only: f318)*
- `ble_gattc_read` *(only: f318)*
- `ble_gattc_read_by_uuid` *(only: f318)*
- `ble_gattc_write` *(only: f318)*
- `ble_gattc_write_flat` *(only: f318)*
- `ble_gatts_chr_updated`
- `ble_gatts_indicate`
- `ble_gatts_indicate_custom`
- `ble_gatts_notify`
- `ble_gatts_notify_custom`
- `ble_hs_adv_parse_fields` *(only: f318)*
- `ble_hs_id_copy_addr`
- `ble_hs_id_infer_auto` *(only: f318)*
- `ble_uuid_cmp`
- `ble_uuid_flat`
- `ble_uuid_init_from_buf`
- `ble_uuid_length`
- `ble_uuid_to_str` *(only: f318)*
- `ble_uuid_u16`
- `ceilf`
- `cos`
- `cosf`
- `expf`
- `floor`
- `floorf`
- `fmaxf`
- `fminf`
- `fmod`
- `fmodf`
- `fprintf` *(only: tab5)*
- `fputc` *(only: tab5)*
- `gpio_config`
- `gpio_config_as_analog` *(only: cores3, crow7, f318, lcd349, watcher)*
- `gpio_func_sel`
- `gpio_get_level`
- `gpio_input_enable`
- `gpio_iomux_input`
- `gpio_iomux_output`
- `gpio_matrix_input`
- `gpio_matrix_output`
- `gpio_od_disable`
- `gpio_od_enable`
- `gpio_output_disable`
- `gpio_output_enable`
- `gpio_pulldown_dis`
- `gpio_pulldown_en`
- `gpio_pullup_dis`
- `gpio_pullup_en`
- `gpio_reset_pin`
- `gpio_set_direction` *(only: am175, am18, cores3, crow7, f318, lcd349, tab5)*
- `gpio_set_drive_capability` *(only: am175, am18, cores3, crow7, f318, lcd349, tab5)*
- `gpio_set_intr_type`
- `gpio_set_level`
- `gpio_set_pull_mode` *(only: am175, cores3, crow7, f318, lcd349, tab5, watcher)*
- `hypotf`
- `i2c_master_bus_add_device`
- `i2c_master_bus_rm_device`
- `i2c_master_multi_buffer_transmit`
- `i2c_master_receive` *(only: am175, cores3, crow7, f318, watcher)*
- `i2c_master_transmit`
- `i2c_master_transmit_receive`
- `ledc_bind_channel_timer` *(only: f318, lcd349, tab5, watcher)*
- `ledc_channel_config` *(only: f318, lcd349, tab5, watcher)*
- `ledc_set_duty` *(only: f318, lcd349, tab5, watcher)*
- `ledc_set_duty_with_hpoint` *(only: f318, lcd349, tab5, watcher)*
- `ledc_stop` *(only: f318)*
- `ledc_timer_config` *(only: f318, lcd349, tab5, watcher)*
- `ledc_timer_resume` *(only: f318, lcd349, tab5, watcher)*
- `ledc_timer_rst` *(only: f318, lcd349, tab5, watcher)*
- `ledc_update_duty` *(only: f318, lcd349, tab5, watcher)*
- `log10f`
- `log2f`
- `logf`
- `lrint`
- `lrintf`
- `lroundf`
- `lwip_accept`
- `lwip_bind`
- `lwip_close`
- `lwip_connect`
- `lwip_fcntl`
- `lwip_freeaddrinfo`
- `lwip_getaddrinfo`
- `lwip_getpeername`
- `lwip_getsockopt`
- `lwip_htonl`
- `lwip_htons`
- `lwip_inet_ntop`
- `lwip_inet_pton`
- `lwip_ioctl`
- `lwip_itoa`
- `lwip_listen`
- `lwip_read`
- `lwip_recv`
- `lwip_recvfrom`
- `lwip_select`
- `lwip_send`
- `lwip_sendto`
- `lwip_setsockopt`
- `lwip_shutdown`
- `lwip_socket`
- `lwip_standard_chksum`
- `lwip_strnicmp`
- `lwip_write`
- `mbedtls_aes_crypt_cbc`
- `mbedtls_aes_crypt_cfb128`
- `mbedtls_aes_crypt_ctr`
- `mbedtls_aes_crypt_ecb`
- `mbedtls_aes_crypt_ofb`
- `mbedtls_aes_crypt_xts`
- `mbedtls_aes_free`
- `mbedtls_aes_init`
- `mbedtls_aes_setkey_dec`
- `mbedtls_aes_setkey_enc`
- `mbedtls_aes_xts_free`
- `mbedtls_aes_xts_init`
- `mbedtls_aes_xts_setkey_dec`
- `mbedtls_aes_xts_setkey_enc`
- `mbedtls_asn1_free_named_data_list_shallow`
- `mbedtls_asn1_get_alg`
- `mbedtls_asn1_get_alg_null`
- `mbedtls_asn1_get_bitstring`
- `mbedtls_asn1_get_bitstring_null`
- `mbedtls_asn1_get_bool`
- `mbedtls_asn1_get_int`
- `mbedtls_asn1_get_len`
- `mbedtls_asn1_get_mpi`
- `mbedtls_asn1_get_sequence_of`
- `mbedtls_asn1_get_tag`
- `mbedtls_asn1_sequence_free`
- `mbedtls_asn1_traverse_sequence_of`
- `mbedtls_asn1_write_int`
- `mbedtls_asn1_write_len`
- `mbedtls_asn1_write_mpi`
- `mbedtls_asn1_write_tag`
- `mbedtls_base64_decode`
- `mbedtls_base64_encode`
- `mbedtls_calloc`
- `mbedtls_ccm_auth_decrypt`
- `mbedtls_ccm_encrypt_and_tag`
- `mbedtls_ccm_finish`
- `mbedtls_ccm_free`
- `mbedtls_ccm_init`
- `mbedtls_ccm_set_lengths`
- `mbedtls_ccm_setkey`
- `mbedtls_ccm_starts`
- `mbedtls_ccm_update`
- `mbedtls_ccm_update_ad`
- `mbedtls_chacha20_free` *(only: f318)*
- `mbedtls_chacha20_init` *(only: f318)*
- `mbedtls_chacha20_setkey` *(only: f318)*
- `mbedtls_chacha20_starts` *(only: f318)*
- `mbedtls_chacha20_update` *(only: f318)*
- `mbedtls_chachapoly_auth_decrypt` *(only: f318)*
- `mbedtls_chachapoly_encrypt_and_tag` *(only: f318)*
- `mbedtls_chachapoly_finish` *(only: f318)*
- `mbedtls_chachapoly_free` *(only: f318)*
- `mbedtls_chachapoly_init` *(only: f318)*
- `mbedtls_chachapoly_setkey` *(only: f318)*
- `mbedtls_chachapoly_starts` *(only: f318)*
- `mbedtls_chachapoly_update` *(only: f318)*
- `mbedtls_chachapoly_update_aad` *(only: f318)*
- `mbedtls_cipher_cmac_finish`
- `mbedtls_cipher_cmac_starts`
- `mbedtls_cipher_cmac_update`
- `mbedtls_cipher_crypt`
- `mbedtls_cipher_finish_padded`
- `mbedtls_cipher_free`
- `mbedtls_cipher_info_from_psa`
- `mbedtls_cipher_info_from_type`
- `mbedtls_cipher_info_from_values`
- `mbedtls_cipher_init`
- `mbedtls_cipher_set_iv`
- `mbedtls_cipher_set_padding_mode`
- `mbedtls_cipher_setkey`
- `mbedtls_cipher_setup`
- `mbedtls_cipher_update`
- `mbedtls_cipher_values_from_psa`
- `mbedtls_ct_memcmp`
- `mbedtls_ct_memcpy_if`
- `mbedtls_ct_memcpy_offset`
- `mbedtls_ecc_group_from_psa`
- `mbedtls_ecc_group_to_psa`
- `mbedtls_ecdsa_can_do`
- `mbedtls_ecdsa_der_to_raw`
- `mbedtls_ecdsa_raw_to_der`
- `mbedtls_ecdsa_sign`
- `mbedtls_ecdsa_sign_det_ext`
- `mbedtls_ecdsa_sign_det_restartable`
- `mbedtls_ecdsa_sign_restartable`
- `mbedtls_ecdsa_verify`
- `mbedtls_ecdsa_verify_restartable`
- `mbedtls_ecp_check_privkey`
- `mbedtls_ecp_check_pubkey`
- `mbedtls_ecp_check_pubkey_soft` *(only: f318)*
- `mbedtls_ecp_copy`
- `mbedtls_ecp_gen_privkey`
- `mbedtls_ecp_get_type`
- `mbedtls_ecp_group_free`
- `mbedtls_ecp_group_init`
- `mbedtls_ecp_group_load`
- `mbedtls_ecp_grp_id_list`
- `mbedtls_ecp_is_zero`
- `mbedtls_ecp_keypair_free`
- `mbedtls_ecp_keypair_init`
- `mbedtls_ecp_mul`
- `mbedtls_ecp_mul_restartable`
- `mbedtls_ecp_muladd`
- `mbedtls_ecp_muladd_restartable`
- `mbedtls_ecp_point_cmp`
- `mbedtls_ecp_point_free`
- `mbedtls_ecp_point_init`
- `mbedtls_ecp_point_read_binary`
- `mbedtls_ecp_point_write_binary`
- `mbedtls_ecp_read_key`
- `mbedtls_ecp_set_zero`
- `mbedtls_ecp_write_key_ext`
- `mbedtls_free`
- `mbedtls_gcm_auth_decrypt`
- `mbedtls_gcm_crypt_and_tag`
- `mbedtls_gcm_finish`
- `mbedtls_gcm_free`
- `mbedtls_gcm_init`
- `mbedtls_gcm_setkey`
- `mbedtls_gcm_starts`
- `mbedtls_gcm_update`
- `mbedtls_gcm_update_ad`
- `mbedtls_hmac_drbg_free`
- `mbedtls_hmac_drbg_init`
- `mbedtls_hmac_drbg_random`
- `mbedtls_hmac_drbg_random_with_add`
- `mbedtls_hmac_drbg_reseed`
- `mbedtls_hmac_drbg_seed_buf`
- `mbedtls_hmac_drbg_update`
- `mbedtls_md`
- `mbedtls_md_error_from_psa`
- `mbedtls_md_finish`
- `mbedtls_md_free`
- `mbedtls_md_get_size`
- `mbedtls_md_hmac_finish`
- `mbedtls_md_hmac_reset`
- `mbedtls_md_hmac_setup`
- `mbedtls_md_hmac_starts`
- `mbedtls_md_hmac_update`
- `mbedtls_md_info_from_type`
- `mbedtls_md_init`
- `mbedtls_md_setup`
- `mbedtls_md_starts`
- `mbedtls_md_update`
- `mbedtls_mpi_add_abs`
- `mbedtls_mpi_add_int`
- `mbedtls_mpi_add_mpi`
- `mbedtls_mpi_bitlen`
- `mbedtls_mpi_cmp_abs`
- `mbedtls_mpi_cmp_int`
- `mbedtls_mpi_cmp_mpi`
- `mbedtls_mpi_copy`
- `mbedtls_mpi_core_add`
- `mbedtls_mpi_core_add_if`
- `mbedtls_mpi_core_bigendian_to_host`
- `mbedtls_mpi_core_bitlen`
- `mbedtls_mpi_core_check_zero_ct`
- `mbedtls_mpi_core_cond_assign`
- `mbedtls_mpi_core_cond_swap`
- `mbedtls_mpi_core_exp_mod`
- `mbedtls_mpi_core_exp_mod_working_limbs`
- `mbedtls_mpi_core_fill_random`
- `mbedtls_mpi_core_from_mont_rep`
- `mbedtls_mpi_core_gcd_modinv_odd`
- `mbedtls_mpi_core_lt_ct`
- `mbedtls_mpi_core_mla`
- `mbedtls_mpi_core_montmul`
- `mbedtls_mpi_core_montmul_init`
- `mbedtls_mpi_core_random`
- `mbedtls_mpi_core_read_be`
- `mbedtls_mpi_core_read_le`
- `mbedtls_mpi_core_shift_l`
- `mbedtls_mpi_core_shift_r`
- `mbedtls_mpi_core_sub`
- `mbedtls_mpi_core_sub_int`
- `mbedtls_mpi_core_to_mont_rep`
- `mbedtls_mpi_core_uint_le_mpi`
- `mbedtls_mpi_core_write_be`
- `mbedtls_mpi_core_write_le`
- `mbedtls_mpi_div_mpi`
- `mbedtls_mpi_exp_mod`
- `mbedtls_mpi_exp_mod_soft`
- `mbedtls_mpi_fill_random`
- `mbedtls_mpi_free`
- `mbedtls_mpi_gcd`
- `mbedtls_mpi_gcd_modinv_odd`
- `mbedtls_mpi_gen_prime`
- `mbedtls_mpi_get_bit`
- `mbedtls_mpi_grow`
- `mbedtls_mpi_init`
- `mbedtls_mpi_inv_mod`
- `mbedtls_mpi_inv_mod_even_in_range`
- `mbedtls_mpi_inv_mod_odd`
- `mbedtls_mpi_is_prime_ext`
- `mbedtls_mpi_lsb`
- `mbedtls_mpi_lset`
- `mbedtls_mpi_mod_int`
- `mbedtls_mpi_mod_mpi`
- `mbedtls_mpi_mul_int`
- `mbedtls_mpi_mul_mpi`
- `mbedtls_mpi_random`
- `mbedtls_mpi_read_binary`
- `mbedtls_mpi_read_binary_le`
- `mbedtls_mpi_safe_cond_assign`
- `mbedtls_mpi_safe_cond_swap`
- `mbedtls_mpi_set_bit`
- `mbedtls_mpi_shift_l`
- `mbedtls_mpi_shift_r`
- `mbedtls_mpi_shrink`
- `mbedtls_mpi_size`
- `mbedtls_mpi_sub_abs`
- `mbedtls_mpi_sub_int`
- `mbedtls_mpi_sub_mpi`
- `mbedtls_mpi_swap`
- `mbedtls_mpi_write_binary`
- `mbedtls_mpi_write_binary_le`
- `mbedtls_ms_time`
- `mbedtls_mutex_free`
- `mbedtls_mutex_init`
- `mbedtls_mutex_lock`
- `mbedtls_mutex_unlock`
- `mbedtls_net_free`
- `mbedtls_net_init`
- `mbedtls_net_recv`
- `mbedtls_net_send`
- `mbedtls_oid_get_cipher_alg`
- `mbedtls_oid_get_ec_grp`
- `mbedtls_oid_get_ec_grp_algid`
- `mbedtls_oid_get_md_hmac`
- `mbedtls_oid_get_oid_by_md`
- `mbedtls_oid_get_pk_alg`
- `mbedtls_pem_free`
- `mbedtls_pem_init`
- `mbedtls_pem_read_buffer`
- `mbedtls_pk_can_do`
- `mbedtls_pk_can_do_psa`
- `mbedtls_pk_ecc_set_group`
- `mbedtls_pk_ecc_set_key`
- `mbedtls_pk_ecc_set_pubkey`
- `mbedtls_pk_free`
- `mbedtls_pk_get_bitlen`
- `mbedtls_pk_get_key_type`
- `mbedtls_pk_get_psa_attributes`
- `mbedtls_pk_get_type`
- `mbedtls_pk_import_into_psa`
- `mbedtls_pk_info_from_type`
- `mbedtls_pk_init`
- `mbedtls_pk_parse_key`
- `mbedtls_pk_parse_public_key`
- `mbedtls_pk_parse_subpubkey`
- `mbedtls_pk_psa_rsa_sign_ext`
- `mbedtls_pk_rsa_set_key`
- `mbedtls_pk_rsa_set_pubkey`
- `mbedtls_pk_set_pubkey_from_prv`
- `mbedtls_pk_setup`
- `mbedtls_pk_sign`
- `mbedtls_pk_sign_ext`
- `mbedtls_pk_sign_restartable`
- `mbedtls_pk_verify`
- `mbedtls_pk_verify_ext`
- `mbedtls_pk_verify_restartable`
- `mbedtls_pk_wrap_psa`
- `mbedtls_pkcs5_pbes2_ext`
- `mbedtls_pkcs5_pbkdf2_hmac_ext`
- `mbedtls_platform_zeroize`
- `mbedtls_poly1305_finish` *(only: f318)*
- `mbedtls_poly1305_free` *(only: f318)*
- `mbedtls_poly1305_init` *(only: f318)*
- `mbedtls_poly1305_starts` *(only: f318)*
- `mbedtls_poly1305_update` *(only: f318)*
- `mbedtls_psa_aead_abort`
- `mbedtls_psa_aead_decrypt`
- `mbedtls_psa_aead_encrypt`
- `mbedtls_psa_cipher_abort`
- `mbedtls_psa_cipher_decrypt_setup`
- `mbedtls_psa_cipher_encrypt_setup`
- `mbedtls_psa_cipher_finish`
- `mbedtls_psa_cipher_set_iv`
- `mbedtls_psa_cipher_update`
- `mbedtls_psa_crypto_free`
- `mbedtls_psa_ecdsa_sign_hash`
- `mbedtls_psa_ecdsa_verify_hash`
- `mbedtls_psa_ecp_export_key`
- `mbedtls_psa_ecp_export_public_key`
- `mbedtls_psa_ecp_generate_key`
- `mbedtls_psa_ecp_import_key`
- `mbedtls_psa_ecp_load_public_part`
- `mbedtls_psa_ecp_load_representation`
- `mbedtls_psa_external_get_random`
- `mbedtls_psa_ffdh_export_public_key`
- `mbedtls_psa_ffdh_generate_key`
- `mbedtls_psa_ffdh_import_key`
- `mbedtls_psa_ffdh_key_agreement`
- `mbedtls_psa_get_random`
- `mbedtls_psa_key_agreement_ecdh`
- `mbedtls_psa_mac_abort`
- `mbedtls_psa_mac_compute`
- `mbedtls_psa_mac_sign_finish`
- `mbedtls_psa_mac_sign_setup`
- `mbedtls_psa_mac_update`
- `mbedtls_psa_mac_verify_finish`
- `mbedtls_psa_mac_verify_setup`
- `mbedtls_psa_rsa_export_key`
- `mbedtls_psa_rsa_export_public_key`
- `mbedtls_psa_rsa_generate_key`
- `mbedtls_psa_rsa_import_key`
- `mbedtls_psa_rsa_load_representation`
- `mbedtls_psa_rsa_sign_hash`
- `mbedtls_psa_rsa_verify_hash`
- `mbedtls_rsa_check_privkey`
- `mbedtls_rsa_check_pubkey`
- `mbedtls_rsa_deduce_crt`
- `mbedtls_rsa_free`
- `mbedtls_rsa_gen_key`
- `mbedtls_rsa_get_len`
- `mbedtls_rsa_init`
- `mbedtls_rsa_parse_key`
- `mbedtls_rsa_parse_pubkey`
- `mbedtls_rsa_pkcs1_sign`
- `mbedtls_rsa_pkcs1_verify`
- `mbedtls_rsa_public`
- `mbedtls_rsa_rsassa_pkcs1_v15_sign`
- `mbedtls_rsa_rsassa_pkcs1_v15_verify`
- `mbedtls_rsa_rsassa_pss_sign_ext`
- `mbedtls_rsa_rsassa_pss_verify_ext`
- `mbedtls_rsa_set_padding`
- `mbedtls_rsa_validate_crt`
- `mbedtls_rsa_validate_params`
- `mbedtls_rsa_write_key`
- `mbedtls_rsa_write_pubkey`
- `mbedtls_sha256`
- `mbedtls_sha256_finish`
- `mbedtls_sha256_free`
- `mbedtls_sha256_init`
- `mbedtls_sha256_starts`
- `mbedtls_sha256_update`
- `mbedtls_ssl_add_hs_hdr_to_checksum`
- `mbedtls_ssl_check_cert_usage`
- `mbedtls_ssl_check_curve`
- `mbedtls_ssl_check_curve_tls_id`
- `mbedtls_ssl_check_timer`
- `mbedtls_ssl_cipher_to_psa`
- `mbedtls_ssl_ciphersuite_from_id`
- `mbedtls_ssl_ciphersuite_uses_ec`
- `mbedtls_ssl_conf_alpn_protocols`
- `mbedtls_ssl_conf_authmode`
- `mbedtls_ssl_conf_ca_cb`
- `mbedtls_ssl_conf_ca_chain`
- `mbedtls_ssl_conf_ciphersuites`
- `mbedtls_ssl_conf_own_cert`
- `mbedtls_ssl_conf_renegotiation`
- `mbedtls_ssl_conf_verify`
- `mbedtls_ssl_config_defaults`
- `mbedtls_ssl_config_free`
- `mbedtls_ssl_config_init`
- `mbedtls_ssl_decrypt_buf`
- `mbedtls_ssl_derive_keys`
- `mbedtls_ssl_encrypt_buf`
- `mbedtls_ssl_fetch_input`
- `mbedtls_ssl_finish_handshake_msg`
- `mbedtls_ssl_flush_output`
- `mbedtls_ssl_free`
- `mbedtls_ssl_get_bytes_avail`
- `mbedtls_ssl_get_ciphersuite_sig_alg`
- `mbedtls_ssl_get_ciphersuite_sig_pk_alg`
- `mbedtls_ssl_get_ciphersuite_sig_pk_psa_alg`
- `mbedtls_ssl_get_ciphersuite_sig_pk_psa_usage`
- `mbedtls_ssl_get_ecp_group_id_from_tls_id`
- `mbedtls_ssl_get_key_exchange_md_tls1_2`
- `mbedtls_ssl_get_max_out_record_payload`
- `mbedtls_ssl_get_mode_from_ciphersuite`
- `mbedtls_ssl_get_mode_from_transform`
- `mbedtls_ssl_get_output_max_frag_len`
- `mbedtls_ssl_get_peer_cert`
- `mbedtls_ssl_get_psa_curve_info_from_tls_id`
- `mbedtls_ssl_get_tls_id_from_ecp_group_id`
- `mbedtls_ssl_get_verify_result`
- `mbedtls_ssl_handle_message_type`
- `mbedtls_ssl_handle_pending_alert`
- `mbedtls_ssl_handshake`
- `mbedtls_ssl_handshake_client_step`
- `mbedtls_ssl_handshake_free`
- `mbedtls_ssl_handshake_server_step`
- `mbedtls_ssl_handshake_step`
- `mbedtls_ssl_handshake_wrapup`
- `mbedtls_ssl_handshake_wrapup_free_hs_transform`
- `mbedtls_ssl_hash_from_md_alg`
- `mbedtls_ssl_init`
- `mbedtls_ssl_list_ciphersuites`
- `mbedtls_ssl_md_alg_from_hash`
- `mbedtls_ssl_optimize_checksum`
- `mbedtls_ssl_parse_alpn_ext`
- `mbedtls_ssl_parse_certificate`
- `mbedtls_ssl_parse_change_cipher_spec`
- `mbedtls_ssl_parse_finished`
- `mbedtls_ssl_parse_server_name_ext`
- `mbedtls_ssl_parse_sig_alg_ext`
- `mbedtls_ssl_pend_fatal_alert`
- `mbedtls_ssl_pk_sig_alg_from_sig`
- `mbedtls_ssl_prepare_handshake_record`
- `mbedtls_ssl_read`
- `mbedtls_ssl_read_record`
- `mbedtls_ssl_read_version`
- `mbedtls_ssl_renegotiate`
- `mbedtls_ssl_reset_checksum`
- `mbedtls_ssl_reset_in_pointers`
- `mbedtls_ssl_reset_out_pointers`
- `mbedtls_ssl_send_alert_message`
- `mbedtls_ssl_session_free`
- `mbedtls_ssl_session_init`
- `mbedtls_ssl_set_bio`
- `mbedtls_ssl_set_calc_verify_md`
- `mbedtls_ssl_set_hostname`
- `mbedtls_ssl_set_timer`
- `mbedtls_ssl_setup`
- `mbedtls_ssl_sig_from_pk`
- `mbedtls_ssl_sig_from_pk_alg`
- `mbedtls_ssl_start_handshake_msg`
- `mbedtls_ssl_start_renegotiation`
- `mbedtls_ssl_tls12_get_preferred_hash_for_sig_alg`
- `mbedtls_ssl_tls12_write_client_hello_exts`
- `mbedtls_ssl_transform_free`
- `mbedtls_ssl_transform_init`
- `mbedtls_ssl_update_handshake_status`
- `mbedtls_ssl_update_in_pointers`
- `mbedtls_ssl_update_out_pointers`
- `mbedtls_ssl_validate_ciphersuite`
- `mbedtls_ssl_verify_certificate`
- `mbedtls_ssl_write`
- `mbedtls_ssl_write_alpn_ext`
- `mbedtls_ssl_write_certificate`
- `mbedtls_ssl_write_change_cipher_spec`
- `mbedtls_ssl_write_client_hello`
- `mbedtls_ssl_write_finished`
- `mbedtls_ssl_write_handshake_msg_ext`
- `mbedtls_ssl_write_record`
- `mbedtls_ssl_write_sig_alg_ext`
- `mbedtls_ssl_write_version`
- `mbedtls_to_psa_error`
- `mbedtls_x509_crt_check_extended_key_usage`
- `mbedtls_x509_crt_check_key_usage`
- `mbedtls_x509_crt_free`
- `mbedtls_x509_crt_init`
- `mbedtls_x509_crt_is_revoked`
- `mbedtls_x509_crt_parse`
- `mbedtls_x509_crt_parse_cn_inet_pton`
- `mbedtls_x509_crt_parse_der`
- `mbedtls_x509_crt_parse_der_nocopy`
- `mbedtls_x509_crt_verify_restartable`
- `mbedtls_x509_crt_verify_with_ca_cb`
- `mbedtls_x509_free_subject_alt_name`
- `mbedtls_x509_get_alg`
- `mbedtls_x509_get_ext`
- `mbedtls_x509_get_key_usage`
- `mbedtls_x509_get_name`
- `mbedtls_x509_get_ns_cert_type`
- `mbedtls_x509_get_rsassa_pss_params`
- `mbedtls_x509_get_serial`
- `mbedtls_x509_get_sig`
- `mbedtls_x509_get_sig_alg`
- `mbedtls_x509_get_subject_alt_name`
- `mbedtls_x509_get_subject_alt_name_ext`
- `mbedtls_x509_get_time`
- `mbedtls_x509_oid_get_md_alg`
- `mbedtls_x509_oid_get_sig_alg`
- `mbedtls_x509_oid_get_x509_ext_type`
- `mbedtls_x509_parse_subject_alt_name`
- `mbedtls_zeroize_and_free`
- `multi_heap_get_info`
- `nearbyintf`
- `nvs_close`
- `nvs_commit`
- `nvs_erase_all`
- `nvs_erase_key`
- `nvs_get_blob`
- `nvs_get_i8`
- `nvs_get_stats` *(only: am175, f318)*
- `nvs_get_str`
- `nvs_get_u16`
- `nvs_get_u32`
- `nvs_get_u8`
- `nvs_open`
- `nvs_release_iterator`
- `nvs_set_blob`
- `nvs_set_i8`
- `nvs_set_str`
- `nvs_set_u16`
- `nvs_set_u32`
- `nvs_set_u8`
- `pcTaskGetName`
- `powf`
- `psa_aead_decrypt`
- `psa_aead_encrypt`
- `psa_cipher_abort`
- `psa_cipher_decrypt_setup`
- `psa_cipher_encrypt_setup`
- `psa_cipher_finish`
- `psa_cipher_set_iv`
- `psa_cipher_update`
- `psa_copy_key`
- `psa_destroy_key`
- `psa_export_key`
- `psa_export_public_key`
- `psa_generate_key`
- `psa_generate_random`
- `psa_get_key_attributes`
- `psa_hash_abort`
- `psa_hash_clone`
- `psa_hash_compute`
- `psa_hash_finish`
- `psa_hash_setup`
- `psa_hash_update`
- `psa_import_key`
- `psa_key_derivation_abort`
- `psa_key_derivation_input_bytes`
- `psa_key_derivation_input_key`
- `psa_key_derivation_output_bytes`
- `psa_key_derivation_set_capacity`
- `psa_key_derivation_setup`
- `psa_mac_abort`
- `psa_mac_compute`
- `psa_mac_sign_finish`
- `psa_mac_sign_setup`
- `psa_mac_update`
- `psa_mac_verify_finish`
- `psa_mac_verify_setup`
- `psa_raw_key_agreement`
- `psa_reset_key_attributes`
- `psa_sign_hash`
- `psa_sign_message` *(only: f318)*
- `psa_verify_hash`
- `psa_verify_message`
- `roundf`
- `sin`
- `sinf`
- `sntp_enabled`
- `sntp_get_sync_interval`
- `spi_bus_add_device`
- `spi_bus_remove_device`
- `spi_device_acquire_bus`
- `spi_device_get_actual_freq` *(only: cores3, crow7, watcher)*
- `spi_device_get_trans_result`
- `spi_device_polling_end`
- `spi_device_polling_start`
- `spi_device_polling_transmit`
- `spi_device_queue_trans`
- `spi_device_release_bus`
- `spi_device_transmit` *(only: cores3, crow7, watcher)*
- `sqrt`
- `sqrtf`
- `stk_split`
- `stk_tz_offset`
- `stk_tz_parse`
- `tanf`
- `tanhf`
- `ulTaskGenericNotifyTake`
- `ulTaskGetIdleRunTimeCounterForCore`
- `vEventGroupDelete`
- `vRingbufferDelete`
- `vRingbufferDeleteWithCaps` *(only: am175, cores3, crow7, f318, lcd349, watcher)*
- `vRingbufferGetInfo`
- `vRingbufferReturnItem`
- `vStreamBufferDelete` *(only: f318)*
- `vStreamBufferGenericDeleteWithCaps` *(only: f318)*
- `vsnprintf` *(only: tab5)*
- `xEventGroupClearBits`
- `xEventGroupCreate`
- `xEventGroupSetBits`
- `xEventGroupWaitBits`
- `xRingbufferCreate` *(only: am175, am18, cores3, crow7, f318, lcd349, tab5)*
- `xRingbufferCreateStatic` *(only: am175, cores3, crow7, f318, lcd349, watcher)*
- `xRingbufferCreateWithCaps` *(only: am175, cores3, crow7, f318, lcd349, watcher)*
- `xRingbufferGetCurFreeSize`
- `xRingbufferReceive` *(only: am175, cores3, crow7, f318, lcd349)*
- `xRingbufferReceiveUpTo`
- `xRingbufferSend`
- `xStreamBufferGenericCreateStatic` *(only: f318)*
- `xStreamBufferGenericCreateWithCaps` *(only: f318)*
- `xStreamBufferGetStaticBuffers` *(only: f318)*
- `xStreamBufferReceive` *(only: f318)*
- `xStreamBufferSend` *(only: f318)*
- `xTimerCreate` *(only: cores3, crow7)*
- `xTimerGenericCommand` *(only: cores3, crow7)*
- `xTimerIsTimerActive` *(only: cores3, crow7)*

## Types and constants

The types and the constants of the main headers, with their field comments. They are in the headers: they need no ABI name.

### `app.h`

One screen of the arcade: the menu, a game, or the settings.

```c
typedef struct app {
    const char *name;
    bool landscape;                          // 640x172 if true, else 172x640
    void (*init)(void);                      // once at start-up, optional
    void (*enter)(int64_t now);              // each time the app opens
    void (*leave)(void);                     // optional
    void (*input)(const input_event_t *ev);  // logical coordinates
    void (*update)(int64_t now);
    void (*render)(int64_t now);
    void (*draw_icon)(int x, int y, int size);  // menu icon, landscape logical coordinates
    bool (*awake)(void);                        // optional: true = keep the screen on (music plays...), at most
                                                // AWAKE_MAX_MS (main.c) after the last touch, key or movement
    bool (*background)(void);                   // optional: true = run update() while the screen is off (the
                                                // speaker and the radio stay on; no render)
    bool (*keep_on)(void);                      // optional: true = the screen saver never turns the screen off
                                                // (SCENES with its SCREEN SAVER set to OFF)
    bool native;                                // it has a layout for a big native panel (gfx_native(), the AMOLED)
    uint8_t round;                              // it has a layout for a round panel (gfx_round(), the Watcher):
                                                // APP_ROUND; APP_ROUND_HI = the frame of the panel (gfx_w x gfx_h:
                                                // 466 x 466 on the AMOLED-1.75C, no scale; 412 on the Watcher)
    bool round_fit;                             // a round panel, no round layout: show the whole CoreS3 frame at
                                                // 1:1 inside the circle (not the zoom that cuts its corners)
    bool wheel;                                 // it reads the wheel itself (input_wheel*); else the wheel
                                                // is a left/right tilt and its button a tap in the middle
    uint8_t key;                                // APP_KEY_*: it reads the keys itself. APP_KEY_BOOT: the BOOT key
                                                // of the 3.49 (app_key_*: a jump in a platform game; the key opens no
                                                // CHAT in it). APP_KEY_TWO: also the second key of the board (the
                                                // StopWatch: KEY A at 10 o'clock, KEY B at 2 o'clock; app_keys_read):
                                                // KEY B is no BACK then (BACK = the power key)
    bool run;                                   // the settings panel (sysui.h): the app runs on under the panel
                                                // (a timer, a music tool, a call); false = it stops there, and its
                                                // clock stops too (also true while a radio link is on: main.c)
    uint8_t needs;                              // APP_NEEDS_*: the menu hides the app if the board has not got it
} app_t;
```

```c
#define strlcpy tfn_host_strlcpy
#define APP_ROUND    1
#define APP_ROUND_HI 2
#define APP_KEY_BOOT 1
#define APP_KEY_TWO  3    // (the BOOT key and the second key)
#define APP_NEEDS_BAR 0x01    // the 172 x 640 bar screen (its layout is for that shape only)
#define APP_NEEDS_IMU 0x02    // the motion sensor (no use without it)
```

### `input.h`

```c
typedef enum {
    IN_DOWN,  // finger on the panel
    IN_MOVE,  // finger moved (sent each poll while it moves)
    IN_UP,    // finger off the panel
    IN_TAP,   // short touch with little travel (sent after IN_UP)
    IN_LONG,  // finger held still for LONG_PRESS_MS (sent while the finger is down)
    IN_KEY,   // a key of a keyboard (the Tab5 keyboard): x = the key (INK_*), y = the modifiers (INM_*);
              // an app that has no use for keys does nothing with it (the apps with app_t.wheel also get the arrows
              // as wheel steps and Enter as a wheel push)
} input_kind_t;
```

THE KEYS OF IN_KEY (x): a letter, a digit or a sign is its ASCII code (Shift already in it); then these

```c
enum {
    INK_BKSP = 8,
    INK_TAB = 9,
    INK_ENTER = 13,
    INK_ESC = 27,
    INK_DEL = 127,
    INK_UP = 0x101,
    INK_DOWN,
    INK_LEFT,
    INK_RIGHT,
    INK_HOME,
    INK_END,
    INK_PGUP,
    INK_PGDN,
    INK_INS,
    INK_F1 = 0x111,  // INK_F1 .. INK_F1 + 11 = F12
};
```

the modifiers of IN_KEY (y)

```c
enum {
    INM_SHIFT = 1,
    INM_CTRL = 2,
    INM_ALT = 4,
    INM_GUI = 8
};
```

```c
typedef struct {
    input_kind_t kind;
    int16_t x, y;  // physical coordinates in the queue; main.c changes them to logical
    int64_t t_ms;
} input_event_t;
```

```c
typedef struct {
    bool down;
    int64_t down_ms;   // time of the last press
    int64_t up_ms;     // time of the last release
    uint32_t presses;  // +1 for each press
} input_end_t;
```

```c
#define LONG_PRESS_MS 350
#define INPUT_END_PX 120
#define INPUT_MAX_POINTS 5
```

### `gfx.h`

Logical orientation. All drawing uses logical coordinates.

```c
typedef enum {
    ORIENT_PORTRAIT,       // 172 x 640, physical layout
    ORIENT_PORTRAIT_FLIP,  // 172 x 640, turned 180 degrees
    ORIENT_LAND_A,         // 640 x 172, logical down = physical -x
    ORIENT_LAND_B,         // 640 x 172, logical down = physical +x
} orient_t;
```

### `settings.h`

```c
typedef struct {
    uint8_t volume;      // 0..100
    uint8_t brightness;  // 10..255
    bool mute;
    bool auto_rotate;  // pick the upright side with the IMU
    uint8_t sleep;     // screensaver: index into SLEEP_SECONDS (0 = never)
} settings_t;
```

### `audio.h`

```c
typedef enum {
    // the block game
    SFX_MOVE,
    SFX_ROTATE,
    SFX_SOFT_DROP,
    SFX_LOCK,
    SFX_HARD_DROP,
    SFX_LINE1,
    SFX_LINE2,
    SFX_LINE3,
    SFX_4LINES,
    SFX_LEVEL_UP,
    SFX_GAME_OVER,
    SFX_START,
    // menu
    SFX_CLICK,
    SFX_BACK,
    // runner
    SFX_JUMP,
    SFX_JUMP2,
    SFX_COIN,
    SFX_DIE,
    SFX_STOMP,
    SFX_SPRING,
    SFX_POWERUP,
    SFX_SHIELD_HIT,
    SFX_CRUMBLE,
    // tilt maze
    SFX_BUMP,
    SFX_HOLE,
    SFX_CHECKPOINT,
    SFX_WIN,
    // stack
    SFX_PLACE,
    SFX_CUT,
    // hop
    SFX_BOING,
    SFX_SHOOT,
    SFX_FALL,
    // drive
    SFX_CRASH,
    SFX_BEEP,
    SFX_GO,
    // shake
    SFX_GIGGLE,
    SFX_WHOA,
    SFX_SCREAM,
    SFX_TICK,
    // prism
    SFX_STAR,
    SFX_SWITCH,
    SFX_FLAP,
    SFX_COUNT,
} sfx_t;
```

```c
typedef enum {
    W_SQUARE,
    W_PULSE,
    W_TRI,
    W_NOISE,
    W_SAW,
    W_SINE,
    W_SAMPLE
} wave_t;
```

```c
enum {
    AUDIO_PERC,
    AUDIO_SUSTAIN
};
```

```c
typedef struct {
    uint32_t delay;  // samples from the start of the current block
    uint32_t dur;    // samples
    float f0, f1;    // Hz, sweep from f0 to f1
    uint8_t wave;    // wave_t
    uint8_t vol;     // 0..100
    uint16_t attack_ms;
    uint8_t shape;  // AUDIO_PERC: decay to 0; AUDIO_SUSTAIN: hold, fade at the end
    uint8_t lp;     // low-pass: 0 = off, 1 = very dark .. 255 = open
    uint8_t group;  // 0 = none; a group can be released together
    uint8_t hp;     // high-pass: 0 = off, 1 = low cut .. 255 = only the highest
    // W_SAMPLE: mono 16-bit samples at AUDIO_SAMPLE_RATE; rate 1.0 = the original pitch
    const int16_t *sample;
    uint32_t sample_len;
    float rate;
    bool loop;
} audio_voice_t;
```

```c
typedef struct {
    uint16_t t;    // start, ms from the start of the tune
    uint16_t dur;  // ms
    uint8_t note;  // MIDI note (60 = C4). W_NOISE: the noise rate as a note
    int8_t bend;   // pitch sweep over the note, semitones (0 = none)
    uint8_t wave;  // wave_t, + TUNE_HOLD
    uint8_t vol;   // 0..100
} tune_note_t;
```

```c
typedef struct {
    uint16_t clocks;
    uint8_t audc, audf, audv;
} tia_step_t;
```

```c
#define AUDIO_SAMPLE_RATE 24000
#define AUDIO_BLOCK       120    // frames per block (5 ms)
#define TUNE_HOLD 0x80    // add to .wave: the note holds and fades at its end (not a decay)
```

### `tunes.h`

```c
typedef enum {
    TUNE_RUN,
    TUNE_HOP,
    TUNE_KNIGHT,
    TUNE_DRIVE,
    TUNE_PONG,
    TUNE_STACK,
    TUNE_PRISM,
    TUNE_TILT,
    TUNE_SPLAT,
    TUNE_SHAKE,
    TUNE_RALLY,
    TUNE_ZAP,
    TUNE_ECHO,
    TUNE_WOBBLE,
    TUNE_KABOOM,
    TUNE_WHACK,
    TUNE_TILES,
    TUNE_MERGE,
    TUNE_BUBBLE,
    TUNE_BURGER,
    TUNE_PINBALL,
    TUNE_SAFE,
    TUNE_POUR,
    TUNE_EGG,
    TUNE_MORSE,
    TUNE_BRASS,
    TUNE_TENNIS,
    TUNE_BITS,
    TUNE_SIGHT,
    TUNE_SKY,
    TUNE_OHM,
    TUNE_ROPE,
    TUNE_CRUISE,
    TUNE_FIGHT,
    TUNE_QUEST,
    TUNE_FIGHT_GO,
    TUNE_FIGHT_KO,
    TUNE_FIGHT_WIN,
    TUNE_FIGHT_LOSE,
    TUNE_GRAINS,
    TUNE_WRONG,
    TUNE_FIGHT_VS,  // FIGHT: the VS screen
    TUNE_PIXEL_GO,  // PIXEL: a game or a review starts
    TUNE_WRONG_GO,  // WRONG ROOM: a level starts
    TUNE_COUNT,
} tune_t;
```

### `imu.h`

A hit: a sharp jerk of the board. x, y in the logical frame of the current orientation, z = into the screen; g = the peak size.

```c
typedef struct {
    float x, y, z, g;
    int64_t t_us;
} imu_hit_t;
```

A snap: the board moves fast and then stops at once (like the flick of a towel). Loose things in the board then continue in the direction of the move. x, y: unit direction of the move in the logical frame; v: the top speed in m/s.

```c
typedef struct {
    float x, y, v;
    int64_t t_us;
} imu_snap_t;
```

### `mfont.h`

```c
typedef struct {
    uint16_t cp;
    uint8_t adv4;
    int8_t ox, oy;
    uint8_t w, h;
    uint32_t off;
} mglyph_t;
```

```c
typedef struct {
    uint8_t asc, line;
    uint16_t n;
    const mglyph_t *g;
    const uint8_t *a4;
} mfont_t;
```

### `kfont.h`

```c
typedef struct {
    uint16_t cp;
    uint8_t adv4;
    int8_t ox, oy;
    uint8_t w, h;
    uint32_t off;
} kglyph_t;
```

```c
typedef struct {
    uint8_t asc, line;
    uint16_t n;
    const kglyph_t *g;
    const uint8_t *a4;
} kfont_t;
```

### `sysui.h`

the items of an app in the panel (the options of a game are ONLY in the panel). An app gives a short list of its own items; the panel shows them as chips under VOLUME and BRIGHTNESS (a page; more items than the chips of the layout: a MORE chip turns the pages). The app task only. PI_PICK  a choice of 2-4 values (a tap = the next value): ZOOM, LANGUAGE, TILT, LEVEL PI_ACT   a button that acts at once (a safe action), then the panel closes: THE TITLE of a game that waits PI_ACT2  a button with a loss (RESTART, QUIT, NEW GAME, RESIGN): a still hold of 1 s (a fill shows it) acts; a short tap only shows HOLD (a thumb that misses a neighbour, also twice, loses nothing). The Watcher wheel: two pushes (the first shows PUSH AGAIN). Then the panel closes. Each chip acts when the finger comes off the glass on it. Text: English and Hebrew (the panel speaks the language of the app: sysui.c app_hebrew()).

```c
enum {
    PI_PICK,
    PI_ACT,
    PI_ACT2
};
```

the items of an app in the panel (the options of a game are ONLY in the panel). An app gives a short list of its own items; the panel shows them as chips under VOLUME and BRIGHTNESS (a page; more items than the chips of the layout: a MORE chip turns the pages). The app task only. PI_PICK  a choice of 2-4 values (a tap = the next value): ZOOM, LANGUAGE, TILT, LEVEL PI_ACT   a button that acts at once (a safe action), then the panel closes: THE TITLE of a game that waits PI_ACT2  a button with a loss (RESTART, QUIT, NEW GAME, RESIGN): a still hold of 1 s (a fill shows it) acts; a short tap only shows HOLD (a thumb that misses a neighbour, also twice, loses nothing). The Watcher wheel: two pushes (the first shows PUSH AGAIN). Then the panel closes. Each chip acts when the finger comes off the glass on it. Text: English and Hebrew (the panel speaks the language of the app: sysui.c app_hebrew()).

```c
typedef struct {
    uint8_t kind;         // PI_*
    uint8_t id;           // the number of the item for the app (the callbacks get it)
    uint8_t n;            // PI_PICK: the number of values (2..4)
    uint8_t def;          // PI_PICK with a key: the value when the store has no key
    const char *name[2];  // the name: English, Hebrew (UTF-8)
    const char *const
            *vals;    // PI_PICK: the names of the values, two for each: vals[2 * v] English, vals[2 * v + 1] Hebrew
    const char *key;  // PI_PICK: the store key of the value (the panel reads it, and writes it before set()); NULL:
                      // the value comes from get()
} pitem_t;
```

the items of an app in the panel (the options of a game are ONLY in the panel). An app gives a short list of its own items; the panel shows them as chips under VOLUME and BRIGHTNESS (a page; more items than the chips of the layout: a MORE chip turns the pages). The app task only. PI_PICK  a choice of 2-4 values (a tap = the next value): ZOOM, LANGUAGE, TILT, LEVEL PI_ACT   a button that acts at once (a safe action), then the panel closes: THE TITLE of a game that waits PI_ACT2  a button with a loss (RESTART, QUIT, NEW GAME, RESIGN): a still hold of 1 s (a fill shows it) acts; a short tap only shows HOLD (a thumb that misses a neighbour, also twice, loses nothing). The Watcher wheel: two pushes (the first shows PUSH AGAIN). Then the panel closes. Each chip acts when the finger comes off the glass on it. Text: English and Hebrew (the panel speaks the language of the app: sysui.c app_hebrew()).

```c
typedef struct {
    const pitem_t *items;
    uint8_t n;
    bool (*shown)(int id);  // the items that show now (NULL: all), for example RESTART only in a level
    int (*get)(int id);     // the value of a PI_PICK with no key
    void (*set)(int id,
                int v);  // a PI_PICK has the value v (the store key is written already); a PI_ACT / PI_ACT2 acts (v 0)
    void (*opened)(void);  // the panel begins to show (NULL: nothing): for example a sound of the app stops
    void (*resume)(void);  // the panel went away (back to the app): for example a tilt game takes the zero again
} pitems_t;
```

### `storage.h`

```c
#define STORAGE_MIDI "/data/midi"    // MIDI files from the web page, for TILES
```

## Header helpers

These functions are `static inline` in the headers. An app can use them with no ABI name.

### `app.h`

```c
static inline size_t tfn_host_strlcpy(char *d, const char *s, size_t n);
```

strlcpy of its own: an app file can call only the names of the app ABI (strlcpy is not one), and the C library of the host tests on Windows has none

```c
static inline float icon_time(void);
```

The time for the animated menu icons, in seconds (it starts again after 1000 s).

### `gfx.h`

```c
static inline bool gfx_round(void);
```

A round layout now (BOARD_ROUND and the native frame): only the circle of diameter gfx_w (centre gfx_w / 2, gfx_h / 2) shows on the panel.

```c
static inline bool gfx_in_circle(int x, int y, int margin);
```

True when (x, y) is inside the round panel, at least margin px from its edge.

```c
static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b);
```

A colour of the frame buffer from 8-bit red, green and blue (RGB565, the two bytes swapped for the SPI bus).

```c
static inline float fcos(float x);
```

The fast cosine: `fsin(x + pi / 2)`.

```c
static inline bool orient_is_landscape(orient_t o);
```

True for ORIENT_LAND_A and ORIENT_LAND_B.

### `uikit.h`

```c
static inline bool ui_hit(int x, int y, int rx, int ry, int rw, int rh, int m);
```

true when (x, y) is in the box rx, ry, rw x rh, or less than m px out of it (a margin for a thumb)
