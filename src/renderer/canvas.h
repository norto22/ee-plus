/* canvas.h - the pictures of EE+'s own HUD parts: drawn with GDI in memory, shown as textures.
   Sizes are in layout pixels, s is the scale from them to the picture's. */
#ifndef EEPLUS_CANVAS_H
#define EEPLUS_CANVAS_H
#include "d3d11_backend.h"
#include "look.h"

#define KEY 0x00ff00ffu                                          /* "nothing here" in a picture that gets an alpha */
#define C(rgb) RGB((rgb) >> 16 & 255, (rgb) >> 8 & 255, (rgb) & 255)
#define NOLINE ((COLORREF)-1)                                    /* also: no filling */

typedef struct { HDC dc; HBITMAP bm; HGDIOBJ old; DWORD *px; int w, h; } Canvas;
int canvas_open(Canvas *c, int w, int h, DWORD rgb);             /* w x h pixels of one colour; 0: no memory */
void canvas_close(Canvas *c);
Look canvas_look(const Canvas *c, float s);                      /* to draw the parts of look.h on it */
HFONT ui_font(float px, int bold);
void ui_box(HDC dc, float s, float x, float y, float w, float h, float r, COLORREF fill, COLORREF line, int lw);
void ui_text(HDC dc, float s, HFONT f, COLORREF c, float x, float y, float w, float h, UINT fmt, const wchar_t *t);
/* the texture a picture is shown as, kept by its owner */
typedef struct { ID3D11Texture2D *tex; ID3D11ShaderResourceView *srv; int w, h; } Shown;
/* one line on a small slab of stone, head letters of it in a colour of their own; least: the slab's smallest width */
typedef struct { const wchar_t *line; int head; DWORD colour; float k; int least; } Plate;
void ui_plate(const Plate *p, Shown *to);
/* px into the texture, which is made again when its size changes; 0: no texture */
int ui_upload(const DWORD *px, int w, int h, ID3D11Texture2D **tex, ID3D11ShaderResourceView **srv, int *tw, int *th);
/* a picture drawn at twice the size of the texture, on KEY: made half as large, KEY as see-through, the rest with this
   alpha; gamma: for the game's picture, whose brightness is applied later */
void canvas_show(Canvas *c, int alpha, int gamma, ID3D11Texture2D **tex, ID3D11ShaderResourceView **srv, int *tw, int *th);
/* a picture that lies over the game's own stone: painted on black and on white, which tells how much of it is there */
void canvas_over(SIZE size, float s, void (*paint)(const Look *l), int gamma, Shown *to);
/* light text of the game's kind, with its shadow */
void ui_label(const Look *l, Ink ink, Place p, UINT fmt, const wchar_t *t);

#endif
