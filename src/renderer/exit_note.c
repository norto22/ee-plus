/* exit_note.c - EE+ 3.13.0: the launcher is told that the game is ending (start.inc). A game that hangs after that,
   with its window still open, can then be told from one that is only busy loading: an event named after the process
   is set when the player presses Exit Game or the game calls exit. Frames that go on after the press (the player
   changed their mind) take it back. */
#include "d3d11_backend.h"
#include "../product.h"
#include <stdio.h>

static HANDLE s_event;
static double s_pressed;                                  /* Exit Game was pressed then; 0: not, or it is certain */

void ee_exit_begins(int sure)
{
    char name[64];
    snprintf(name, sizeof name, "Local\\" EEP_DIR "-exit-%lu", GetCurrentProcessId());
    if (!s_event) s_event = CreateEventA(NULL, TRUE, FALSE, name);
    if (s_event) SetEvent(s_event);
    s_pressed = sure ? 0 : ee_now();
}
void ee_exit_frame(void)
{
    if (s_pressed <= 0 || ee_now() - s_pressed < 2000) return;
    s_pressed = 0;
    if (s_event) ResetEvent(s_event);
}
