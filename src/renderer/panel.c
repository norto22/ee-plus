/* panel.c - EE+ 3.1: the settings panel inside the game (F12)
 *
 * F12 opens a panel over the game to change the frame-rate limit and counter, vertical sync,
 * anti-aliasing, shadows, ambient occlusion, the world look, water and weather, and (3.3) the
 * living-world switches: fire light, heat shimmer, soft smoke, wind, cloud shadows, wet & snow, terrain detail. Every change is
 * seen at once; closing the panel (Done, F12 or Esc) saves the settings in eeplus_renderer.ini,
 * changing only the values (comments stay), the same way the launcher does.
 *
 * Input: the game reads the mouse and keyboard with DirectInput. While the panel is open the
 * DirectInput devices hand the game no input (the panel uses it), and F12 never reaches the game.
 * This is done by replacing GetDeviceState / GetDeviceData in DirectInput's device method table.
 * The panel is drawn on the window's picture only, never into the game's own buffers.
 */
#define DIRECTINPUT_VERSION 0x0700
#include "canvas.h"
#include "army_cmd.h" /* 3.13.0: army commands and Esc */
#include "army_input.h"
#include "page.h"     /* EE+ pages: they take keys and buttons while one is up */
#include "panel_api.h" /* EE+ pages: the panel's options on the Settings page */
#include <dinput.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ settings rows */
enum { P_PRESET, P_AA, P_SHADOWS, P_AO, P_WORLD, P_WATER, P_WEATHER, P_FPS, P_VSYNC, P_COUNTER, P_ROWS };   /* the first seven on the left */
typedef struct { const wchar_t *label; int n; const wchar_t *opt[6]; const wchar_t *hint; } PRow;
static const PRow rows[P_ROWS] = {
    { L"Quality preset", 4, { L"Low", L"Medium", L"High", L"Ultra" },
      L"Low for older PCs, Medium without the costly extras, High is the normal " EEP_W(EEP_NAME) L" look, Ultra adds 8x anti-aliasing and sharper shadows." },
    { L"Anti-aliasing", 4, { L"Off", L"2x", L"4x", L"8x" }, L"Smooths the stair-stepped edges of units, buildings, walls and trees." },
    { L"Shadows", 3, { L"Off", L"On", L"Ultra" }, L"Real sun shadows of units, buildings and trees. Ultra: a sharper shadow map with softer edges." },
    { L"Ambient occlusion", 2, { L"Off", L"On" }, L"Soft contact shading on the ground around everything that stands on it." },
    { L"World look", 2, { L"Off", L"On" },
      L"Colour per age, a soft glow on bright areas, distance haze and per-pixel lighting with highlights on units and buildings." },
    { L"Water", 2, { L"Classic", L"Enhanced" }, L"Enhanced: moving waves, reflections, sun glints and foam along the shore." },
    { L"Weather", 4, { L"Off", L"Auto", L"Snow", L"Rain" },
      L"Auto: snow on winter maps and a rain shower now and then on grass maps. Snow or Rain: always, on every map." },
    { L"Frame rate limit", 6, { L"60", L"120", L"144", L"165", L"240", L"None" },
      L"The highest frame rate the game runs at. A limit at or below your monitor's rate keeps the game smooth, cooler and quieter." },
    { L"Vertical sync", 2, { L"Off", L"On" }, L"Waits for each refresh of the monitor: no tearing, and never faster than the monitor." },
    { L"Frame rate counter", 2, { L"Off", L"On" }, L"Shows the frame rate in the top-left corner while you play." },
};
static const int fps_vals[6] = { 60, 120, 144, 165, 240, 0 };
static const int presets[4][6] = { { 0, 0, 0, 0, 0, 0 }, { 1, 1, 0, 1, 1, 1 }, { 2, 1, 1, 1, 1, 1 }, { 3, 2, 1, 1, 1, 1 } };
static const wchar_t *preset_names[4] = { L"Low", L"Medium", L"High", L"Ultra" };

/* 3.3: the living-world effects, one switch each, in a row of their own under the others */
#define NCHIP 7
static const struct { const wchar_t *label; const char *key; const wchar_t *hint; } chips[NCHIP] = {
    { L"Fire light", "FireLight", L"Burning buildings, torches, fire arrows and cannon fire light up the ground and units around them, with a flicker." },
    { L"Heat shimmer", "HeatShimmer", L"The air above fires ripples, as heat does." },
    { L"Soft smoke", "SoftSmoke", L"Smoke, dust and flames fade out where they meet the ground and walls: no hard cut lines." },
    { L"Wind", "Wind", L"Trees sway in the wind, stronger while it rains." },
    { L"Cloud shadows", "CloudShadows", L"Shadows of clouds drift slowly across the map." },
    { L"Wet & snow", "GroundWeather", L"Snow settles on roofs, trees, rocks and the ground while it snows; after rain the ground is darker, with shiny puddles, and then dries." },
    { L"Terrain detail", "TerrainDetail", L"Depth and bumps on grass, dirt, rock and cliffs, lit by the sun. Strongest when you zoom in." },
};
static int s_chip[NCHIP];
static float s_chip_k[NCHIP] = { 1, 1, 1, 1, 1, 1, 1 };   /* the strengths to go back to */
static int s_chip_foc;
static float chip_get(int k)
{
    switch (k) {
    case 0: return cfg.fire_light; case 1: return cfg.heat_shimmer; case 2: return (float)cfg.soft_particles; case 3: return cfg.wind;
    case 4: return cfg.cloud_shadows; case 5: return (float)cfg.ground_weather; default: return cfg.terrain_detail;
    }
}
static void chip_put(int k, float v)
{
    switch (k) {
    case 0: cfg.fire_light = v; break; case 1: cfg.heat_shimmer = v; break; case 2: cfg.soft_particles = v > 0; break;
    case 3: cfg.wind = v; break; case 4: cfg.cloud_shadows = v; break; case 5: cfg.ground_weather = v > 0; break;
    default: cfg.terrain_detail = v; break;
    }
}
#define P_CHIPS P_ROWS                  /* the focus / hover row of the switches */

static int s_sel[P_ROWS];
static int s_preset_base = -1;
static float s_epoch = 1.0f, s_bloom = 0.35f, s_haze = 1.0f;   /* the world-look strengths to go back to */
static volatile LONG s_open;            /* the panel is shown (DirectInput gives the game nothing) */
static volatile double s_block_until;   /* input stays away from the game a moment after closing */
static int s_changed, s_rebuild;
static int s_vsync_game;                /* what the row shows for VSync=game: the game's own setting */
static int s_focus = 0;                 /* the row the arrow keys work on */
static int s_keys;                      /* the arrow keys were used: show which row that is */
static int s_hover_row = -1, s_hover_opt = -1, s_hover_btn;          /* s_hover_btn: 1 Restore defaults, 2 Close */
static float s_cx, s_cy;                /* the panel's cursor, in window pixels */
static POINT s_last_sys;
HWND g_panel_hwnd;                      /* the game's window (client coordinates for the cursor) */

/* ------------------------------------------------------------------ DirectInput */
typedef HRESULT (WINAPI *gds_fn)(void *, DWORD, void *);
typedef HRESULT (WINAPI *gdd_fn)(void *, DWORD, DIDEVICEOBJECTDATA *, DWORD *, DWORD);
static gds_fn o_gds[2];
static gdd_fn o_gdd[2];
static void **s_vt[2];
static struct { void *dev; int type; } s_devs[16];   /* 1 mouse, 2 keyboard, 3 other */
static volatile LONG s_mdx, s_mdy;      /* mouse movement while the panel is open */
static volatile LONG s_mouse_seen, s_kbd_seen;
/* key and button presses for the panel: a small queue filled by the input thread */
static volatile LONG s_qh, s_qt;
static int s_q[64];                     /* 1..255 scan code, 0x1000 = left button down */
static BYTE s_kstate[256];              /* last keyboard state seen with GetDeviceState */
static int s_mbtn;
static int capturing(void) { return s_open || graphs_capture() || techtree_capture(); }
static int home_was;
static int game_click(void) { return modes_click(g_cursor_x, g_cursor_y) || mi_click() || graphs_button_click(g_cursor_x, g_cursor_y) || mi_alert_click(g_cursor_x, g_cursor_y); }
static int ui_click(void) { return game_click() || army_click(g_cursor_x, g_cursor_y); }   /* 3.13.0: the army buttons */
static int s_eat_up, s_eat_state;

static CRITICAL_SECTION s_qcs;
static volatile LONG s_qcs_ok;
static double s_key_t[0x1001];          /* when each key was last queued: a press seen by two input paths counts once */
static void q_push(int v)
{
    if (!s_qcs_ok) return;
    EnterCriticalSection(&s_qcs);
    double now = ee_now();
    if (v >= 0 && v <= 0x1000 && now - s_key_t[v] < 150.0) { LeaveCriticalSection(&s_qcs); return; }
    if (v >= 0 && v <= 0x1000) s_key_t[v] = now;
    LONG h = s_qh;
    if (((h + 1) & 63) != (s_qt & 63)) { s_q[h & 63] = v; s_qh = (h + 1) & 63; }
    LeaveCriticalSection(&s_qcs);
}
static int q_pop(void)
{
    if (!s_qcs_ok) return -1;
    EnterCriticalSection(&s_qcs);
    int v = -1;
    if (s_qt != s_qh) { v = s_q[s_qt & 63]; s_qt = (s_qt + 1) & 63; }
    LeaveCriticalSection(&s_qcs);
    return v;
}

/* EE+ pages: the pointer's movements still reach the game (its own cursor is used), keys and buttons do not.
   In the queue: 0x1001 / 0x1002 are a wheel step up / down */
static void page_input(int v)
{
    if (v == 0x1000) page_click();
    else if (v == 0x1001 || v == 0x1002) page_wheel(v == 0x1001 ? 1 : -1);
    else page_key(v);
}
static void page_mouse(DIMOUSESTATE *m, int down)
{
    if (down) q_push(0x1000);
    if (m->lZ) q_push(m->lZ > 0 ? 0x1001 : 0x1002);
    s_eat_state = (m->rgbButtons[0] & 0x80) != 0;          /* held over the page's closing: still not the game's */
    m->rgbButtons[0] = m->rgbButtons[1] = m->rgbButtons[2] = 0;
    m->lZ = 0;
}
/* 1: the game gets this event */
static int page_mouse_event(const DIDEVICEOBJECTDATA *e)
{
    int down = (e->dwData & 0x80) != 0;
    if (e->dwOfs == DIMOFS_X || e->dwOfs == DIMOFS_Y) return 1;
    if (e->dwOfs == DIMOFS_Z) { if (e->dwData) q_push((LONG)e->dwData > 0 ? 0x1001 : 0x1002); return 0; }
    if (e->dwOfs == DIMOFS_BUTTON0) {
        if (down) q_push(0x1000);
        s_eat_up = down;
    }
    return 0;
}

static int blocking(void) { return capturing() || ee_now() < s_block_until; }

/* 3.5.1: for the freeze check (diag.c) */
volatile LONG g_diag_mouse_reads, g_diag_key_reads, g_diag_clicks, g_diag_clicks_kept, g_diag_msg_clicks;
int panel_diag_state(int *panel_open, int *report_open, int *paused)
{
    *panel_open = s_open != 0;
    *report_open = graphs_capture();
    *paused = ee_now() < s_block_until;
    return 0;
}

static int dev_type(void *d)
{
    for (int i = 0; i < 16; i++) if (s_devs[i].dev == d) return s_devs[i].type;
    DIDEVCAPS c;
    memset(&c, 0, sizeof c);
    c.dwSize = sizeof c;
    int t = 3;
    if (SUCCEEDED(IDirectInputDevice_GetCapabilities((IDirectInputDeviceA *)d, &c))) {
        int k = c.dwDevType & 0xff;
        if (k == DIDEVTYPE_MOUSE || k == 0x12) t = 1;
        else if (k == DIDEVTYPE_KEYBOARD || k == 0x13) t = 2;
    }
    for (int i = 0; i < 16; i++) if (!s_devs[i].dev) { s_devs[i].dev = d; s_devs[i].type = t; break; }
    return t;
}

static int vt_index(void *d) { void **vt = *(void ***)d; return vt == s_vt[1] ? 1 : 0; }

/* 3.13.0: Esc and the army command keys (army.c), in each of the input paths, while no EE+ window is up */
static int ours_up(void) { return capturing() || page_capture(); }
/* the keys that open something of EE+'s, whatever is up: 3.13.0 adds F1, the wiki */
static int own_key(int dik)
{
    if (dik == DIK_F1) return wiki_ready();
    return dik && (dik == DIK_F12 || dik == techtree_key_code(NULL));
}
/* 3.9: Home looks at the last attack (only kept from the game while an alert is up) */
static void home_state(BYTE *k)
{
    static int home_eat;
    if ((k[DIK_HOME] & 0x80) && !home_was && !capturing()) home_eat = mi_alert_key();
    home_was = k[DIK_HOME] & 0x80;
    if (!home_was) home_eat = 0;
    if (home_eat) k[DIK_HOME] = 0;
}
/* a key that was down while a page or the panel was up is not the game's until it is let go: the Enter that closes a page
   opened the chat */
static void held_keys(BYTE *k, int ours)
{
    static BYTE eat[256];
    for (int i = 1; i < 256; i++) {
        eat[i] = (k[i] & 0x80) && (ours || eat[i]);
        if (eat[i]) k[i] = 0;
    }
}
static void keyboard_state(BYTE *k)
{
    s_kbd_seen = 1;
    InterlockedIncrement(&g_diag_key_reads);
    for (int i = 1; i < 256; i++) {
        int own = own_key(i);
        if ((k[i] & 0x80) && !(s_kstate[i] & 0x80) && (own || ours_up())) q_push(i);
        s_kstate[i] = k[i];
        if (own) k[i] = 0;
    }
    home_state(k);
    held_keys(k, ours_up());
    if (!ours_up()) army_keys_state(k);                    /* 3.13.0 */
    if (blocking() || page_capture()) memset(k, 0, 256);
}
static void mouse_state(DIMOUSESTATE *m, DWORD cb)
{
    int b = m->rgbButtons[0] & 0x80, pressed = b && !s_mbtn;
    s_mouse_seen = 1;
    InterlockedIncrement(&g_diag_mouse_reads);
    if (pressed) InterlockedIncrement(&g_diag_clicks);
    if (capturing()) {
        InterlockedExchangeAdd(&s_mdx, m->lX); InterlockedExchangeAdd(&s_mdy, m->lY);
        if (pressed) q_push(0x1000);
    } else if (page_capture()) page_mouse(m, pressed);
    else if (pressed && ui_click()) s_eat_state = 1;
    if (!b) s_eat_state = 0;
    if (s_eat_state) m->rgbButtons[0] = 0;
    army_mouse_state(m, pressed && !s_eat_state && !capturing());      /* 3.13.0 */
    if (pressed && (s_eat_state || blocking())) InterlockedIncrement(&g_diag_clicks_kept);
    s_mbtn = b;
    if (blocking()) memset(m, 0, cb);
}
static HRESULT WINAPI hk_gds(void *d, DWORD cb, void *data)
{
    HRESULT hr = o_gds[vt_index(d)](d, cb, data);
    if (FAILED(hr) || !data) return hr;
    if (cb == 256) keyboard_state(data);
    else if (cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2)) mouse_state(data, cb);
    return hr;
}

/* one event of the keyboard or the mouse; 1: the game gets it */
static int home_event(int down, int keep)
{
    static int eat;
    if (down) eat = mi_alert_key();
    keep = keep && !eat;
    if (!down) eat = 0;
    return keep;
}
static int key_event(DIDEVICEOBJECTDATA *e, int keep)
{
    int dik = (int)e->dwOfs, down = (e->dwData & 0x80) != 0, own = own_key(dik);
    s_kbd_seen = 1;
    if (own) {
        if (down) q_push(dik);
        return 0;
    }
    if (dik == DIK_HOME && !capturing()) return home_event(down, keep);
    if (!ours_up()) return army_key_event(e, keep);        /* 3.13.0 */
    if (down) q_push(dik);
    return keep && (capturing() || !down);                 /* releases pass: no dik stays held */
}
static int panel_mouse_event(const DIDEVICEOBJECTDATA *e, int keep)     /* the panel's own pointer */
{
    if (e->dwOfs == DIMOFS_X) InterlockedExchangeAdd(&s_mdx, (LONG)e->dwData);
    else if (e->dwOfs == DIMOFS_Y) InterlockedExchangeAdd(&s_mdy, (LONG)e->dwData);
    else if (e->dwOfs == DIMOFS_BUTTON0 && (e->dwData & 0x80)) q_push(0x1000);
    return keep;
}
static int button_event(DIDEVICEOBJECTDATA *e, int keep)   /* 3.2: the speed buttons in the unit panel */
{
    int down = (e->dwData & 0x80) != 0;
    if (down ? ui_click() : s_eat_up) { s_eat_up = down; return 0; }
    army_button_event(e);                                  /* 3.13.0 */
    return keep;
}
static int mouse_event_of(DIDEVICEOBJECTDATA *e, int keep)
{
    int pressed = e->dwOfs == DIMOFS_BUTTON0 && (e->dwData & 0x80);
    s_mouse_seen = 1;
    if (capturing()) keep = panel_mouse_event(e, keep);
    else if (page_capture()) keep = keep && page_mouse_event(e);
    else if (e->dwOfs == DIMOFS_BUTTON0) keep = button_event(e, keep);
    if (pressed) InterlockedIncrement(&g_diag_clicks);
    if (pressed && !keep) InterlockedIncrement(&g_diag_clicks_kept);
    return keep;
}
static HRESULT WINAPI hk_gdd(void *d, DWORD cb, DIDEVICEOBJECTDATA *od, DWORD *inout, DWORD fl)
{
    HRESULT hr = o_gdd[vt_index(d)](d, cb, od, inout, fl);
    if (FAILED(hr) || !od || !inout || (fl & DIGDD_PEEK)) return hr;
    int t = dev_type(d);
    DWORD n = *inout, w = 0;
    if (t == 1) InterlockedIncrement(&g_diag_mouse_reads); else if (t == 2) InterlockedIncrement(&g_diag_key_reads);
    BYTE *base = (BYTE *)od;
    for (DWORD i = 0; i < n; i++) {
        DIDEVICEOBJECTDATA *e = (DIDEVICEOBJECTDATA *)(base + (size_t)i * cb);
        int keep = !blocking();
        if (t == 2) keep = key_event(e, keep);
        else if (t == 1) keep = mouse_event_of(e, keep);
        if (!keep) continue;
        if (w != i) memcpy(base + (size_t)w * cb, e, cb);
        w++;
    }
    *inout = w;
    return hr;
}

/* the window's messages: a quick key press can fall between two DirectInput polls at a low frame
   rate, the message queue keeps it. While the panel is open the game gets no key or mouse messages. */
static HHOOK s_msg_hook;
static int is_key_message(UINT m)
{
    switch (m) {
    case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_CHAR: return 1;
    default: return 0;
    }
}
/* the key of a message when it opens something of EE+'s, 0: it does not */
static int own_message(const MSG *m)
{
    int ttvk = 0, ttk = techtree_key_code(&ttvk);
    if (m->message == WM_CHAR) return 0;
    if (m->wParam == VK_F12) return DIK_F12;
    if (m->wParam == VK_F1 && wiki_ready()) return DIK_F1;
    return ttk && (int)m->wParam == ttvk ? ttk : 0;
}
static void key_message(MSG *m)
{
    int sc = (int)((m->lParam >> 16) & 0xff) | ((m->lParam >> 24) & 1 ? 0x80 : 0);
    int down = m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN, own = own_message(m);
    if (own) {
        if (down && !(m->lParam & 0x40000000)) q_push(own);
        m->message = WM_NULL;
    } else if (ours_up() || ee_now() < s_block_until) {
        if (down && sc) q_push(sc);
        s_kbd_seen = 1;
        m->message = WM_NULL;
    } else army_message(m, sc, down);                          /* 3.13.0 */
}
static void mouse_message(MSG *m)
{
    if (capturing() && m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST) {
        if (m->message == WM_LBUTTONDOWN) q_push(0x1000);
        m->message = WM_NULL;
    } else if (page_capture() && m->message > WM_MOUSEMOVE && m->message <= WM_MOUSELAST) {   /* EE+ pages */
        if (m->message == WM_LBUTTONDOWN || m->message == WM_LBUTTONDBLCLK) q_push(0x1000);
        if (m->message == WM_MOUSEWHEEL && !s_mouse_seen) q_push((short)HIWORD(m->wParam) > 0 ? 0x1001 : 0x1002);
        m->message = WM_NULL;
    } else if (m->message == WM_LBUTTONDOWN && !s_eat_up && !s_eat_state && ui_click()) {
        m->message = WM_NULL;                                 /* 3.2: a speed button (when the game reads clicks this way) */
    } else army_message(m, 0, 0);                             /* 3.13.0 */
}
/* Multiplayer opens the lobby, a window of its own on the same thread, and the game draws nothing while it is up: the
   main menu's page then still counts as up, and kept every click and key from the lobby. Only the game's window is ours */
static int for_the_game(HWND w) { return !w || !g_panel_hwnd || w == g_panel_hwnd; }
static LRESULT CALLBACK msg_hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && wp == PM_REMOVE && lp) {
        MSG *m = (MSG *)lp;
        if (m->message == WM_LBUTTONDOWN) InterlockedIncrement(&g_diag_msg_clicks);
        if (!for_the_game(m->hwnd)) { }
        else if (is_key_message(m->message)) key_message(m);
        else mouse_message(m);
    }
    return CallNextHookEx(s_msg_hook, code, wp, lp);
}

static void patch_vt(void **vt, int k)
{
    if (!vt || vt == s_vt[0] || vt == s_vt[1]) return;
    DWORD old;
    if (!VirtualProtect(vt + 9, 2 * sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) return;
    o_gds[k] = (gds_fn)vt[9]; o_gdd[k] = (gdd_fn)vt[10];
    vt[9] = (void *)hk_gds; vt[10] = (void *)hk_gdd;
    VirtualProtect(vt + 9, 2 * sizeof(void *), old, &old);
    s_vt[k] = vt;
}

static void hook_dinput(void)
{
    HMODULE m = LoadLibraryA("dinput.dll");
    typedef HRESULT (WINAPI *create_fn)(HINSTANCE, DWORD, IDirectInputA **, IUnknown *);
    create_fn create = m ? (create_fn)(void *)GetProcAddress(m, "DirectInputCreateA") : NULL;
    IDirectInputA *di = NULL;
    if (!create || FAILED(create(GetModuleHandleA(NULL), 0x0700, &di, NULL)) || !di) {
        ee_log("settings panel: DirectInput not found: the game keeps its input while the panel is open");
        return;
    }
    IDirectInputDeviceA *dev = NULL;
    if (SUCCEEDED(IDirectInput_CreateDevice(di, &GUID_SysKeyboard, &dev, NULL)) && dev) {
        patch_vt(*(void ***)dev, 0);
        IDirectInputDevice7A *d7 = NULL;
        if (SUCCEEDED(IDirectInputDevice_QueryInterface(dev, &IID_IDirectInputDevice7A, (void **)&d7)) && d7) {
            if (*(void ***)d7 != s_vt[0]) patch_vt(*(void ***)d7, 1);
            IDirectInputDevice7_Release(d7);
        }
        IDirectInputDevice_Release(dev);
    }
    IDirectInput_Release(di);
    ee_log("settings panel: F12 (input hooks %s%s)", s_vt[0] ? "ready" : "missing", s_vt[1] ? ", 2 tables" : "");
}

/* ------------------------------------------------------------------ settings file (edited as text) */
static char *ib;
static size_t in_, icap;
static int ini_bad;                        /* not read whole, or no memory: the file is then left alone */
static void ini_load(const char *p)
{
    free(ib); ib = NULL; in_ = 0; ini_bad = 0;
    FILE *f = fopen(p, "rb");
    long n = 0;
    if (!f && GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) { ini_bad = 1; return; }
    if (f && (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET))) ini_bad = 1;
    icap = (size_t)(n > 0 ? n : 0) + 4096;
    ib = ini_bad ? NULL : malloc(icap);
    if (!ib) ini_bad = 1;
    else if (f && (in_ = fread(ib, 1, (size_t)n, f)) != (size_t)n) ini_bad = 1;
    if (f) fclose(f);
}
/* a temporary file, then its name changed: a crash meanwhile leaves the old settings whole */
static int ini_store(const char *p)
{
    char t[MAX_PATH + 8];
    if (ini_bad) return 0;
    snprintf(t, sizeof t, "%s.new", p);
    FILE *f = fopen(t, "wb");
    int ok = f && fwrite(ib, 1, in_, f) == in_;
    if (f && fclose(f)) ok = 0;
    if (ok && MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 1;
    DeleteFileA(t);
    return 0;
}
static void ini_splice(size_t at, size_t cut, const char *ins)
{
    size_t k = strlen(ins);
    if (ini_bad) return;
    if (in_ - cut + k + 1 > icap) {
        char *nb = realloc(ib, in_ - cut + k + 4096);
        if (!nb) { ini_bad = 1; return; }
        ib = nb; icap = in_ - cut + k + 4096;
    }
    memmove(ib + at + k, ib + at + cut, in_ - at - cut);
    memcpy(ib + at, ins, k);
    in_ = in_ - cut + k;
}
static void ini_set(const char *sec, const char *key, const char *v)
{
    const char *nl = "\r\n";
    if (ini_bad) return;
    size_t i = 0, sec_end = (size_t)-1;
    int in_sec = 0;
    while (i < in_) {
        size_t e = i;
        while (e < in_ && ib[e] != '\n') e++;
        size_t le = e;
        if (le > i && ib[le - 1] == '\r') le--;
        size_t s0 = i;
        while (s0 < le && (ib[s0] == ' ' || ib[s0] == '\t')) s0++;
        if (s0 < le && ib[s0] == '[') {
            if (in_sec) break;
            const char *c = memchr(ib + s0, ']', le - s0);
            in_sec = c && (size_t)(c - (ib + s0 + 1)) == strlen(sec) && !_strnicmp(ib + s0 + 1, sec, strlen(sec));
        } else if (in_sec && s0 < le && ib[s0] != ';' && ib[s0] != '#') {
            const char *eq = memchr(ib + s0, '=', le - s0);
            if (eq) {
                size_t kl = (size_t)(eq - (ib + s0));
                while (kl && (ib[s0 + kl - 1] == ' ' || ib[s0 + kl - 1] == '\t')) kl--;
                if (kl == strlen(key) && !_strnicmp(ib + s0, key, kl)) {
                    size_t vs = (size_t)(eq - ib) + 1;
                    ini_splice(vs, le - vs, v);
                    return;
                }
                sec_end = e < in_ ? e + 1 : e;
            }
        }
        i = e < in_ ? e + 1 : e;
    }
    char line[256];
    if (in_sec) {
        if (sec_end == (size_t)-1) sec_end = i;
        if (sec_end > 0 && sec_end == in_ && ib[in_ - 1] != '\n') ini_splice(in_, 0, nl), sec_end = in_;
        snprintf(line, sizeof line, "%s=%s%s", key, v, nl);
        ini_splice(sec_end, 0, line);
    } else {
        if (in_ && ib[in_ - 1] != '\n') ini_splice(in_, 0, nl);
        snprintf(line, sizeof line, "%s[%s]%s%s=%s%s", in_ ? nl : "", sec, nl, key, v, nl);
        ini_splice(in_, 0, line);
    }
}
static void ini_seti(const char *sec, const char *key, int v) { char b[16]; snprintf(b, sizeof b, "%d", v); ini_set(sec, key, b); }
static void ini_setf(const char *sec, const char *key, float v) { char b[32]; snprintf(b, sizeof b, "%.2f", v); ini_set(sec, key, b); }

static void save_settings(void)
{
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\" EEP_INI, g_dir);
    ini_load(p);
    if (s_sel[P_FPS] >= 0) ini_seti("Renderer", "FrameRateLimit", fps_vals[s_sel[P_FPS]]);
    ini_seti("Renderer", "FrameRateCounter", cfg.fps_counter);
    ini_set("Renderer", "VSync", cfg.vsync < 0 ? "game" : cfg.vsync ? "on" : "off");
    ini_seti("Renderer", "AntiAliasing", cfg.msaa);
    ini_seti("Shadows", "Enabled", cfg.shadows);
    if (cfg.shadows) { ini_seti("Shadows", "MapSize", cfg.shadow_map); ini_seti("Shadows", "Soft", cfg.shadow_soft); }
    ini_seti("Lighting", "AmbientOcclusion", cfg.ao);
    ini_seti("World", "Enabled", cfg.post);
    ini_setf("World", "EpochColour", cfg.epoch_look);
    ini_setf("World", "Bloom", cfg.bloom);
    ini_setf("World", "Haze", cfg.haze);
    ini_seti("World", "PixelLighting", cfg.pixel_light);
    ini_seti("World", "Water", cfg.water);
    for (int k = 0; k < NCHIP; k++) ini_setf("World", chips[k].key, chip_get(k));
    static const char *wn[4] = { "off", "auto", "snow", "rain" };
    ini_set("World", "Weather", wn[s_sel[P_WEATHER] >= 0 ? s_sel[P_WEATHER] : 1]);
    if (s_sel[P_PRESET] >= 0) {
        s_preset_base = s_sel[P_PRESET];
        ini_seti("Textures", "Anisotropy", s_preset_base == 0 ? 4 : s_preset_base == 1 ? 8 : 16);   /* used from the next start */
    }
    if (s_preset_base >= 0) {
        char b[16];
        WideCharToMultiByte(CP_ACP, 0, preset_names[s_preset_base], -1, b, sizeof b, NULL, NULL);
        ini_set("Launcher", "Preset", b);
    }
    if (ini_store(p)) ee_log("settings panel: settings saved");
    else ee_log("settings panel: could not save %s", p);
}

/* ------------------------------------------------------------------ state <-> cfg */
static void detect_preset(void)
{
    s_sel[P_PRESET] = -1;
    for (int p = 0; p < 4; p++) {
        int ok = 1;
        for (int k = 0; k < 6; k++) if (s_sel[P_AA + k] != presets[p][k]) ok = 0;
        for (int k = 0; k < NCHIP; k++) if (s_chip[k] != (p > 0)) ok = 0;
        if (ok) { s_sel[P_PRESET] = p; return; }
    }
}

static void sync_from_cfg(void)
{
    s_sel[P_FPS] = -1;
    for (int i = 0; i < 6; i++) if (fps_vals[i] == cfg.fps_limit) s_sel[P_FPS] = i;
    s_sel[P_COUNTER] = cfg.fps_counter ? 1 : 0;
    if (cfg.vsync >= 0) s_sel[P_VSYNC] = cfg.vsync;
    else {
        HKEY k;
        DWORD v = 0, n = sizeof v;
        if (!RegOpenKeyExA(HKEY_CURRENT_USER, ee_regkey(), 0, KEY_READ, &k)) {
            RegQueryValueExA(k, "Wait for VSync", NULL, NULL, (BYTE *)&v, &n);
            RegCloseKey(k);
        }
        s_sel[P_VSYNC] = s_vsync_game = v ? 1 : 0;
    }
    s_sel[P_AA] = cfg.msaa >= 8 ? 3 : cfg.msaa >= 4 ? 2 : cfg.msaa >= 2 ? 1 : 0;
    s_sel[P_SHADOWS] = !cfg.shadows ? 0 : cfg.shadow_map >= 4096 ? 2 : 1;
    s_sel[P_AO] = cfg.ao ? 1 : 0;
    s_sel[P_WORLD] = cfg.post && (cfg.epoch_look > 0.01f || cfg.pixel_light) ? 1 : 0;
    s_sel[P_WATER] = cfg.post && cfg.water ? 1 : 0;
    s_sel[P_WEATHER] = !cfg.post ? 0 : cfg.weather < 0 ? 1 : cfg.weather == 0 ? 0 : cfg.weather == 1 ? 2 : 3;
    if (cfg.epoch_look > 0.01f) s_epoch = cfg.epoch_look;
    if (cfg.bloom > 0.001f) s_bloom = cfg.bloom;
    if (cfg.haze > 0.001f) s_haze = cfg.haze;
    for (int k = 0; k < NCHIP; k++) {
        float v = chip_get(k);
        s_chip[k] = cfg.post && v > 0.001f;
        if (v > 0.001f) s_chip_k[k] = v;
    }
    detect_preset();
    if (s_preset_base < 0) {
        char ini[MAX_PATH], b[16];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        GetPrivateProfileStringA("Launcher", "Preset", "", b, sizeof b, ini);
        for (int p = 0; p < 4; p++) { char n[16]; WideCharToMultiByte(CP_ACP, 0, preset_names[p], -1, n, 16, NULL, NULL); if (!_stricmp(b, n)) s_preset_base = p; }
    }
    if (s_sel[P_PRESET] >= 0) s_preset_base = s_sel[P_PRESET];
}

/* the rows' choices into cfg; targets that change size or format are made again before the next frame */
static void apply_to_cfg(void)
{
    static const int aa[4] = { 0, 2, 4, 8 };
    int old_msaa = cfg.msaa, old_sh = cfg.shadows, old_ao = cfg.ao, old_post = cfg.post, old_water = cfg.water;
    if (s_sel[P_FPS] >= 0) cfg.fps_limit = fps_vals[s_sel[P_FPS]];
    cfg.fps_counter = s_sel[P_COUNTER];
    if (cfg.vsync >= 0 || s_sel[P_VSYNC] != s_vsync_game) cfg.vsync = s_sel[P_VSYNC];       /* else it stays "game" */
    cfg.msaa = aa[s_sel[P_AA]];
    cfg.shadows = s_sel[P_SHADOWS] > 0;
    /* only another choice in this row changes the values: the player's own (MapSize, Soft in the file) stay */
    if (cfg.shadows && s_sel[P_SHADOWS] != (cfg.shadow_map >= 4096 ? 2 : 1)) { cfg.shadow_map = s_sel[P_SHADOWS] == 2 ? 4096 : 2048; cfg.shadow_soft = s_sel[P_SHADOWS] == 2 ? 2 : 1; }
    cfg.ao = s_sel[P_AO];
    int wl = s_sel[P_WORLD], wa = s_sel[P_WATER], we = s_sel[P_WEATHER];
    cfg.epoch_look = wl ? s_epoch : 0; cfg.bloom = wl ? s_bloom : 0; cfg.haze = wl ? s_haze : 0; cfg.pixel_light = wl;
    cfg.water = wa;
    cfg.weather = we == 0 ? 0 : we == 1 ? -1 : we == 2 ? 1 : 2;
    int any = 0;
    for (int k = 0; k < NCHIP; k++) { chip_put(k, s_chip[k] ? s_chip_k[k] : 0); any |= s_chip[k]; }
    cfg.post = wl || wa || we || any;
    if (cfg.msaa != old_msaa || cfg.shadows != old_sh || cfg.ao != old_ao || cfg.post != old_post || cfg.water != old_water)
        s_rebuild = 1;
    s_changed = 1;
}

static void choose(int r, int o)
{
    if (r == P_CHIPS) {
        if (o < 0 || o >= NCHIP) return;
        s_chip[o] ^= 1;
        detect_preset();
        apply_to_cfg();
        return;
    }
    if (r < 0 || r >= P_ROWS || o < 0 || o >= rows[r].n) return;
    s_sel[r] = o;
    if (r == P_PRESET) {
        for (int k = 0; k < 6; k++) s_sel[P_AA + k] = presets[o][k];
        for (int k = 0; k < NCHIP; k++) s_chip[k] = o > 0;
        s_preset_base = o;
    }
    else detect_preset();
    apply_to_cfg();
}

/* called before the frame is shown, after the 3D view is finished (multisampling resolved) */
void panel_apply_pending(void)
{
    if (!s_rebuild || msaa_active() || !G.rt) return;
    s_rebuild = 0;
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 0, NULL, NULL);
    msaa_set_mode(G.rt_w, G.rt_h);
    shadow_set_mode(G.rt_w, G.rt_h);
    post_release();
    device_invalidate_rt();
    ee_log("settings panel: anti-aliasing %d, shadows %d (map %d), ambient occlusion %d, world look %d, water %d",
           cfg.msaa, cfg.shadows, cfg.shadow_map, cfg.ao, cfg.post, cfg.water);
}

/* ------------------------------------------------------------------ layout (logical pixels at 1080p) */
#define PW 1100
#define PH 860
#define COLW 490
#define ROW0 104
#define ROWH 76
#define LIVING_Y 344
#define HELP_Y 700
static float s_k = 1;                   /* window pixels per logical pixel */
static int s_px, s_py;                  /* the panel's top-left corner in window pixels */
static int in_place(Place p, float x, float y) { return x >= p.x && x < p.x + p.w && y >= p.y && y < p.y + p.h; }

static Place row_place(int r)           /* the label and its buttons */
{
    int right = r > P_WEATHER;
    return (Place){ right ? 570 : 40, (float)(ROW0 + (right ? r - P_FPS : r) * ROWH), COLW, ROWH };
}
static Place pill_place(int r, int i)
{
    Place p = row_place(r);
    float gap = 6, w = (COLW - gap * (rows[r].n - 1)) / rows[r].n;
    return (Place){ p.x + i * (w + gap), p.y + 24, w, 44 };
}
static Place chip_place(int k) { return (Place){ k % 2 ? 825 : 570, (float)(LIVING_Y + 40 + k / 2 * 42), 235, 28 }; }
static Place btn_place(int b) { return (Place){ b == 1 ? 192 : 582, PH - 84, 326, 54 }; }

static void hit(float wx, float wy, int *row, int *opt, int *btn)
{
    float x = (wx - s_px) / s_k, y = (wy - s_py) / s_k;
    *row = *opt = -1; *btn = 0;
    for (int b = 1; b <= 2; b++) if (in_place(btn_place(b), x, y)) { *btn = b; return; }
    for (int k = 0; k < NCHIP; k++) if (in_place(chip_place(k), x, y)) { *row = P_CHIPS; *opt = k; return; }
    for (int r = 0; r < P_ROWS; r++) {
        if (!in_place(row_place(r), x, y)) continue;
        *row = r;
        for (int i = 0; i < rows[r].n; i++) if (in_place(pill_place(r, i), x, y)) *opt = i;
    }
}
/* as the launcher's Restore defaults, for the settings that are here */
static void restore_defaults(void)
{
    s_epoch = 1.0f; s_bloom = 0.35f; s_haze = 1.0f;
    for (int k = 0; k < NCHIP; k++) s_chip_k[k] = 1;
    s_sel[P_FPS] = 5; s_sel[P_VSYNC] = 0; s_sel[P_COUNTER] = 0;
    choose(P_PRESET, 2);
}
static void toggle(void);
static void click(void)                 /* the panel's own cursor is where the button went down */
{
    int r, o, b;
    hit(s_cx, s_cy, &r, &o, &b);
    if (b == 1) restore_defaults();
    else if (b == 2) toggle();
    else if (r >= 0) { s_focus = r; if (o >= 0) choose(r, o); }
}

/* ------------------------------------------------------------------ drawing (GDI at 2x, then reduced) */
static ID3D11Texture2D *s_tex, *s_cur_tex;
static ID3D11ShaderResourceView *s_srv, *s_cur_srv;
static int s_tw, s_th, s_cw, s_ch;
static unsigned s_drawn_hash = 1;

static void row_label(int r, wchar_t *lab, int n)
{
    if (r == P_PRESET && s_sel[r] < 0)
        _snwprintf(lab, n, s_preset_base >= 0 ? L"%s: %s, changed" : L"%s: your own", rows[r].label, s_preset_base >= 0 ? preset_names[s_preset_base] : L"");
    else if (r == P_FPS && s_sel[r] < 0) _snwprintf(lab, n, L"%s: %d", rows[r].label, cfg.fps_limit);
    else _snwprintf(lab, n, L"%s", rows[r].label);
}
static void help_text(wchar_t *help, int n)
{
    int pointed = s_hover_row >= 0, row = pointed ? s_hover_row : s_focus, chip = pointed && s_hover_opt >= 0 ? s_hover_opt : s_chip_foc;
    if (s_hover_btn == 1) _snwprintf(help, n, L"High quality, no frame rate limit, no vertical sync and no counter.");
    else if (s_hover_btn == 2) _snwprintf(help, n, L"Saves these settings and goes back to the game. F12 and Esc do the same.");
    else if (!pointed && !s_keys) _snwprintf(help, n, L"Point at a setting to see what it does, or use the arrow keys. F12 or Esc closes this panel.");
    else if (row == P_CHIPS) _snwprintf(help, n, L"%s", chips[chip].hint);
    else _snwprintf(help, n, L"%s", rows[row].hint);
}
#define ONE_LINE (DT_SINGLELINE | DT_VCENTER)
static HFONT f_title, f_head, f_lab, f_labb, f_help, f_btn;
static void panel_fonts(float s)
{
    const struct { HFONT *f; float size; int bold, title; } all[] = {
        { &f_title, 32, 1, 1 }, { &f_head, 22, 1, 1 }, { &f_lab, 17, 0, 0 }, { &f_labb, 17, 1, 0 }, { &f_help, 16, 0, 0 }, { &f_btn, 20, 1, 0 } };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        if (*all[i].f) DeleteObject(*all[i].f);
        *all[i].f = s > 0 ? look_font(all[i].size * s, all[i].bold, all[i].title) : NULL;
    }
}
static int pointed_at(int r) { return s_hover_row == r || (s_keys && s_focus == r); }
static void paint_setting(const Look *l, int r)
{
    Place p = row_place(r);
    wchar_t lab[96];
    row_label(r, lab, 96);
    look_text(l, (Ink){ f_lab, pointed_at(r) ? LOOK_TITLE : LOOK_LIGHT }, (Place){ p.x, p.y, p.w, 22 }, DT_LEFT | ONE_LINE, lab);
    for (int i = 0; i < rows[r].n; i++) {
        int on = s_sel[r] == i, hover = s_hover_row == r && s_hover_opt == i;
        DWORD ink = look_button(l, pill_place(r, i), on ? LOOK_ON : hover ? LOOK_HOVER : LOOK_NORMAL);
        look_text(l, (Ink){ on ? f_labb : f_lab, ink }, pill_place(r, i), DT_CENTER | ONE_LINE, rows[r].opt[i]);
    }
    if (s_keys && s_focus == r) look_edges(l, (Place){ p.x - 6, p.y + 18, p.w + 12, 56 }, 2, LOOK_TITLE, LOOK_TITLE);
}
static void paint_chip(const Look *l, int k)
{
    Place c = chip_place(k);
    int here = pointed_at(P_CHIPS) && (s_hover_row == P_CHIPS ? s_hover_opt : s_chip_foc) == k;
    look_tick(l, c.x, c.y + 2, s_chip[k], here);
    look_text(l, (Ink){ f_lab, here ? LOOK_TITLE : LOOK_LIGHT }, (Place){ c.x + 36, c.y, c.w - 36, c.h }, DT_LEFT | ONE_LINE, chips[k].label);
}
/* the panel's picture on a canvas of twice its size (tests/c/test_screens.c looks at it) */
static void paint_panel(const Look *l)
{
    static const wchar_t *const name[3] = { L"", L"Restore defaults", L"Close" };
    const Place header = { 24, 24, PW - 48, 58 };
    wchar_t help[256] = { 0 };
    panel_fonts(l->s);
    look_panel(l, (Place){ 0, 0, PW, PH });
    look_raised(l, header, LOOK_STONE, 34);
    look_text(l, (Ink){ f_title, LOOK_INK }, header, DT_CENTER | ONE_LINE, L"Graphics settings");
    for (int r = 0; r < P_ROWS; r++) paint_setting(l, r);
    look_text(l, (Ink){ f_head, LOOK_TITLE }, (Place){ 570, LIVING_Y, COLW, 30 }, DT_LEFT | ONE_LINE, L"Living world");
    for (int k = 0; k < NCHIP; k++) paint_chip(l, k);
    help_text(help, 255);
    look_sunk(l, (Place){ 40, HELP_Y, PW - 80, 56 }, LOOK_SUNK, 14);
    look_text(l, (Ink){ f_help, LOOK_LIGHT }, (Place){ 54, HELP_Y + 6, PW - 108, 46 }, DT_LEFT | DT_WORDBREAK, help);
    for (int b = 1; b <= 2; b++) {
        look_oval(l, btn_place(b), s_hover_btn == b);
        look_text(l, (Ink){ f_btn, 0xffffff }, btn_place(b), DT_CENTER | ONE_LINE, name[b]);
    }
    panel_fonts(0);
}
static void render_panel(void)
{
    Canvas cv;
    if (!canvas_open(&cv, (int)(PW * s_k + 0.5f) * 2, (int)(PH * s_k + 0.5f) * 2, LOOK_DARK)) return;
    Look l = canvas_look(&cv, s_k * 2);
    paint_panel(&l);
    canvas_show(&cv, 255, 0, &s_tex, &s_srv, &s_tw, &s_th);
    canvas_close(&cv);
}

static void render_cursor(void)
{
    int w = (int)(26 * s_k) + 2, h = (int)(36 * s_k) + 2;
    float s = s_k * 2;
    Canvas cv;
    if (!canvas_open(&cv, w * 2, h * 2, KEY)) return;
    HDC dc = cv.dc;
    static const float pts[7][2] = { { 1, 1 }, { 1, 27 }, { 7.5f, 21 }, { 12, 31 }, { 16.5f, 29 }, { 12.2f, 19.5f }, { 21, 19.5f } };
    POINT p[7];
    for (int i = 0; i < 7; i++) { p[i].x = (LONG)(pts[i][0] * s); p[i].y = (LONG)(pts[i][1] * s); }
    HPEN pen = CreatePen(PS_SOLID, (int)(2 * s), look_ref(LOOK_LINE));
    HBRUSH br = CreateSolidBrush(look_ref(LOOK_LIGHT));
    HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, br);
    Polygon(dc, p, 7);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pen); DeleteObject(br);
    GdiFlush();
    canvas_show(&cv, 255, 0, &s_cur_tex, &s_cur_srv, &s_cw, &s_ch);
    canvas_close(&cv);
}

void panel_release(void)
{
    SAFE_RELEASE(s_srv); SAFE_RELEASE(s_tex); SAFE_RELEASE(s_cur_srv); SAFE_RELEASE(s_cur_tex);
    s_tw = s_th = s_cw = s_ch = 0;
    s_drawn_hash = 1;
}

/* ------------------------------------------------------------------ open / close and input */
static double s_last_toggle;

static void open_panel(void)
{
    sync_from_cfg();
    s_changed = 0;
    s_hover_row = s_hover_opt = -1; s_hover_btn = 0; s_keys = 0;
    s_cx = G.sc_w * 0.5f; s_cy = G.sc_h * 0.5f;
    if (g_panel_hwnd) {
        POINT c;
        if (GetCursorPos(&c) && ScreenToClient(g_panel_hwnd, &c)) s_last_sys = c;
    }
    s_mdx = s_mdy = 0;
    s_qt = s_qh;
    s_open = 1;
    ee_log("settings panel: open");
}

static void close_panel(void)
{
    s_open = 0;
    s_block_until = ee_now() + 300.0;
    if (s_changed) save_settings();
    s_changed = 0;
    ee_log("settings panel: closed");
}

static void toggle(void)
{
    double now = ee_now();
    if (now - s_last_toggle < 250.0) return;    /* the same press seen by two input paths */
    s_last_toggle = now;
    if (s_open) close_panel(); else open_panel();
}

static void key(int sc)
{
    if (sc != DIK_F12) s_keys = 1;
    switch (sc) {
    case DIK_F12: toggle(); break;
    case DIK_ESCAPE: if (s_open) toggle(); break;
    case DIK_UP: s_focus = (s_focus + P_ROWS) % (P_ROWS + 1); break;
    case DIK_DOWN: case DIK_TAB: s_focus = (s_focus + 1) % (P_ROWS + 1); break;
    case DIK_LEFT:
        if (s_focus == P_CHIPS) s_chip_foc = (s_chip_foc + NCHIP - 1) % NCHIP;
        else choose(s_focus, (s_sel[s_focus] < 0 ? 1 : s_sel[s_focus]) - 1);
        break;
    case DIK_RIGHT:
        if (s_focus == P_CHIPS) s_chip_foc = (s_chip_foc + 1) % NCHIP;
        else choose(s_focus, s_sel[s_focus] + 1);
        break;
    case DIK_SPACE: if (s_focus == P_CHIPS) choose(P_CHIPS, s_chip_foc); break;
    case DIK_RETURN: case DIK_NUMPADENTER: if (s_open) toggle(); break;
    }
}

/* fallback when DirectInput was not seen: the Windows keys and cursor */
static int async_edge(int vk, int *state)
{
    int d = (GetAsyncKeyState(vk) & 0x8000) != 0;
    int e = d && !*state;
    *state = d;
    return e;
}

static double s_last_click;

/* a click on whatever of EE+'s is up: the panel, the tech tree or the match report */
static void click_ours(void)
{
    if (!capturing() || ee_now() - s_last_click <= 120.0) return;
    s_last_click = ee_now();
    if (s_open) click();
    else if (techtree_capture()) techtree_click(s_cx, s_cy);
    else graphs_click(s_cx, s_cy);
}
/* one key or click out of the queue, to the uppermost thing that is up */
static void queued(int v)
{
    int tt = techtree_key_code(NULL);
    if (v == DIK_F1 && !capturing() && wiki_key()) return;                      /* 3.13.0 */
    if (page_capture() && !capturing() && v != DIK_F12) page_input(v);          /* EE+ pages */
    else if (v == 0x1000) click_ours();
    else if (s_open || v == DIK_F12) key(v);
    else if (tt && v == tt && !graphs_capture()) techtree_toggle();
    else if (techtree_capture()) techtree_key(v);
    else if (graphs_capture()) graphs_key(v);
    else key(v);
}
/* what waits for the game's window, or needs to be done once */
static void input_ready(void)
{
    static int inited;
    if (!inited) {
        inited = 1;
        InitializeCriticalSection(&s_qcs);
        s_qcs_ok = 1;
        hook_dinput();
    }
    if (s_msg_hook || !g_panel_hwnd) return;
    DWORD tid = GetWindowThreadProcessId(g_panel_hwnd, NULL);
    s_msg_hook = SetWindowsHookExA(WH_GETMESSAGE, msg_hook, NULL, tid);
    ee_log("settings panel: window message hook %s", s_msg_hook ? "ready" : "failed");
}
/* the keys as Windows has them, for a game whose keyboard has not been seen */
static void windows_keys(void)
{
    static const struct { int vk, dik; } own[6] = { { VK_ESCAPE, DIK_ESCAPE }, { VK_UP, DIK_UP }, { VK_DOWN, DIK_DOWN },
                                                    { VK_LEFT, DIK_LEFT }, { VK_RIGHT, DIK_RIGHT }, { VK_RETURN, DIK_RETURN } };
    static int st_f12, st_tt, st_own[6];
    int vk = 0;
    if (GetForegroundWindow() != g_panel_hwnd && g_panel_hwnd) return;
    if (async_edge(VK_F12, &st_f12)) toggle();
    if (s_kbd_seen) return;
    if (techtree_key_code(&vk) && async_edge(vk, &st_tt) && !s_open) techtree_toggle();
    for (int i = 0; s_open && i < 6; i++) if (async_edge(own[i].vk, &st_own[i])) key(own[i].dik);
}
static int windows_cursor(POINT *c) { return g_panel_hwnd && GetCursorPos(c) && ScreenToClient(g_panel_hwnd, c); }
/* the match report opens and closes by itself: its cursor starts where the game's cursor is */
static void cursor_start(void)
{
    POINT c;
    if (G.rt_w && g_game_dst.right > g_game_dst.left) {
        s_cx = g_game_dst.left + g_cursor_x * (float)(g_game_dst.right - g_game_dst.left) / G.rt_w;
        s_cy = g_game_dst.top + g_cursor_y * (float)(g_game_dst.bottom - g_game_dst.top) / G.rt_h;
    }
    if (windows_cursor(&c)) s_last_sys = c;
    s_mdx = s_mdy = 0;
}
/* the cursor: the Windows cursor when it moves, otherwise the DirectInput movement */
static void cursor_move(void)
{
    LONG dx = InterlockedExchange(&s_mdx, 0), dy = InterlockedExchange(&s_mdy, 0);
    POINT c;
    int seen = windows_cursor(&c);
    if (seen && (c.x != s_last_sys.x || c.y != s_last_sys.y)) {
        s_cx = (float)c.x; s_cy = (float)c.y;
    } else {
        float sp = fmaxf(G.sc_h / 1440.0f * 1.25f, 1);
        s_cx += dx * sp; s_cy += dy * sp;
    }
    if (seen) s_last_sys = c;
    s_cx = fmaxf(fminf(s_cx, (float)(G.sc_w - 1)), 0);
    s_cy = fmaxf(fminf(s_cy, (float)(G.sc_h - 1)), 0);
}
void panel_poll(void)
{
    static int was_cap, st_lb;
    input_ready();
    for (int v; (v = q_pop()) >= 0;) queued(v);
    windows_keys();
    page_frame();                           /* EE+ pages: which one is up, and its picture */
    int cap = capturing();
    if (cap && !was_cap && !s_open) cursor_start();
    /* the game gets no input for a moment after it closes (the click on Continue stays out of the game) */
    if (!cap && was_cap) s_block_until = ee_now() + 300.0;
    was_cap = cap;
    if (!cap) return;
    cursor_move();
    if (!s_mouse_seen && async_edge(VK_LBUTTON, &st_lb)) q_push(0x1000);
}

int panel_is_open(void) { return s_open; }

static float panel_scale(int W, int H)
{
    float k = fmaxf(H / 1080.0f, 0.73f);
    return fminf(k, fminf((W - 20) / (float)PW, (H - 20) / (float)PH));
}
static void draw_cursor(int W, int H)
{
    if (!s_cur_tex) render_cursor();
    if (!s_cur_srv) return;
    int x = (int)s_cx, y = (int)s_cy;
    RECT dst = { x - 1, y - 1, x - 1 + s_cw, y - 1 + s_ch };
    quad_draw(s_cur_srv, &dst, NULL, s_cw, s_ch, 4, W, H, NULL);
}
void panel_draw(int W, int H)
{
    graphs_draw(W, H, s_cx, s_cy);         /* 3.5: the match report (only over the game's statistics) */
    techtree_draw(W, H);                   /* 3.9 */
    if (!s_open) {
        if (graphs_capture() || techtree_capture()) draw_cursor(W, H);
        return;
    }
    float k = panel_scale(W, H);
    if (k != s_k) { s_k = k; panel_release(); }
    s_px = (W - (int)(PW * k + 0.5f)) / 2; s_py = (H - (int)(PH * k + 0.5f)) / 2;
    int r, o, d;
    hit(s_cx, s_cy, &r, &o, &d);
    s_hover_row = r; s_hover_opt = o; s_hover_btn = d;
    unsigned hsh = 2166136261u;
#define MIX(v) hsh = (hsh ^ (unsigned)(v)) * 16777619u
    for (int i = 0; i < P_ROWS; i++) MIX(s_sel[i] + 7);
    for (int i = 0; i < NCHIP; i++) MIX(s_chip[i] + 11);
    MIX(s_chip_foc);
    MIX(r + 3); MIX(o + 3); MIX(d); MIX(s_focus); MIX(s_keys); MIX(s_preset_base + 5); MIX(cfg.fps_limit); MIX(W); MIX(H);
    if (!s_tex || hsh != s_drawn_hash) { render_panel(); s_drawn_hash = hsh; }
    const float dim[4] = { 0.0f, 0.0f, 0.0f, 0.40f };       /* the game, darkened behind the panel */
    RECT all = { 0, 0, W, H };
    quad_draw(NULL, &all, NULL, 1, 1, 4, W, H, dim);
    if (s_srv) {
        RECT dst = { s_px, s_py, s_px + s_tw, s_py + s_th };
        quad_draw(s_srv, &dst, NULL, s_tw, s_th, 4, W, H, NULL);
    }
    draw_cursor(W, H);
}

/* ------------------------------------------------------------------ EE+ pages: the options on the Settings page */
int panel_option(int r, const wchar_t **label, const wchar_t *const **choice, int *chosen)
{
    if (r < 0 || r >= P_ROWS) return 0;
    *label = rows[r].label;
    *choice = (const wchar_t *const *)rows[r].opt;
    *chosen = s_sel[r];
    return rows[r].n;
}
void panel_option_choose(int r, int o) { if (r >= 0 && r < P_ROWS) choose(r, o); }
int panel_switch(int k, const wchar_t **label)
{
    if (k < 0 || k >= NCHIP) return -1;
    *label = chips[k].label;
    return s_chip[k];
}
void panel_switch_flip(int k) { choose(P_CHIPS, k); }
static struct { int sel[P_ROWS], chip[NCHIP], base; float k[NCHIP], epoch, bloom, haze; eeplus_cfg_t cfg; } s_before;
void panel_settings_open(void)
{
    sync_from_cfg();
    memcpy(s_before.sel, s_sel, sizeof s_sel);
    memcpy(s_before.chip, s_chip, sizeof s_chip);
    memcpy(s_before.k, s_chip_k, sizeof s_chip_k);
    s_before.base = s_preset_base;
    s_before.epoch = s_epoch; s_before.bloom = s_bloom; s_before.haze = s_haze;
    s_before.cfg = cfg;
}
void panel_settings_keep(void) { save_settings(); }
/* Cancel: every setting exactly as it was, also values that no row can show (VSync=game, the player's own numbers) */
void panel_settings_drop(void)
{
    memcpy(s_sel, s_before.sel, sizeof s_sel);
    memcpy(s_chip, s_before.chip, sizeof s_chip);
    memcpy(s_chip_k, s_before.k, sizeof s_chip_k);
    s_preset_base = s_before.base;
    s_epoch = s_before.epoch; s_bloom = s_before.bloom; s_haze = s_before.haze;
    eeplus_cfg_t now = cfg;
    cfg = s_before.cfg;
    cfg.trace_blits = now.trace_blits; cfg.text_mode = now.text_mode;      /* the renderer's own, set while it runs */
    if (cfg.msaa != now.msaa || cfg.shadows != now.shadows || cfg.shadow_map != now.shadow_map || cfg.ao != now.ao ||
        cfg.post != now.post || cfg.water != now.water) s_rebuild = 1;
    s_changed = 0;
}
void panel_settings_default(void) { restore_defaults(); }
