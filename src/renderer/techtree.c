/* techtree.c - EE+ 3.9: the tech tree in the game
 *
 * F11 (in a match) shows what each age brings and where: for every building the new units, research,
 * buildings and wonders of that age, with their price. It opens on the player's own age; Left / Right
 * (or the arrows at the top) go through the ages, Esc or F11 closes it. While it is open the game gets
 * no input (as with the settings panel).
 *
 * The list is made from the mod's rules (techtree.h, tools/gen_techtree.py); The Art of Conquest has its own, with 15
 * ages (techtree_aoc.h, from its own data, which EE+ does not change). The names come from the
 * game's own Language.dll, so a game in another language shows its own names.
 * [Renderer] TechTree=0 turns it off; TechTreeKey=F9 / F10 / F11 picks the key.
 */
#include "canvas.h"
#include <stdlib.h>
#include <wchar.h>
#include "techtree.h"
#include "techtree_aoc.h"
#include "game.h"

#define LW 2560.0f
#define LH 1440.0f
static volatile LONG s_open;
static int s_age;                         /* 0..13, The Art of Conquest 0..14 */
static float s_k = 1, s_ox, s_oy;
static ID3D11Texture2D *s_tex;
static ID3D11ShaderResourceView *s_srv;
static int s_tw, s_th;
static unsigned s_hash;
static RECT s_prev, s_next, s_close;      /* in the layout's pixels */

static const wchar_t *AGE[15] = { L"Prehistoric Age", L"Stone Age", L"Copper Age", L"Bronze Age", L"Dark Age", L"Middle Age",
                                  L"Renaissance", L"Imperial Age", L"Industrial Age", L"Atomic Age - WW I", L"Atomic Age - WW II",
                                  L"Atomic Age - Modern", L"Digital Age", L"Nano Age", L"Space Age" };
static const unsigned short AGE_LANG[15] = { 9065, 0, 9167, 0, 0, 0, 0, 9153, 0, 0, 0, 0, 0, 0, 30159 };
/* the running game's list */
#define TT_CARDS 32                       /* more than the places of either list */
_Static_assert(TT_NPLACE <= TT_CARDS && TT_AOC_NPLACE <= TT_CARDS, "TT_CARDS");
typedef struct { const TTPlace *place; const TTItem *item; int places, items; } Tree;
static Tree tree(void)
{
    if (ON_AOC) return (Tree){ tt_aoc_place, tt_aoc_item, TT_AOC_NPLACE, TT_AOC_NITEM };
    return (Tree){ tt_place, tt_item, TT_NPLACE, TT_NITEM };
}

static int tt_on(void)
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "TechTree", 1, ini) != 0;
    }
    return v;
}
/* the key that opens it, as a DirectInput key code and a Windows key code */
int techtree_key_code(int *vk)
{
    static int dik = -1, v;
    if (dik < 0) {
        char ini[MAX_PATH], k[16];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        GetPrivateProfileStringA("Renderer", "TechTreeKey", "F11", k, sizeof k, ini);
        dik = 0x57; v = VK_F11;
        if (!_stricmp(k, "F9")) { dik = 0x43; v = VK_F9; }
        else if (!_stricmp(k, "F10")) { dik = 0x44; v = VK_F10; }
        else if (!_stricmp(k, "F8")) { dik = 0x42; v = VK_F8; }
        if (!tt_on()) dik = 0;
    }
    if (vk) *vk = v;
    return dik;
}

static HMODULE lang_dll(void)
{
    static HMODULE h;
    static int tried;
    if (!h && !tried) {
        tried = 1;
        h = GetModuleHandleA("Language.dll");
        if (!h) {
            char p[MAX_PATH];
            snprintf(p, sizeof p, "%s\\Language.dll", g_dir);
            h = LoadLibraryExA(p, NULL, LOAD_LIBRARY_AS_DATAFILE);
        }
    }
    return h;
}
static void name_of(unsigned id, const char *en, wchar_t *out, int n)
{
    out[0] = 0;
    HMODULE h = lang_dll();
    if (h && id) LoadStringW(h, id, out, n);
    if (!out[0]) MultiByteToWideChar(CP_ACP, 0, en, -1, out, n);
}

/* 3.9.6: the name of age e (1..15) for the top bar's next-age tooltip (matchinfo.c) */
void techtree_age_name(int e, wchar_t *out, int n)
{
    out[0] = 0;
    if (e < 1 || e > EE_AGES) return;
    name_of(AGE_LANG[e - 1], "", out, n);
    if (!out[0]) _snwprintf(out, n, L"%s", AGE[e - 1]);
}

int techtree_capture(void) { return s_open; }
void techtree_toggle(void)
{
    if (s_open) { s_open = 0; return; }
    if (!tt_on() || !mi_in_match()) return;
    s_age = g_epoch >= 1 && g_epoch <= EE_AGES ? g_epoch - 1 : 0;
    s_hash = 0;
    s_open = 1;
}
void techtree_key(int dik)
{
    if (dik == 0x01 || dik == techtree_key_code(NULL)) s_open = 0;              /* Esc, the key */
    else if (dik == 0xcb && s_age > 0) s_age--;                                  /* Left */
    else if (dik == 0xcd && s_age < EE_AGES - 1) s_age++;                                 /* Right */
}
static int inr(const RECT *r, float x, float y) { return x >= r->left && x < r->right && y >= r->top && y < r->bottom; }
void techtree_click(float wx, float wy)
{
    float x = (wx - s_ox) / s_k, y = (wy - s_oy) / s_k;
    if (inr(&s_prev, x, y) && s_age > 0) s_age--;
    else if (inr(&s_next, x, y) && s_age < EE_AGES - 1) s_age++;
    else if (inr(&s_close, x, y)) s_open = 0;
}

/* ------------------------------------------------------------------ drawing (GDI, into a texture) */
static float S;                                   /* layout pixels -> texture pixels */
static HFONT font(float px, int bold)
{
    return CreateFontW(-(int)(px * S), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, LOOK_FACE);
}
static void fillr(HDC dc, float x, float y, float w, float h, COLORREF c)
{
    RECT r = { (LONG)(x * S), (LONG)(y * S), (LONG)((x + w) * S), (LONG)((y + h) * S) };
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}
static int text(HDC dc, HFONT f, COLORREF c, float x, float y, float w, float h, UINT fl, const wchar_t *s)
{
    SelectObject(dc, f);
    SetTextColor(dc, c);
    RECT r = { (LONG)(x * S), (LONG)(y * S), (LONG)((x + w) * S), (LONG)((y + h) * S) };
    return DrawTextW(dc, s, -1, &r, fl | DT_NOPREFIX);
}
static float text_w(HDC dc, HFONT f, const wchar_t *s)
{
    SIZE z = { 0, 0 };
    SelectObject(dc, f);
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &z);
    return z.cx / S;
}

/* a name too long for its place beside the price goes on a second line, when the place has one */
static void item_name(HDC dc, HFONT f, Place at, const wchar_t *nm)
{
    int two = at.h > 28 && text_w(dc, f, nm) > at.w;
    text(dc, f, C(LOOK_INK), at.x, at.y, at.w, two ? at.h : 28, DT_LEFT | DT_END_ELLIPSIS | (two ? DT_WORDBREAK : DT_SINGLELINE), nm);
}
static const COLORREF RESCOL[5] = { C(0xa3441c), C(0x7a5a2c), C(0x6a675c), C(0x8a6a08), C(0x4e6472) };
static const wchar_t *RESL[5] = { L"F", L"W", L"S", L"G", L"I" };
static const wchar_t *KIND[5] = { L"Research", L"Unit", L"", L"Building", L"Wonder" };
static const COLORREF KINDC[5] = { C(0x3d5c8c), C(0x3f6b34), 0, C(0x7a5a2c), C(0x8f1f16) };   /* on parchment */

typedef struct { int place, n, idx[64]; float h; } Card;
/* what each building of the shown age has, and its card's height; how many cards */
static int fill_cards(const Tree *t, Card *cards)
{
    int nc = 0;
    for (int p = 0; p < t->places; p++) {
        Card *c = &cards[nc];
        c->place = p; c->n = 0;
        for (int i = 0; i < t->items && c->n < 64; i++)
            if (t->item[i].age == s_age && t->item[i].place == p) c->idx[c->n++] = i;
        if (!c->n) continue;
        c->h = 64 + c->n * 50 + 12;
        nc++;
    }
    return nc;
}

static void render(int W, int H)
{
    S = s_k;
    int w = W, h = H;
    Canvas cv;
    if (!canvas_open(&cv, w, h, 0)) return;
    HDC dc = cv.dc;
    DWORD *px = cv.px;
    Look look = canvas_look(&cv, S), *l = &look;
    look_dark(l, (Place){ 0, 0, w / S + 1, h / S + 1 });
    SetBkMode(dc, TRANSPARENT);
    float ox = s_ox / S, oy = s_oy / S;           /* the layout's corner in layout pixels (the picture is the whole window) */
    HFONT f_title = look_font(60 * S, 1, 1), f_age = look_font(34 * S, 1, 1), f_nav = font(22, 1), f_hint = font(19, 0), f_card = look_font(28 * S, 1, 1),
          f_item = font(20, 1), f_eff = font(17, 0), f_tag = font(13, 1), f_cost = font(18, 1), f_empty = font(22, 0);
    HGDIOBJ of = SelectObject(dc, f_title);
    look_stone(l, (Place){ 0, 0, w / S + 1, oy + 184 });
    look_fill(l, (Place){ 0, 0, w / S + 1, 2 }, LOOK_EDGE_HI, 0);
    look_trim(l, 0, oy + 184, w / S + 1);
    text(dc, f_title, C(LOOK_INK), ox + 80, oy + 22, 900, 76, DT_LEFT | DT_SINGLELINE, L"Tech tree");
    wchar_t an[64], line[160];
    name_of(AGE_LANG[s_age], "", an, 64);
    if (!an[0]) wcscpy(an, AGE[s_age]);
    int mine = g_epoch - 1 == s_age;
    _snwprintf(line, 160, L"%s%s", an, mine ? L", your age" : L"");
    text(dc, f_age, C(LOOK_BLUE), ox + 82, oy + 98, 1400, 46, DT_LEFT | DT_SINGLELINE, line);
    text(dc, f_hint, C(LOOK_INK), ox + 84, oy + 146, 1600, 30, DT_LEFT | DT_SINGLELINE,
         L"What this age brings, and where. The left and right arrow keys go to the other ages, Esc closes.");
    /* the arrows and close, top right */
    SetRect(&s_prev, (int)(LW - 80 - 3 * 230 - 40), 52, (int)(LW - 80 - 2 * 230 - 40), 104);
    SetRect(&s_next, (int)(LW - 80 - 2 * 230 - 20), 52, (int)(LW - 80 - 230 - 20), 104);
    SetRect(&s_close, (int)(LW - 80 - 230), 52, (int)(LW - 80), 104);
    const RECT *bt[3] = { &s_prev, &s_next, &s_close };
    wchar_t bl[3][48];
    _snwprintf(bl[0], 48, s_age > 0 ? L"<   %s" : L"", s_age > 0 ? AGE[s_age - 1] : L"");
    int more = s_age < EE_AGES - 1;
    _snwprintf(bl[1], 48, more ? L"%s   >" : L"", more ? AGE[s_age + 1] : L"");
    wcscpy(bl[2], L"Close");
    for (int i = 0; i < 3; i++) {
        int on = i == 2 || (i == 0 ? s_age > 0 : more);
        float x = ox + bt[i]->left, y = oy + bt[i]->top, bw = (float)(bt[i]->right - bt[i]->left), bh = (float)(bt[i]->bottom - bt[i]->top);
        DWORD ink = look_button(l, (Place){ x, y, bw, bh }, on ? LOOK_NORMAL : LOOK_OFF);
        text(dc, f_nav, C(ink), x, y, bw, bh, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, bl[i]);
    }
    {   /* the ages, as a row of marks under the header */
        float x0 = ox + 80, ww = LW - 160, y = oy + 214;
        const int ages = EE_AGES;
        for (int a = 0; a < ages; a++) {
            float x = x0 + a * ww / ages;
            fillr(dc, x + 2, y, ww / ages - 4, a == s_age ? 6 : 3, a == s_age ? C(LOOK_TITLE) : a == g_epoch - 1 ? C(LOOK_SILVER) : C(LOOK_SUNK));
        }
    }
    /* the cards: one per building, in four columns (each card goes to the shortest column) */
    static Card cards[TT_CARDS];
    const Tree t = tree();
    int nc = fill_cards(&t, cards);
    const int NCOL = 4;
    float colw = (LW - 160 - (NCOL - 1) * 28) / NCOL, coly[4];
    for (int i = 0; i < NCOL; i++) coly[i] = 240;
    if (!nc) text(dc, f_empty, C(LOOK_LIGHT), ox + 80, oy + 260, 1600, 40, DT_LEFT | DT_SINGLELINE, L"Nothing new in this age.");
    for (int ci = 0; ci < nc; ci++) {
        Card *c = &cards[ci];
        int col = 0;
        for (int i = 1; i < NCOL; i++) if (coly[i] < coly[col]) col = i;
        float x = ox + 80 + col * (colw + 28), y = oy + coly[col];
        if (coly[col] + c->h > LH - 40) {                     /* no room: shorten it */
            float room = LH - 40 - coly[col];
            if (room < 120) continue;
            c->n = (int)((room - 76) / 50);
            c->h = room;
        }
        coly[col] += c->h + 24;
        look_fill(l, (Place){ x, y, colw, c->h }, LOOK_PAGE, 12);
        look_edges(l, (Place){ x, y, colw, c->h }, 2, LOOK_LINE, LOOK_LINE);
        wchar_t pn[96];
        name_of(t.place[c->place].lang, t.place[c->place].en, pn, 96);
        if (t.place[c->place].obj == 32) wcscpy(pn, L"Built by citizens");
        text(dc, f_card, C(LOOK_BLUE), x + 22, y + 14, colw - 40, 34, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, pn);
        fillr(dc, x + 22, y + 54, colw - 44, 1, C(LOOK_RULE));
        for (int j = 0; j < c->n; j++) {
            const TTItem *it = &t.item[c->idx[j]];
            float iy = y + 64 + j * 50;
            wchar_t nm[200], *eff = NULL;
            name_of(it->lang, it->en, nm, 200);
            wchar_t *colon = it->kind == 0 || it->kind == 4 ? wcschr(nm, L':') : NULL;   /* "Irrigation: +15% Farm Gather Rate" */
            if (colon) { *colon = 0; eff = colon + 1; while (*eff == L' ') eff++; }
            /* the price, right */
            float cx = x + colw - 18;
            for (int r = 4; r >= 0; r--) {
                if (!it->cost[r]) continue;
                wchar_t v[16];
                _snwprintf(v, 16, L"%d", it->cost[r]);
                float tw = text_w(dc, f_cost, v), lw = text_w(dc, f_tag, RESL[r]);
                cx -= tw;
                text(dc, f_cost, C(LOOK_INK), cx, iy + 2, tw + 2, 24, DT_LEFT | DT_SINGLELINE, v);
                cx -= lw + 4;
                text(dc, f_tag, RESCOL[r], cx, iy + 6, lw + 2, 20, DT_LEFT | DT_SINGLELINE, RESL[r]);
                cx -= 14;
            }
            float tagw = text_w(dc, f_tag, KIND[it->kind]) + 14;
            fillr(dc, x + 22, iy + 5, tagw, 18, C(LOOK_PARCHMENT));
            text(dc, f_tag, KINDC[it->kind], x + 22, iy + 5, tagw, 18, DT_CENTER | DT_VCENTER | DT_SINGLELINE, KIND[it->kind]);
            float nx = x + 22 + tagw + 10;
            item_name(dc, f_item, (Place){ nx, iy, cx - nx - 8, eff ? 28 : 48 }, nm);
            if (eff) text(dc, f_eff, C(0x57503c), nx, iy + 25, x + colw - 18 - nx, 24, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, eff);
        }
    }
    SelectObject(dc, of);
    HFONT fs[] = { f_title, f_age, f_nav, f_hint, f_card, f_item, f_eff, f_tag, f_cost, f_empty };
    for (unsigned i = 0; i < sizeof fs / sizeof fs[0]; i++) DeleteObject(fs[i]);
    GdiFlush();
    for (size_t i = 0; i < (size_t)w * h; i++) px[i] |= 0xff000000u;
    ui_upload(px, w, h, &s_tex, &s_srv, &s_tw, &s_th);
    canvas_close(&cv);
}

void techtree_release(void) { SAFE_RELEASE(s_srv); SAFE_RELEASE(s_tex); s_tw = s_th = 0; s_hash = 0; }

/* panel.c, on the window's picture */
void techtree_draw(int W, int H)
{
    if (!s_open) return;
    if (!mi_in_match()) { s_open = 0; return; }
    float k = H / LH;
    if (LW * k > W) k = W / LW;
    s_k = k;
    s_ox = (float)(int)((W - LW * k) / 2); s_oy = (float)(int)((H - LH * k) / 2);
    unsigned hsh = (unsigned)s_age * 31u + (unsigned)W * 7u + (unsigned)H * 13u + (unsigned)g_epoch * 101u + 1;
    if (!s_tex || hsh != s_hash) { render(W, H); s_hash = hsh; }
    if (s_srv) { RECT d = { 0, 0, s_tw, s_th }; quad_draw(s_srv, &d, NULL, s_tw, s_th, 4, W, H, NULL); }
}
