/* The Scenario Editor on the whole screen: what its editor*.c files share. */
#ifndef EE_PLUS_EDITOR_H
#define EE_PLUS_EDITOR_H
#include "d3d11_backend.h"
#include "build.h"

#define MODES         AT(0x8adfc0)  /* 32 bytes for each of the editor's tools: +0 its panel, +0x1d a whole page */
#define FORM_VT       AT(0x82f7b4)  /* EEUIFScenarioEditor */
#define FORM_DRAW     AT(0x58f0d0)  /* its slot 6: the ground of the tools, or of a whole page */

/* the screen the game builds its editor for, and where the tools under the map start: The Art of Conquest's editor is
   the same, on a bigger screen */
#define DESIGN_W      PICK(800, 1024)
#define DESIGN_H      PICK(600, 768)
#define MAP_H         PICK(438, 606)

typedef struct { float b, l, r, t; } ERect;      /* as GERectangle: bottom, left, right, top */
typedef struct { int up, w, h; } EditorScreen;   /* the editor's screen is up, and its size */
extern EditorScreen g_editor;

/* editor_place.c */
int editor_size(int w, int h, int *out_w, int *out_h);
ERect shifted(ERect r, float dx, float dy);
ERect editor_place(int group, ERect d, int w, int h);
void editor_view(float *v, int w, int h);

/* editor_form.c */
void editor_fit_form(BYTE *form);

/* editor_draw.c */
long __fastcall editor_on_draw(BYTE *form, void *edx, const ERect *part);

#endif
