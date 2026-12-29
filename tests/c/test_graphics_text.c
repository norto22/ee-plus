/* text.c: the letters' texture when it is full, long texts, no memory, and the chat's shifted messages.
   GDI draws the letters for real; Direct3D is made of counters. */
#include "test_graphics_fake.h"
static int t_batches;
static DWORD t_last_hash;
static void note_batch(ID3D11Buffer *vb, UINT n, ID3D11ShaderResourceView *srv, int dark);
#define text_draw_batch note_batch
static int t_no_memory;                                   /* the next so many reallocations fail */
static void *test_realloc(void *p, size_t n) { return t_no_memory > 0 && t_no_memory-- ? NULL : realloc(p, n); }
static int t_no_malloc;
static void *test_malloc(size_t n) { return t_no_malloc ? NULL : malloc(n); }
#define realloc test_realloc
#define malloc test_malloc
#include "../../src/renderer/text.c"
#undef malloc
#undef realloc
#include "check.h"

static int t_quads;
static void note_batch(ID3D11Buffer *vb, UINT n, ID3D11ShaderResourceView *srv, int dark) { (void)vb; (void)srv; (void)dark; t_batches++; t_quads += (int)n / 6; t_last_hash = (DWORD)ncache; }

static HDC dc;
static void begin(void) { text_session_begin(dc); }
static void say(int x, int y, const char *s, const RECT *clip) { draw_text(dc, x, y, clip ? ETO_CLIPPED : 0, clip, s, (UINT)strlen(s), NULL, 0); }

static void full_table(void)
{
    /* every quad of a session must be drawn before the letters it points at are thrown away */
    begin();
    t_batches = t_quads = 0;
    int said = 0;
    for (int i = 0; t_batches == 0 && i < 20000; i++) { char s[16]; snprintf(s, sizeof s, "%05d", i); say(5, 200, s, NULL); said++; }
    int queued = nverts / 6;
    CHECK("when the letters' texture is full, the text so far is drawn first", t_batches == 1 && t_quads == said - 1 && queued == 1);
    CHECK("then it starts over", ncache == 1 && (shelf_y == 0 || t_last_hash > 0));
    text_session_end();
    CHECK("no text is lost", t_quads == said);
}

static void full_picture(void)
{
    /* large letters fill the texture long before the table is full */
    HGDIOBJ old = SelectObject(dc, CreateFontA(-90, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Tahoma"));
    begin();
    t_batches = t_quads = 0;
    int said = 0;
    for (int i = 0; t_batches == 0 && i < 2000 && ncache < CACHE_SLOTS / 2; i++) { char s[16]; snprintf(s, sizeof s, "%03dWWWW", i); say(5, 200, s, NULL); said++; }
    CHECK("the same when large letters fill it", t_batches == 1 && t_quads == said - 1 && nverts == 6);
    text_session_end();
    DeleteObject(SelectObject(dc, old));
}

static void long_text(void)
{
    char s[1400];
    for (int i = 0; i < 1399; i++) s[i] = (char)('a' + i % 26);
    s[1399] = 0;
    begin();
    int before = ncache;
    CHECK("a long text is drawn", draw_text(dc, 0, 300, 0, NULL, s, 1399, NULL, 0) && nverts / 6 >= 2);
    int entries = ncache;
    int y = shelf_y, x = shelf_x;
    CHECK("in pieces that are kept", entries >= before + 3);
    draw_text(dc, 0, 300, 0, NULL, s, 1399, NULL, 0);
    CHECK("the second time takes no new room", ncache == entries && shelf_y == y && shelf_x == x);
    text_session_end();
    INT dx[300];
    for (int i = 0; i < 300; i++) dx[i] = 5;
    begin();
    draw_text(dc, 0, 330, 0, NULL, s, 300, dx, 0);
    const TVert *last = &verts[nverts - 6];
    CHECK("the last piece stands where the widths put it", last->x > 5 * 200 && last->x < 5 * 300);
    entries = ncache;
    draw_text(dc, 0, 330, 0, NULL, s, 300, dx, 0);
    CHECK("and is kept too", ncache == entries);
    text_session_end();
    CHECK("two-byte characters are not cut", piece_len(dc, s, 1399, NULL, 0, 0) <= MAX_KEY);
}

static void no_memory(void)
{
    begin();
    say(5, 400, "first", NULL);
    int have = capverts;
    capverts = nverts;                                    /* the list is full, and there is no memory for a longer one */
    t_no_memory = 1;
    say(5, 420, "second", NULL);
    CHECK("no memory for more text: the text so far stays", verts && nverts == 6);
    capverts = have;
    t_no_malloc = 1;
    int n = ncache;
    say(5, 440, "third, never seen", NULL);
    CHECK("no memory to keep a text: no crash", ncache == n);
    t_no_malloc = 0;
    text_session_end();
}

static void chat(void)
{
    RECT clip = { 40, 300, 700, 400 };
    SIZE name;
    GetTextExtentPoint32A(dc, "Napoleon: ", 10, &name);
    begin();
    say(40, 320, "Napoleon: ", &clip);
    say(name.cx, 320, "attack now", &clip);               /* the game's place: without the window's left edge */
    const TVert *t = &verts[nverts - 6];
    CHECK("a chat message starts after the player's name", nverts == 12 && t->x >= 40 + name.cx - 3 && t->x <= 40 + name.cx + 12);
    begin();
    say(40, 320, "Napoleon: ", &clip);
    say(40 + name.cx, 320, "attack now", &clip);
    t = &verts[nverts - 6];
    CHECK("one that is right already stays", t->x >= 40 + name.cx - 3 && t->x <= 40 + name.cx + 12);
    begin();
    say(40, 320, "Napoleon: ", &clip);
    say(name.cx, 340, "attack now", &clip);
    CHECK("a text on another line stays", verts[nverts - 6].x < name.cx + 12);
    begin();
    say(name.cx, 320, "attack now", &clip);
    CHECK("without a name it stays", verts[nverts - 6].x < name.cx + 12);
    begin();
    say(40, 320, "Napoleon: ", &clip);
    say(300, 320, "score 12", &clip);
    CHECK("a column further right stays", verts[nverts - 6].x < 312);
    RECT edge = { 0, 300, 700, 400 };
    begin();
    say(0, 320, "Napoleon: ", &edge);
    say(name.cx, 320, "attack now", &edge);
    CHECK("in a window at the screen's edge nothing moves", verts[nverts - 6].x < name.cx + 12);
    text_session_end();
}

int main(void)
{
    f_start();
    cfg.text_mode = 1; cfg.text_contrast = 1;
    InitializeCriticalSection(&G.cs);
    fake_create_device(NULL, 0, NULL, 0, NULL, 0, 0, &G.dev, &G.fl, &G.ctx);
    G.rt_w = 1920; G.rt_h = 1080;
    real_ExtTextOutA = ExtTextOutA; real_ExtTextOutW = ExtTextOutW;
    f_max_width = 100;
    int tries = f_textures;
    CHECK("no video memory for the letters is noticed", !atlas_init() && !atlas_init() && f_textures == tries + 1);
    f_max_width = 1 << 30;
    g_target_gen++;
    sdc = CreateCompatibleDC(NULL);
    dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), 1920, -1080, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    void *bits;
    SelectObject(dc, CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    CHECK("letters have a texture", atlas_init());
    long_text();
    no_memory();
    chat();
    full_table();
    full_picture();
    ID3D11Texture2D *old = atlas;
    text_device_release();
    begin();
    say(5, 500, "again", NULL);
    CHECK("after a new device the letters are made again", atlas && atlas != old && nverts == 6 && ncache == 1);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), (UINT)g_failed);
    return g_failed;
}
