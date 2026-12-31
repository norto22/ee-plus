/* army_input.h - Esc and the army commands' keys and clicks, for panel.c's input hooks (army_input.c) */
#ifndef EEPLUS_ARMY_INPUT_H
#define EEPLUS_ARMY_INPUT_H
#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0700
#endif
#include <windows.h>
#include <dinput.h>

void army_keys_state(BYTE *k);
void army_mouse_state(DIMOUSESTATE *m, int pressed);      /* pressed: the left button has just gone down for the game */
int army_key_event(DIDEVICEOBJECTDATA *e, int keep);      /* 1: the game gets it */
void army_button_event(DIDEVICEOBJECTDATA *e);
void army_message(MSG *m, int sc, int down);
#endif
