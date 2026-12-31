/* A made-up game for the page tests: forms with controls, a pointer and a screen (page.h's PageGame). */
#include "../../src/renderer/page.h"
#include "check.h"
#include <stdlib.h>
#include <string.h>

typedef struct { int id, mode, event, fired, sounds; const wchar_t *name; char text[64]; } Ctl;
typedef struct { int id, n; Ctl c[96]; } Form;
static Form *g_form;
static float g_mx, g_my;
static int g_w = 1920, g_h = 1080, g_off;

static void *f_form(void) { return g_form; }
static int f_form_id(void *f) { return ((Form *)f)->id; }
static void *f_control(void *f, int id)
{
    Form *fm = f;
    for (int i = 0; i < fm->n; i++) if (fm->c[i].id == id) return &fm->c[i];
    return NULL;
}
static int f_controls(void *f, void **out, int max)
{
    Form *fm = f;
    int n = 0;
    for (; n < fm->n && n < max; n++) out[n] = &fm->c[n];
    return n;
}
static int f_id(void *c) { return ((Ctl *)c)->id; }
static int f_shown(void *c) { return ((Ctl *)c)->mode; }
static void f_set_shown(void *c, int m) { ((Ctl *)c)->mode = m; }
static int f_has_event(void *c, int e) { return ((Ctl *)c)->event == e; }
static void f_fire(void *c, int e) { (void)e; ((Ctl *)c)->fired++; }
static void f_sound(void *c) { ((Ctl *)c)->sounds++; }
static void f_name(void *c, wchar_t *out, int cap) { _snwprintf(out, cap, L"%ls", ((Ctl *)c)->name ? ((Ctl *)c)->name : L""); out[cap - 1] = 0; }
static void f_get_text(void *c, char *out, int cap) { snprintf(out, cap, "%s", ((Ctl *)c)->text); }
static void f_set_text(void *c, const char *t) { snprintf(((Ctl *)c)->text, 64, "%s", t); }
static int f_pointer(float *x, float *y) { *x = g_mx; *y = g_my; return 1; }
static wchar_t f_key_char(int dik) { return dik == 0x1e ? L'a' : dik == 0x30 ? L'b' : dik == 0x39 ? L' ' : 0; }
static int f_screen(int *w, int *h) { *w = g_w; *h = g_h; return 1; }
static int f_enabled(const char *name) { (void)name; return !g_off; }
static const PageGame fake = { f_form, f_form_id, f_control, f_controls, f_id, f_shown, f_set_shown, f_has_event, f_fire,
                               f_sound, f_name, f_get_text, f_set_text, f_pointer, f_key_char, f_screen, f_enabled };

static void add(Form *f, int id, const wchar_t *name)
{
    f->c[f->n] = (Ctl){ .id = id, .mode = 1, .event = 0x3f0, .name = name };
    f->n++;
}
static PagePart g_part[256];
static int g_parts;
static const PagePart *part_with(int id)
{
    g_parts = page_parts(g_part, 256);
    for (int i = 0; i < g_parts; i++) if (g_part[i].id == id) return &g_part[i];
    return NULL;
}
/* the pointer onto a part, at this place down it (0.5: the middle) */
static int point_at(int id, float down)
{
    const PagePart *a = part_with(id);
    if (!a) return 0;
    float s = page_shown_page()->look.s;
    g_mx = (a->r.x + a->r.w / 2) * s;
    g_my = (a->r.y + a->r.h * down) * s;
    page_frame();
    return 1;
}
static int click(int id) { if (!point_at(id, 0.5f)) return 0; page_click(); page_frame(); return 1; }
static void key(int dik) { page_key(dik); page_frame(); }

/* no two parts over each other, all on the screen, and every text in its box */
static int layout_fine(const char *what)
{
    int bad = 0;
    g_parts = page_parts(g_part, 256);
    const Page *p = page_shown_page();
    for (int i = 0; i < g_parts; i++) {
        Place a = g_part[i].r;
        if (a.x < 0 || a.y < 0 || a.x + a.w > p->w + 0.5f || a.y + a.h > p->h + 0.5f) bad++, printf("    part %d leaves the screen\n", g_part[i].id);
        for (int j = i + 1; j < g_parts; j++) {
            Place b = g_part[j].r;
            if (g_part[i].overlay != g_part[j].overlay) continue;
            if (a.x < b.x + b.w - 0.5f && b.x < a.x + a.w - 0.5f && a.y < b.y + b.h - 0.5f && b.y < a.y + a.h - 0.5f)
                bad++, printf("    parts %d and %d overlap\n", g_part[i].id, g_part[j].id);
        }
    }
    if (page_misfits()) bad++, printf("    %d texts do not fit\n", page_misfits());
    if (!g_parts) bad++;
    char line[128];
    snprintf(line, sizeof line, "%s: nothing overlaps, leaves the screen or is cut off (%dx%d)", what, g_w, g_h);
    CHECK(line, !bad);
    return !bad;
}
/* the page as a picture, to be looked at: build/tests/page_<name>_<w>x<h>.bmp */
static void picture(const char *name)
{
    int w, h;
    const DWORD *px = page_pixels(&w, &h);
    char path[MAX_PATH];
    snprintf(path, sizeof path, "build/tests/page_%s_%dx%d.bmp", name, w, h);
    FILE *f = px ? fopen(path, "wb") : NULL;
    if (!f) return;
    BITMAPFILEHEADER bf = { 0x4d42, 54 + (DWORD)w * h * 4, 0, 0, 54 };
    BITMAPINFOHEADER bi = { sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0 };
    fwrite(&bf, sizeof bf, 1, f);
    fwrite(&bi, sizeof bi, 1, f);
    fwrite(px, 4, (size_t)w * h, f);
    fclose(f);
}
static const int SIZES[4][2] = { { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 } };
