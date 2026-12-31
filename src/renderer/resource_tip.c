/* resource_tip.c - EE+ 3.13.0: the tooltip over a resource, drawn from what resource.c counted */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "canvas.h"
#include "resource.h"
#include "army_cmd.h"                        /* mi_over_add */
#include "../look.h"

/* -------- the tooltip */
static const wchar_t *const RNAME[5] = { L"Food", L"Wood", L"Stone", L"Gold", L"Iron" };
static const DWORD RCOLOUR[5] = { 0xe08a5c, 0xc8a070, 0xc4c2b8, 0xecc94e, 0xb9bfc0 };
static Shown s_tip;
static unsigned s_hash;
static struct { int r, rate, n; ResRow row[3]; } s_now;
#define TW 380
#define TH(n) (80 + 26 * (n))

static void row_text(wchar_t *b, int size, const ResRow *row, int each)
{
    wchar_t rate[24] = L"";
    if (row->rate >= 0) _snwprintf(rate, 23, each ? L"+%d / min" : L"+%d", row->rate);
    if (each) { _snwprintf(b, size, L"%ls", row->rate >= 0 ? rate : L"-"); return; }
    int n = row->boats ? row->boats : row->workers;
    const wchar_t *who = row->boats ? (n == 1 ? L"boat" : L"boats") : (n == 1 ? L"citizen" : L"citizens");
    if (row->name[0] == L'F' && row->name[1] == L'i') who = n == 1 ? L"boat" : L"boats";
    _snwprintf(b, size, row->rate >= 0 ? L"%d %ls, %ls" : L"%d %ls", n, who, rate);
}
static void paint(const Look *l)
{
    float s = l->s, h = (float)TH(s_now.n);
    int r = s_now.r;
    HFONT head = look_font(22 * s, 1, 1), big = look_font(21 * s, 1, 0), lab = look_font(17 * s, 0, 0), small = look_font(15 * s, 0, 0);
    wchar_t b[64];
    look_raised(l, (Place){ 0, 0, TW, h }, LOOK_DARK, 26);
    ui_label(l, (Ink){ head, RCOLOUR[r] }, (Place){ 20, 12, 200, 28 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, RNAME[r]);
    if (s_now.rate >= 0) _snwprintf(b, 63, L"+%d / min", s_now.rate); else wcscpy(b, L"Measuring");
    ui_label(l, (Ink){ big, s_now.rate > 0 ? LOOK_LIGHT : LOOK_SOFT }, (Place){ 20, 12, TW - 40, 28 }, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, b);
    for (int i = 0; i < s_now.n; i++) {
        Place p = { 20, 46.0f + i * 26, TW - 40, 24 };
        row_text(b, 63, &s_now.row[i], r && i);
        ui_label(l, (Ink){ lab, LOOK_SOFT }, p, DT_LEFT | DT_SINGLELINE | DT_VCENTER, s_now.row[i].name);
        ui_label(l, (Ink){ lab, LOOK_LIGHT }, p, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, b);
    }
    ui_label(l, (Ink){ small, LOOK_SOFT }, (Place){ 20, h - 28, TW - 40, 20 }, DT_LEFT | DT_SINGLELINE, L"Over the last 3 minutes of game time");
    DeleteObject(head); DeleteObject(big); DeleteObject(lab); DeleteObject(small);
}

void res_tip_show(int r, int x, int y_bottom, float f, int screen_w)
{
    memset(&s_now, 0, sizeof s_now);
    s_now.r = r; s_now.rate = res_rate(r); s_now.n = res_rows(r, s_now.row);
    unsigned hs = 2166136261u;
#define MIX(v) hs = (hs ^ (unsigned)(v)) * 16777619u
    MIX(r); MIX(s_now.rate); MIX((int)(f * 1000));
    for (int i = 0; i < s_now.n; i++) { MIX(s_now.row[i].workers); MIX(s_now.row[i].boats); MIX(s_now.row[i].rate); }
#undef MIX
    if (!s_tip.tex || hs != s_hash) { canvas_over((SIZE){ (int)(TW * f + 0.5f), (int)(TH(s_now.n) * f + 0.5f) }, f, paint, 0, &s_tip); s_hash = hs; }
    if (!s_tip.srv) return;
    if (x < 4) x = 4;
    if (x + s_tip.w > screen_w - 4) x = screen_w - 4 - s_tip.w;
    mi_over_add(&s_tip, x, y_bottom - s_tip.h);
}
void res_release(void) { SAFE_RELEASE(s_tip.srv); SAFE_RELEASE(s_tip.tex); s_tip.w = s_tip.h = 0; s_hash = 0; res_reset(); }
