#pragma once
// SETUP > UPDATES (updater_page.c, CONFIG_TFN_UPDATER, a round panel): the state, CHECK NOW or INSTALL, the daily
// check, the night install, the server, GO BACK.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "input.h"

void updater_page_open(void);
bool updater_page_input(const input_event_t *ev);  // true when the page closes (BACK)
void updater_page_update(int64_t now);
void updater_page_render(void);
void updater_page_row_text(char *out, size_t n);  // the short state for the row of SETUP
