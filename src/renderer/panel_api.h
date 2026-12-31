/* panel_api.h - the F12 panel's options for EE+'s Settings page (page_settings.c): the same rows and switches,
   the same live change. Between panel_settings_open and panel_settings_keep, panel_settings_drop takes every
   change back. */
#ifndef EEPLUS_PANEL_API_H
#define EEPLUS_PANEL_API_H
#include <wchar.h>

enum { PO_PRESET, PO_AA, PO_SHADOWS, PO_AO, PO_WORLD, PO_WATER, PO_WEATHER, PO_FPS, PO_VSYNC, PO_COUNTER };
#define PO_SWITCHES 7

/* a row: its choices (0: no such row) and which one is chosen (-1: none of them) */
int panel_option(int row, const wchar_t **label, const wchar_t *const **choice, int *chosen);
void panel_option_choose(int row, int choice);
int panel_switch(int k, const wchar_t **label);           /* a living-world switch: on or off */
void panel_switch_flip(int k);
void panel_settings_open(void);
void panel_settings_keep(void);                           /* into the settings file */
void panel_settings_drop(void);
void panel_settings_default(void);

#endif
