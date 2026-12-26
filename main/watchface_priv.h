#pragma once
// THE WATCH FACE HOME: the parts that watchface.c (the state, the touches, the slides, the edit mode) and
// watchface_face.c (the faces and their settings) share. Only these files include it.
#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"

// the faces in the order of the edit mode
enum {
    WF_DIGITAL,
    WF_RETRO,
    WF_CHRONO,
    WF_PC,  // COMPUTER: the load of the computer that is linked (watchface_lcd.h)
    WF_FACES
};
int wff_face(void);         // the chosen face (the store key "ck_face": SETUP > CLOCK > WATCH FACE sets it too)
void wff_choose(int face);  // (saved)
const char *wff_name(int face);
// draw a face into buf (gfx_w x gfx_h; NULL = the frame)
void wff_draw(int face, uint16_t *buf);
void wff_light(int64_t now);  // a tap: the light of RETRO LCD
int wff_period(int face);     // ms from now to the next frame of the face
// the settings of a face: the rows of its page
int wff_rows(int face);
void wff_row(int face, int row, const char **name, char *val, int n, uint16_t *swatch);  // swatch: 0 = none
void wff_row_next(int face, int row);                                                    // a tap: the next value
void wff_init(void);
