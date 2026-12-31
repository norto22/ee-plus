/* update_window.inc - EE+ 3.13.0 (#133): the update's page: version, size, date and the release's notes, then the
 * download with its progress. The notes come from GitHub and are only ever drawn as plain text. */

#define UP_TOP 214                          /* the notes' parchment */
#define UP_BOTTOM (LH - 190)
static int g_up_hover, g_up_scroll, g_up_max;       /* 1: update now, 2: close; how far the notes are scrolled */

/* "Check for updates", or the status line: the page when there is a version to show, else a look */
static void up_open(void)
{
    if (g_update == 0 && g_upd_look != LOOK_READY) { update_ask(); return; }
    g_page = 2;
    g_up_hover = g_up_scroll = 0;
}

static void up_btn(int b, float *x, float *y, float *w, float *h) { btn_rect(b, x, y, w, h); }      /* where Play and Exit are */
static int up_hit(int mx, int my)
{
    float x = mx / g_scale, y = my / g_scale, bx, by, bw, bh;
    for (int b = 1; b <= 2; b++) {
        if (b == 1 && !g_update_click()) continue;
        up_btn(b, &bx, &by, &bw, &bh);
        if (inside(x, y, bx, by, bw, bh)) return b;
    }
    return 0;
}

/* "Version 9.1.0  ·  512 MB  ·  2 January 2027", with what is known of it */
static void up_facts(wchar_t *out, size_t n)
{
    static const wchar_t *const month[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July",
                                              L"August", L"September", L"October", L"November", L"December" };
    int k = wfmt(out, n, L"Version %s", update_version()), y, m, d;
    if (g_upd_size) k += wfmt(out + k, n - k, L"   \x00b7   %llu MB", (g_upd_size + (1 << 19)) >> 20);
    if (swscanf(g_upd_date, L"%4d-%2d-%2d", &y, &m, &d) == 3 && m >= 1 && m <= 12) wfmt(out + k, n - k, L"   \x00b7   %d %s %d", d, month[m - 1], y);
}

static void up_notes(void)
{
    const wchar_t *t = g_upd_notes[0] ? g_upd_notes :
        L"The notes could not be read here. They are on the release's page on GitHub.";
    UINT fmt = DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL | DT_EXPANDTABS | DT_NOPREFIX;
    RECT area = { L2F(48), L2F(UP_TOP + 14), L2F(LW - 48), L2F(UP_BOTTOM - 14) }, all = area;
    SelectObject(g_fdc, f_label);
    SetTextColor(g_fdc, cref(LOOK_INK));
    SetBkMode(g_fdc, TRANSPARENT);
    DrawTextW(g_fdc, t, -1, &all, fmt | DT_CALCRECT);
    g_up_max = (int)((all.bottom - area.bottom) / (g_scale * SS)) + 1;
    if (g_up_max < 0) g_up_max = 0;
    if (g_up_scroll > g_up_max) g_up_scroll = g_up_max;
    RECT r = { area.left, area.top - L2F((float)g_up_scroll), area.right, all.bottom };
    SaveDC(g_fdc);
    IntersectClipRect(g_fdc, area.left, area.top, area.right, area.bottom);
    DrawTextW(g_fdc, t, -1, &r, fmt);
    RestoreDC(g_fdc, -1);
}

static void up_paint(void)
{
    Look l = frame();
    look_dark(&l, (Place){ 0, 106, LW, LH - 106 });
    wchar_t s[256];
    wfmt(s, 256, L"A newer " EEP_W(EEP_NAME) L" is out");
    text(f_sub, LOOK_TITLE, 28, 122, LW - 56, 32, DT_LEFT | DT_SINGLELINE | DT_VCENTER, s);
    up_facts(s, 256);
    text(f_label, LOOK_LIGHT, 28, 164, LW - 56, 24, DT_LEFT | DT_SINGLELINE, s);
    look_sunk(&l, (Place){ 28, UP_TOP, LW - 56, UP_BOTTOM - UP_TOP }, LOOK_PARCHMENT, 14);
    up_notes();
    if (g_up_max) text(f_hint2, LOOK_SOFT, 28, UP_BOTTOM + 6, LW - 56, 20, DT_RIGHT | DT_SINGLELINE, L"Mouse wheel or arrow keys: more");

    float x, y, w, h;
    if (g_update == 2) {                                     /* the progress bar */
        LONG p = g_upd_pct;
        look_sunk(&l, (Place){ 28, UP_BOTTOM + 34, LW - 56, 24 }, LOOK_FIELD, 0);
        if (p > 0) look_fill(&l, (Place){ 30, UP_BOTTOM + 36, (LW - 60) * (p > 100 ? 100 : p) / 100.0f, 20 }, LOOK_SILVER, 10);
    }
    if (g_update != 1) {
        update_line(s, 256);
        if (g_update == 2) wcscat(s, L"   Setup opens by itself when this is done.");
        text(f_hint, LOOK_TITLE, 28, UP_BOTTOM + 66, LW - 56, 24, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, s);
    } else text(f_hint, LOOK_SOFT, 28, UP_BOTTOM + 66, LW - 56, 24, DT_LEFT | DT_SINGLELINE,
                L"Setup updates every copy of the game and keeps your settings.");
    up_btn(2, &x, &y, &w, &h);
    oval_button(f_btn, (Place){ x, y, w, h }, g_up_hover == 2, L"Close");
    if (g_update_click()) {
        up_btn(1, &x, &y, &w, &h);
        oval_button(f_btn, (Place){ x, y, w, h }, g_up_hover == 1, g_update == 3 ? L"Try again" : L"Update now");
    }
}

static void up_scroll(HWND h, int by)
{
    g_up_scroll += by;
    if (g_up_scroll > g_up_max) g_up_scroll = g_up_max;
    if (g_up_scroll < 0) g_up_scroll = 0;
    InvalidateRect(h, NULL, FALSE);
}
static void up_click(HWND h, int mx, int my)
{
    int b = up_hit(mx, my);
    if (b == 1) update_now(h);
    else if (b == 2) g_page = 0;
    InvalidateRect(h, NULL, FALSE);
}
static void up_key(HWND h, WPARAM vk)
{
    int page = UP_BOTTOM - UP_TOP - 60;
    if (vk == VK_ESCAPE) { g_page = 0; InvalidateRect(h, NULL, FALSE); }
    else if (vk == VK_RETURN) { update_now(h); InvalidateRect(h, NULL, FALSE); }
    else if (vk == VK_UP || vk == VK_DOWN) up_scroll(h, vk == VK_UP ? -40 : 40);
    else if (vk == VK_PRIOR || vk == VK_NEXT) up_scroll(h, vk == VK_PRIOR ? -page : page);
    else if (vk == VK_HOME || vk == VK_END) up_scroll(h, vk == VK_HOME ? -g_up_max : g_up_max);
}
