/*
 * EE+ Renderer stage 6 (EE+ 2.8) - the look of the 3D world, applied to the 3D view only (the HUD,
 * health bars, text and cursor are drawn afterwards and stay untouched):
 *  - colour per epoch: every epoch has its own light (warm amber in the Stone Age, golden in the
 *    Bronze Age, grey in the Dark Age, smoggy in the Industrial Age, cool blue in the Digital and
 *    Nano Ages ...). The epoch comes from its name in the top bar, in the game's own language; a change
 *    fades in over 3 s.
 *  - bloom: a soft glow around the brightest parts of the picture (fire, explosions, white walls)
 *  - distance haze: the far part of the view fades a little into the epoch's air colour
 *  - weather: snow on winter maps, passing rain showers on grass maps (or forced in the ini)
 * Only pixels the 3D view drew this frame are touched (the linear depth target of stage 3 is not
 * 0 there): HUD areas the game keeps from frame to frame must never be processed twice.
 */
#include "d3d11_backend.h"
#include "game.h"


typedef struct { float dst[4], src[4], px[4], wb[4], grade[4], shade[4], haze[4], zr[4], wx[4], cam[4];
                 float pj[4], vq[4], sunv[4], r0[4], r1[4], r2[4], tr[4], wp[4];
                 float fx0[4], fx1[4], lp[12][4], lc[12][4]; } PC;

/* epoch looks: white balance (warm + / cool -), green tint, saturation, contrast, exposure,
   haze colour and amount, shadow tint, bloom factor */
typedef struct { float warm, green, sat, con, expo, hr, hg, hb, ha, sr, sg, sb, bloom; } Look;
static const Look looks[15] = {
    /* 0 unknown */      { 0.00f,  0.000f, 1.00f, 0.08f, 1.00f, 0.74f, 0.76f, 0.78f, 0.16f,  0.000f,  0.000f,  0.000f, 1.0f },
    /* 1 Prehistoric */  { 0.07f,  0.010f, 0.92f, 0.12f, 1.00f, 0.86f, 0.74f, 0.56f, 0.22f,  0.020f,  0.008f, -0.010f, 1.0f },
    /* 2 Stone */        { 0.06f,  0.010f, 0.95f, 0.12f, 1.00f, 0.85f, 0.75f, 0.58f, 0.20f,  0.018f,  0.008f, -0.008f, 1.0f },
    /* 3 Copper */       { 0.055f, 0.005f, 1.00f, 0.10f, 1.00f, 0.86f, 0.76f, 0.58f, 0.18f,  0.020f,  0.006f, -0.008f, 1.0f },
    /* 4 Bronze */       { 0.05f,  0.000f, 1.02f, 0.10f, 1.01f, 0.85f, 0.77f, 0.60f, 0.18f,  0.018f,  0.008f, -0.006f, 1.1f },
    /* 5 Dark */         { -0.01f, 0.010f, 0.86f, 0.14f, 0.97f, 0.62f, 0.66f, 0.70f, 0.24f, -0.004f,  0.004f,  0.016f, 0.9f },
    /* 6 Middle */       { 0.015f, 0.005f, 0.94f, 0.10f, 1.00f, 0.72f, 0.72f, 0.70f, 0.20f,  0.004f,  0.004f,  0.006f, 1.0f },
    /* 7 Renaissance */  { 0.04f,  0.000f, 1.06f, 0.08f, 1.02f, 0.84f, 0.78f, 0.66f, 0.16f,  0.012f,  0.006f,  0.000f, 1.1f },
    /* 8 Imperial */     { 0.02f,  0.000f, 1.04f, 0.10f, 1.01f, 0.78f, 0.78f, 0.74f, 0.16f,  0.006f,  0.004f,  0.004f, 1.0f },
    /* 9 Industrial */   { 0.035f, 0.010f, 0.84f, 0.12f, 0.98f, 0.66f, 0.60f, 0.50f, 0.28f,  0.012f,  0.006f, -0.004f, 0.9f },
    /* 10 World War I */ { 0.00f,  0.015f, 0.80f, 0.14f, 0.97f, 0.62f, 0.63f, 0.57f, 0.26f,  0.000f,  0.008f,  0.006f, 0.9f },
    /* 11 World War II */{ -0.015f,0.010f, 0.84f, 0.13f, 0.98f, 0.63f, 0.65f, 0.66f, 0.24f, -0.002f,  0.004f,  0.012f, 1.0f },
    /* 12 Modern */      { -0.035f,0.000f, 1.00f, 0.10f, 1.00f, 0.68f, 0.76f, 0.86f, 0.18f, -0.006f,  0.000f,  0.016f, 1.1f },
    /* 13 Digital */     { -0.05f,-0.005f, 1.04f, 0.12f, 1.00f, 0.62f, 0.74f, 0.90f, 0.18f, -0.010f,  0.002f,  0.022f, 1.2f },
    /* 14 Nano */        { -0.06f, 0.010f, 1.08f, 0.12f, 1.02f, 0.58f, 0.80f, 0.90f, 0.18f, -0.012f,  0.008f,  0.022f, 1.3f },
};

int g_epoch;                                 /* 1..14 from the top bar (text.c), 0 unknown */
int g_world_off;                             /* debug A/B: a file "eeplus_world_off" next to the game turns 2.8's look off */
static int s_force_epoch = -1, s_force_weather = -2, s_fire_test;
static Look s_cur;                           /* the look on screen (fades towards the epoch's) */
static int s_cur_ok;
static DWORD s_last_tick;

static int s_ok = -1, s_built_for = -1;
static ID3D11VertexShader *s_vs;
static ID3D11PixelShader *s_ps_bright, *s_ps_down, *s_ps_blur, *s_ps_final;
static ID3D11Buffer *s_cb;
static ID3D11Texture2D *s_scene;
static ID3D11ShaderResourceView *s_scene_srv;
static ID3D11Texture2D *s_b[4];              /* quarter a/b, sixteenth a/b */
static ID3D11RenderTargetView *s_b_rtv[4];
static ID3D11ShaderResourceView *s_b_srv[4];
static int s_w, s_h, s_qw, s_qh, s_sw, s_sh;

/* terrain climate for the weather: what the ground textures look like */
static double s_snow_w, s_sand_w, s_all_w;
static int s_climate;                        /* 0 unknown / grass, 1 winter, 2 desert */
static DWORD s_climate_tick;
static float s_camx, s_camy;
static float s_prevV[16];
static int s_prev_ok;

/* 3.3: fires seen in the 3D view (d3d_device.c reports flame sprites), as lights in the world */
typedef struct { int used; float w[3], rad, col[3], target, cur; DWORD seen; } Fire;
#define NFIRE 32
static Fire s_fire[NFIRE];
static float s_snow, s_wet, s_rain_now;

float post_rain(void) { return s_rain_now; }

void post_note_fire(const float w[3], float radius, const float rgb[3], float strength)
{
    if (strength <= 0.02f) return;
    float s = strength * (radius * 1.2f < 0.3f ? 0.3f : radius * 1.2f > 1.0f ? 1.0f : radius * 1.2f);
    Fire *f = NULL, *fr = NULL;
    for (int i = 0; i < NFIRE; i++) {
        Fire *q = &s_fire[i];
        if (!q->used) { if (!fr) fr = q; continue; }
        float dx = q->w[0] - w[0], dy = q->w[1] - w[1], dz = q->w[2] - w[2], lim = q->rad > 1.0f ? q->rad : 1.0f;
        if (dx * dx + dy * dy + dz * dz < lim * lim) { f = q; break; }
    }
    if (!f) {
        if (!fr) return;
        f = fr;
        memset(f, 0, sizeof *f);
        f->used = 1;
        memcpy(f->w, w, 12);
        f->rad = radius;
    }
    float mx = rgb[0] > rgb[1] ? rgb[0] : rgb[1];
    if (rgb[2] > mx) mx = rgb[2];
    if (mx < 1e-3f) mx = 1;
    const float base[3] = { 1.0f, 0.62f, 0.26f };
    for (int k = 0; k < 3; k++) f->col[k] = 0.5f * rgb[k] / mx + 0.5f * base[k];
    if (f->seen != G.frames + 1) { f->seen = G.frames + 1; f->target = 0; }
    f->target += s;
    if (f->target > 1.6f) f->target = 1.6f;
    for (int k = 0; k < 3; k++) f->w[k] += (w[k] - f->w[k]) * 0.3f;
    if (radius > f->rad) f->rad = radius; else f->rad += (radius - f->rad) * 0.1f;
}

static void release_targets(void)
{
    SAFE_RELEASE(s_scene_srv); SAFE_RELEASE(s_scene);
    for (int i = 0; i < 4; i++) { SAFE_RELEASE(s_b_srv[i]); SAFE_RELEASE(s_b_rtv[i]); SAFE_RELEASE(s_b[i]); }
    s_w = s_h = 0;
}

void post_release(void) { release_targets(); }

int post_enabled(void) { return cfg.post && G.fl >= D3D_FEATURE_LEVEL_10_0; }

static void release_passes(void)
{
    SAFE_RELEASE(s_vs); SAFE_RELEASE(s_ps_bright); SAFE_RELEASE(s_ps_down); SAFE_RELEASE(s_ps_blur); SAFE_RELEASE(s_ps_final);
    SAFE_RELEASE(s_cb);
    s_ok = -1;
}
void post_device_release(void) { release_targets(); release_passes(); }

/* with every new resolution, setting or device, so nothing is left to do in the first 3D frame */
void post_set_mode(void)
{
    if (!post_enabled() || (s_ok >= 0 && s_built_for == g_msaa)) return;
    release_passes();
    s_ok = 0;
    s_built_for = g_msaa;
    s_vs = shader_vs("vs_post");
    s_ps_bright = shader_ps("ps_bright", g_msaa); s_ps_final = shader_ps("ps_final", g_msaa);
    s_ps_down = shader_ps("ps_down", 1); s_ps_blur = shader_ps("ps_blur", 1);
    D3D11_BUFFER_DESC bd = { sizeof(PC), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    s_ok = s_vs && s_ps_bright && s_ps_final && s_ps_down && s_ps_blur && SUCCEEDED(ID3D11Device_CreateBuffer(G.dev, &bd, NULL, &s_cb));
    if (!s_ok) ee_log("world look shaders unavailable: bloom, epoch colour and weather off");
}

static int make_rt(int w, int h, DXGI_FORMAT f, ID3D11Texture2D **t, ID3D11RenderTargetView **r, ID3D11ShaderResourceView **s)
{
    D3D11_TEXTURE2D_DESC td = { (UINT)w, (UINT)h, 1, 1, f, { 1, 0 }, D3D11_USAGE_DEFAULT,
                                (r ? D3D11_BIND_RENDER_TARGET : 0) | D3D11_BIND_SHADER_RESOURCE, 0, 0 };
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, t))) return 0;
    if (r && FAILED(ID3D11Device_CreateRenderTargetView(G.dev, (ID3D11Resource *)*t, NULL, r))) return 0;
    return SUCCEEDED(ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)*t, NULL, s));
}

static int ensure_targets(void)
{
    static unsigned failed;                      /* no room for them: not again before the settings or the resolution change */
    if (s_scene && s_w == G.rt_w && s_h == G.rt_h) return 1;
    if (failed == g_target_gen) return 0;
    release_targets();
    s_w = G.rt_w; s_h = G.rt_h;
    s_qw = (s_w + 3) / 4; s_qh = (s_h + 3) / 4;
    s_sw = (s_qw + 3) / 4; s_sh = (s_qh + 3) / 4;
    int ok = make_rt(s_w, s_h, DXGI_FORMAT_B8G8R8A8_UNORM, &s_scene, NULL, &s_scene_srv);
    for (int i = 0; i < 4 && ok; i++)
        ok = make_rt(i < 2 ? s_qw : s_sw, i < 2 ? s_qh : s_sh, DXGI_FORMAT_R16G16B16A16_FLOAT, &s_b[i], &s_b_rtv[i], &s_b_srv[i]);
    if (!ok) { ee_log("world look targets %dx%d failed: off", s_w, s_h); release_targets(); failed = g_target_gen; return 0; }
    return 1;
}

/* ---- epoch from the top bar (text.c calls this for text drawn at the top of the screen) */
/* The names are the game's own texts in the loaded Language.dll (30145 Prehistoric Age .. 30158 Nano Age), so any
   language works; the English words are for a Language.dll without them. */
enum { LANG_AGE = 30145 };
static char s_age_name[16][64];              /* 1..15: The Art of Conquest's Space Age follows the Nano Age (30159) */
void post_age_names(HMODULE lang)
{
    for (int e = 1; e <= EE_AGES; e++) {
        s_age_name[e][0] = 0;
        if (lang && LoadStringA(lang, LANG_AGE + e - 1, s_age_name[e], sizeof s_age_name[e]) < 3) s_age_name[e][0] = 0;
    }
}
int post_age_of(const char *s)
{
    size_t best = 0;
    int age = 0;
    for (int e = 1; e <= EE_AGES; e++) {         /* the longest one: "WW I" is also in "WW II" */
        size_t n = strlen(s_age_name[e]);
        if (n > best && strstr(s, s_age_name[e])) { best = n; age = e; }
    }
    if (age) return age;
    if (!strstr(s, "Age") && !strstr(s, "Renaissance")) return 0;
    /* the more specific names first ("World War II" before "World War I") */
    static const struct { const char *k; int e; } names[] = {
        { "Prehistoric", 1 }, { "Stone", 2 }, { "Copper", 3 }, { "Bronze", 4 }, { "Dark", 5 }, { "Middle", 6 },
        { "Renaissance", 7 }, { "Imperial", 8 }, { "Industrial", 9 }, { "WW2", 11 }, { "World War II", 11 }, { "WW1", 10 },
        { "World War I", 10 }, { "Modern", 12 }, { "Digital", 13 }, { "Nano", 14 }, { "Space Age", 15 } };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (names[i].e <= EE_AGES && strstr(s, names[i].k)) return names[i].e;
    return 0;
}
int post_note_text(const char *s, int x, int y)
{
    static HMODULE lang;
    if (y > 60 || x < G.rt_w / 5 || x > G.rt_w * 4 / 5) return 0;
    HMODULE h = GetModuleHandleA("Language.dll");
    if (h != lang) { lang = h; post_age_names(h); }
    int e = post_age_of(s);
    if (e && e != g_epoch) { ee_log("epoch: %s (%d)", s, e); g_epoch = e; }
    return e != 0;                       /* 3.9.6: this is the age name in the top bar */
}

/* ---- the game's water layer: a texture that is blue on average */
int post_is_water(const Surf *t)
{
    if (!t || !t->root || !t->root->avg_ok || !cfg.water) return 0;
    const float *a = t->root->avg;
    return a[2] > a[0] + 0.08f && a[2] > 0.28f && a[2] >= a[1] - 0.04f;
}

/* ---- climate: the average colour of every ground texture, weighted by how much ground uses it */
void post_note_ground(const Surf *t, int nv)
{
    if (!t || !t->root || !t->root->avg_ok || nv <= 0) return;
    const float *a = t->root->avg;
    float mx = a[0] > a[1] ? (a[0] > a[2] ? a[0] : a[2]) : (a[1] > a[2] ? a[1] : a[2]);
    float mn = a[0] < a[1] ? (a[0] < a[2] ? a[0] : a[2]) : (a[1] < a[2] ? a[1] : a[2]);
    s_all_w += nv;
    if (mn > 0.62f && mx - mn < 0.12f && a[2] >= a[0] - 0.02f) s_snow_w += nv;      /* cool white, not light sand */
    else if (a[0] > 0.5f && a[0] >= a[1] && a[1] > a[2] && a[0] - a[2] > 0.16f && a[1] > 0.38f) s_sand_w += nv;
}

static void update_climate(void)
{
    DWORD now = GetTickCount();
    if (!s_climate_tick) s_climate_tick = now;
    if (now - s_climate_tick < 4000) return;
    s_climate_tick = now;
    if (s_all_w < 500) return;
    double snow = s_snow_w / s_all_w, sand = s_sand_w / s_all_w;
    int c = snow > 0.30 ? 1 : (sand > 0.45 ? 2 : 0);
    if (c != s_climate) ee_log("map climate: %s (ground: %.0f%% snow, %.0f%% sand)", c == 1 ? "winter" : c == 2 ? "desert" : "grass",
                               snow * 100, sand * 100);
    s_climate = c;
    s_snow_w = s_sand_w = s_all_w = 0;
}

static void set_quad(PC *c, const RECT *r, int tw, int th)
{
    c->dst[0] = r->left * 2.0f / tw - 1; c->dst[1] = 1 - r->top * 2.0f / th;
    c->dst[2] = r->right * 2.0f / tw - 1; c->dst[3] = 1 - r->bottom * 2.0f / th;
}

static void pass(PC *c, ID3D11RenderTargetView *rt, int tw, int th, ID3D11PixelShader *ps, ID3D11ShaderResourceView *srv0)
{
    ID3D11DeviceContext *x = G.ctx;
    ID3D11DeviceContext_OMSetRenderTargets(x, 1, &rt, NULL);
    D3D11_VIEWPORT vp = { 0, 0, (float)tw, (float)th, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(x, 1, &vp);
    ID3D11DeviceContext_UpdateSubresource(x, (ID3D11Resource *)s_cb, 0, NULL, c, 0, 0);
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 1, &srv0);
    ID3D11DeviceContext_PSSetShader(x, ps, NULL, 0);
    ID3D11DeviceContext_Draw(x, 4, 0);
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 1, &none);
}

static void lerp_look(Look *a, const Look *b, float k)
{
    float *p = (float *)a;
    const float *q = (const float *)b;
    for (size_t i = 0; i < sizeof(Look) / sizeof(float); i++) p[i] += (q[i] - p[i]) * k;
}

/* the 3D view of this frame */
typedef struct { float V[16], proj[4], zmin, zmax; RECT vr; DWORD now, match_t0; float dt; } View;
typedef struct { int type; float amount; } Weather;             /* 0 none, 1 snow, 2 rain */

static int switched_on(const char *name)                         /* a file with this name next to the game */
{
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "%s", g_dir, name);
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

/* tests and work on the renderer ([Debug] TraceCalls): files next to the game change the picture while it runs */
static void debug_switches(void)
{
    if (G.frames % 24 == 0 && switched_on("reload")) {           /* read the settings again */
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "reload", g_dir);
        DeleteFileA(p);
        eeplus_reload_config();
    }
    if (G.frames % 4) return;
    int off = switched_on("world_off");
    if (off != g_world_off) ee_log("world look %s (debug switch)", off ? "off" : "on");
    g_world_off = off;
    s_force_weather = switched_on("weather_rain") ? 2 : switched_on("weather_snow") ? 1 : -2;
    s_fire_test = switched_on("fire_test");
    s_force_epoch = -1;
    for (int e = 0; e <= 14; e++) {
        char name[16];
        snprintf(name, sizeof name, "epoch_%d", e);
        if (switched_on(name)) s_force_epoch = e;
    }
}

/* time since the last picture, and when the match began */
static void view_time(View *v)
{
    static DWORD match_t0;
    v->now = GetTickCount();
    if (!match_t0 || v->now - s_last_tick > 20000) {             /* a new match (or back from the menus) */
        match_t0 = v->now;
        s_snow = s_wet = 0;
        memset(s_fire, 0, sizeof s_fire);
    }
    v->match_t0 = match_t0;
    v->dt = s_last_tick ? (v->now - s_last_tick) / 1000.0f : 0;
    s_last_tick = v->now;
}

/* the look: fades towards the current epoch's */
static const Look *look_now(const View *v)
{
    int ep = s_force_epoch >= 0 ? s_force_epoch : g_epoch;
    const Look *want = &looks[ep >= 0 && ep <= 14 ? ep : 0];
    if (!s_cur_ok) { s_cur = *want; s_cur_ok = 1; }
    else lerp_look(&s_cur, want, v->dt > 0.5f ? 1.0f : 1 - expf(-v->dt / 1.0f));
    return &s_cur;
}

static Weather weather_now(const View *v)
{
    int wtype = 0;
    float wamt = 0;
    int want_w = s_force_weather > -2 ? s_force_weather : cfg.weather;   /* -1 auto, 0 off, 1 snow, 2 rain */
    if (want_w == -1) {
        if (s_climate == 1) { wtype = 1; wamt = 0.7f; }
        else if (s_climate == 0 && s_all_w >= 0) {
            /* passing showers on grass maps: 80 s of rain every 7 minutes, fading in and out */
            float ph = fmodf((v->now - v->match_t0) / 1000.0f, 480.0f);     /* the first shower 5 minutes in */
            if (ph > 300.0f && ph < 380.0f) {
                float k = (ph - 300.0f) / 80.0f;
                wtype = 2; wamt = sinf(k * 3.14159265f);
                wamt = wamt > 0.6f ? 1.0f : wamt / 0.6f;
                wamt *= 0.8f;
            }
        }
    } else if (want_w == 1) { wtype = 1; wamt = 0.8f; }
    else if (want_w == 2) { wtype = 2; wamt = 0.85f; }
    wamt *= cfg.weather_amount;
    if (wamt <= 0.01f) wtype = 0;
    return (Weather){ wtype, wamt };
}

/* camera motion for the weather's parallax: where the world point under the view centre moved */
static void follow_camera(const View *v)
{
    float zc = (v->zmin + v->zmax) * 0.5f;
    if (zc < 1) zc = 1;
    if (s_prev_ok) {
        /* world position of view point (0,0,zc) last frame: invert the previous rigid view matrix */
        const float *P = s_prevV;
        float t[3] = { -P[12], -P[13], zc - P[14] };
        float w[3] = { t[0] * P[0] + t[1] * P[1] + t[2] * P[2], t[0] * P[4] + t[1] * P[5] + t[2] * P[6],
                       t[0] * P[8] + t[1] * P[9] + t[2] * P[10] };
        float vx = w[0] * v->V[0] + w[1] * v->V[4] + w[2] * v->V[8] + v->V[12], vy = w[0] * v->V[1] + w[1] * v->V[5] + w[2] * v->V[9] + v->V[13];
        float sx = vx * v->proj[0] / zc * (v->vr.right - v->vr.left) * 0.5f, sy = -vy * v->proj[1] / zc * (v->vr.bottom - v->vr.top) * 0.5f;
        if (fabsf(sx) < 400 && fabsf(sy) < 400) { s_camx += sx; s_camy += sy; }
    }
    s_camx = fmodf(s_camx, 100000.0f); s_camy = fmodf(s_camy, 100000.0f);
}

/* 3.3: what the weather leaves behind. Snow builds up while it snows and melts slowly afterwards (winter
   maps keep it on roofs and trees); rain soaks the ground quickly and it dries in a minute or so */
static void ground_weather(PC *c, const View *v, const Weather *w)
{
    float fdt = v->dt > 0.2f ? 0.2f : v->dt;
    if (s_force_weather > -2) fdt *= 8;                               /* debug: forced weather runs fast */
    s_rain_now = w->type == 2 ? w->amount : 0;
    if (cfg.ground_weather) {
        s_snow += w->type == 1 ? fdt / 40.0f : -fdt / 90.0f;
        s_wet += w->type == 2 ? fdt / 12.0f : -fdt / 70.0f;
        s_snow = s_snow < 0 ? 0 : s_snow > 1 ? 1 : s_snow;
        s_wet = s_wet < 0 ? 0 : s_wet > 1 ? 1 : s_wet;
        c->fx0[1] = s_climate == 1 && s_snow < 0.8f ? 0.8f : s_snow;
        c->fx0[2] = s_wet;
        c->fx0[3] = s_climate == 1 ? 0 : s_snow * 0.9f;
    } else s_snow = s_wet = 0;
    c->fx0[0] = cfg.cloud_shadows * (1 - 0.6f * s_rain_now) * (w->type == 1 ? 0.5f : 1.0f);
    c->fx1[2] = s_rain_now;
}

static void test_fire(const View *v)
{
    /* where the middle of the view meets the plane z = 2.4 (about the ground of the test map plus a little) */
    const float tv[3] = { -v->V[12], -v->V[13], -v->V[14] };
    const float o[3] = { tv[0] * v->V[0] + tv[1] * v->V[1] + tv[2] * v->V[2], tv[0] * v->V[4] + tv[1] * v->V[5] + tv[2] * v->V[6],
                   tv[0] * v->V[8] + tv[1] * v->V[9] + tv[2] * v->V[10] };
    const float dv[3] = { v->V[2], v->V[6], v->V[10] };
    float k = fabsf(dv[2]) > 1e-4f ? (2.4f - o[2]) / dv[2] : (v->zmin + v->zmax) * 0.5f;
    float w[3] = { o[0] + dv[0] * k, o[1] + dv[1] * k, o[2] + dv[2] * k };
    const float warm[3] = { 1.0f, 0.55f, 0.2f };
    post_note_fire(w, 0.6f, warm, 1.5f);
}

/* fires: fade towards what was seen this frame, the 12 strongest become lights */
static void fire_lights(PC *c, const View *v)
{
    int n = 0;
    float k = 1 - expf(-(v->dt > 0.3f ? 0.3f : v->dt) / 0.12f);
    float tsec = v->now / 1000.0f;
    for (int i = 0; i < NFIRE && n < 12; i++) {
        Fire *f = &s_fire[i];
        if (!f->used) continue;
        int seen = f->seen == G.frames + 1 || f->seen == G.frames;
        f->cur += ((seen ? f->target : 0) - f->cur) * k;
        if (!seen && f->cur < 0.02f) { f->used = 0; continue; }
        float vx = f->w[0] * v->V[0] + f->w[1] * v->V[4] + f->w[2] * v->V[8] + v->V[12], vy = f->w[0] * v->V[1] + f->w[1] * v->V[5] + f->w[2] * v->V[9] + v->V[13],
              vz = f->w[0] * v->V[2] + f->w[1] * v->V[6] + f->w[2] * v->V[10] + v->V[14];
        if (vz < 0.5f) continue;
        float fl = 0.86f + 0.14f * sinf(tsec * 11.0f + i * 2.3f) * sinf(tsec * 17.3f + i * 1.1f);
        c->lp[n][0] = vx; c->lp[n][1] = vy; c->lp[n][2] = vz; c->lp[n][3] = 2.2f + f->rad * 3.5f;
        c->lc[n][0] = f->col[0]; c->lc[n][1] = f->col[1]; c->lc[n][2] = f->col[2];
        c->lc[n][3] = (f->cur > 1.4f ? 1.4f : f->cur) * cfg.fire_light * fl;
        n++;
    }
    c->fx1[0] = (float)n;
    c->fx1[1] = cfg.heat_shimmer;
    static int said;
    if (n && !said++) ee_log("fire light: the first fire in view");
}

static void colours(PC *c, const Look *L)
{
    float m = cfg.epoch_look * 1.4f;
    float wr = 1 + L->warm * m, wg = 1 + L->green * m, wbv = 1 - L->warm * m;
    float wl = 0.2126f * wr + 0.7152f * wg + 0.0722f * wbv;
    c->wb[0] = wr / wl; c->wb[1] = wg / wl; c->wb[2] = wbv / wl;
    c->wb[3] = 1 + (L->sat - 1) * m;
    c->grade[0] = L->con * m;
    c->grade[1] = 1 + (L->expo - 1) * m;
    c->grade[2] = 0.82f;
    c->grade[3] = cfg.bloom * L->bloom * (s_climate == 1 ? 0.4f : 1.0f);   /* snow is bright everywhere: less glow */
    c->shade[0] = L->sr * m; c->shade[1] = L->sg * m; c->shade[2] = L->sb * m;
    c->haze[0] = L->hr; c->haze[1] = L->hg; c->haze[2] = L->hb; c->haze[3] = L->ha * 0.6f * cfg.haze;
}

/* 3.9.1: low mist per age (more in the early ages and the smoky industrial ones), more in rain and snow */
static float mist_now(const Weather *w)
{
    static const float mist[15] = { 0.35f, 0.55f, 0.55f, 0.50f, 0.45f, 0.60f, 0.50f, 0.40f, 0.40f, 0.55f, 0.50f, 0.45f, 0.30f, 0.25f, 0.20f };
    int e = g_epoch >= 1 && g_epoch <= 14 ? g_epoch : 0;
    float mv = mist[e] + (w->type == 2 ? 0.30f * w->amount : w->type == 1 ? 0.20f * w->amount : 0);
    return cfg.post && !g_world_off ? mv * cfg.haze * cfg.mist : 0;
}

static void view_constants(PC *c, const View *v, const Weather *w)
{
    c->zr[0] = v->zmin; c->zr[1] = v->zmax; c->zr[2] = (float)v->vr.top; c->zr[3] = (float)v->vr.bottom;
    c->wx[0] = (float)w->type; c->wx[1] = w->amount; c->wx[2] = fmodf(v->now / 1000.0f, 3600.0f);
    c->wx[3] = mist_now(w);
    c->cam[0] = s_camx; c->cam[1] = s_camy; c->cam[2] = (float)v->vr.left; c->cam[3] = (float)v->vr.right;
    c->px[2] = (float)s_w; c->px[3] = (float)s_h;
    memcpy(c->pj, v->proj, 16);
    c->vq[0] = (float)v->vr.left; c->vq[1] = (float)v->vr.top; c->vq[2] = (float)(v->vr.right - v->vr.left); c->vq[3] = (float)(v->vr.bottom - v->vr.top);
    if (shadow_sun_view(c->sunv)) c->sunv[3] = 1;
    for (int k = 0; k < 3; k++) { c->r0[k] = v->V[k]; c->r1[k] = v->V[4 + k]; c->r2[k] = v->V[8 + k]; c->tr[k] = v->V[12 + k]; }
    if (G.lw_srv && cfg.water) { c->wp[0] = 1; c->wp[1] = cfg.water_amount; c->wp[2] = cfg.water_reflect; c->wp[3] = cfg.water_foam; }
}

/* bright parts at quarter size, blurred, and a wider blur at a sixteenth */
static void glow(PC *c)
{
    if (c->grade[3] <= 0.001f) {
        float zero[4] = { 0 };
        ID3D11DeviceContext_ClearRenderTargetView(G.ctx, s_b_rtv[0], zero);
        ID3D11DeviceContext_ClearRenderTargetView(G.ctx, s_b_rtv[2], zero);
        return;
    }
    RECT fq = { 0, 0, s_qw, s_qh }, fs = { 0, 0, s_sw, s_sh };
    set_quad(c, &fq, s_qw, s_qh);
    c->src[0] = 0; c->src[1] = 0; c->src[2] = (float)(s_qw * 4) / s_w; c->src[3] = (float)(s_qh * 4) / s_h;
    c->px[0] = 1.0f / s_w; c->px[1] = 1.0f / s_h;
    pass(c, s_b_rtv[0], s_qw, s_qh, s_ps_bright, s_scene_srv);
    c->src[2] = c->src[3] = 1;
    c->px[0] = 1.0f / s_qw; c->px[1] = 0;
    pass(c, s_b_rtv[1], s_qw, s_qh, s_ps_blur, s_b_srv[0]);
    c->px[0] = 0; c->px[1] = 1.0f / s_qh;
    pass(c, s_b_rtv[0], s_qw, s_qh, s_ps_blur, s_b_srv[1]);
    set_quad(c, &fs, s_sw, s_sh);
    c->src[2] = (float)(s_sw * 4) / s_qw; c->src[3] = (float)(s_sh * 4) / s_qh;
    c->px[0] = 1.0f / s_qw; c->px[1] = 1.0f / s_qh;
    pass(c, s_b_rtv[2], s_sw, s_sh, s_ps_down, s_b_srv[0]);
    c->src[2] = c->src[3] = 1;
    for (int k = 0; k < 2; k++) {
        c->px[0] = 1.0f / s_sw; c->px[1] = 0;
        pass(c, s_b_rtv[3], s_sw, s_sh, s_ps_blur, s_b_srv[2]);
        c->px[0] = 0; c->px[1] = 1.0f / s_sh;
        pass(c, s_b_rtv[2], s_sw, s_sh, s_ps_blur, s_b_srv[3]);
    }
}

/* a copy of the 3D view to read from, and the state all passes share */
static void begin_passes(void)
{
    ID3D11DeviceContext *x = G.ctx;
    /* the 3D view's targets (depth, normals, water) are read below: Direct3D gives nothing to read while they are still
       bound for drawing, as they are when shadows and ambient occlusion are both off */
    ID3D11DeviceContext_OMSetRenderTargets(x, 0, NULL, NULL);
    if (msaa_active())
        ID3D11DeviceContext_ResolveSubresource(x, (ID3D11Resource *)s_scene, 0, (ID3D11Resource *)G.ms_rt, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    else ID3D11DeviceContext_CopyResource(x, (ID3D11Resource *)s_scene, (ID3D11Resource *)G.rt);

    float bf[4] = { 0 };
    ID3D11DeviceContext_IASetInputLayout(x, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(x, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(x, s_vs, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(x, 5, 1, &s_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(x, 5, 1, &s_cb);
    ID3D11DeviceContext_PSSetSamplers(x, 0, 1, &G.smp_linear);
    ID3D11DeviceContext_OMSetBlendState(x, G.bs_opaque, bf, 0xffffffffu);
    ID3D11DeviceContext_OMSetDepthStencilState(x, G.dss_off, 0);
    ID3D11DeviceContext_RSSetState(x, G.rs_plain);
    ID3D11DeviceContext_PSSetShaderResources(x, 1, 1, &G.lz_srv);
    ID3D11DeviceContext_PSSetShaderResources(x, 4, 1, &G.lw_srv);
}

/* the final picture over the 3D view */
static void final_pass(PC *c, const RECT *vr)
{
    ID3D11DeviceContext *x = G.ctx;
    set_quad(c, vr, s_w, s_h);
    c->src[0] = (float)vr->left / s_w; c->src[1] = (float)vr->top / s_h;
    c->src[2] = (float)vr->right / s_w; c->src[3] = (float)vr->bottom / s_h;
    c->px[0] = 1.0f / s_w; c->px[1] = 1.0f / s_h;
    ID3D11ShaderResourceView *srv[4] = { s_scene_srv, G.lz_srv, s_b_srv[0], s_b_srv[2] };
    ID3D11DeviceContext_PSSetShaderResources(x, 5, 1, &G.ln_srv);
    ID3D11RenderTargetView *rt = active_rtv();
    ID3D11DeviceContext_OMSetRenderTargets(x, 1, &rt, NULL);
    D3D11_VIEWPORT vp = { 0, 0, (float)s_w, (float)s_h, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(x, 1, &vp);
    ID3D11DeviceContext_UpdateSubresource(x, (ID3D11Resource *)s_cb, 0, NULL, c, 0, 0);
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 4, srv);
    ID3D11DeviceContext_PSSetShader(x, s_ps_final, NULL, 0);
    ID3D11DeviceContext_Draw(x, 4, 0);
    ID3D11ShaderResourceView *none[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 6, none);
    device_invalidate_rt();
}

static void time_log(double ms, const View *v, const Weather *w, int fires)
{
    static double tm;
    static long n;
    static DWORD t1;
    tm += ms; n++;
    if (!t1) t1 = v->now;
    if (v->now - t1 < 10000) return;
    ee_log("world look: %.2f ms per frame, epoch %d, weather %d (%.2f), climate %d, snow %.2f, wet %.2f, fires %d", tm / n, g_epoch,
           w->type, w->amount, s_climate, s_snow, s_wet, fires);
    tm = 0; n = 0; t1 = v->now;
}

/* the 3D part of the frame is complete (called after the shadow pass) */
void post_apply(void)
{
    if (cfg.debug) debug_switches();
    if (!post_enabled() || !G.lz_srv || g_world_off) return;
    View v;
    if (!shadow_camera(v.V, v.proj, &v.vr, &v.zmin, &v.zmax)) return;
    if (s_ok != 1 || s_built_for != g_msaa || !ensure_targets()) return;
    double t0 = cfg.debug ? ee_now() : 0;
    view_time(&v);
    const Look *look = look_now(&v);
    update_climate();
    Weather w = weather_now(&v);
    if (w.type) follow_camera(&v);
    memcpy(s_prevV, v.V, sizeof s_prevV);
    s_prev_ok = 1;
    PC c;
    memset(&c, 0, sizeof c);
    ground_weather(&c, &v, &w);
    if (s_fire_test) test_fire(&v);
    if (cfg.fire_light > 0) fire_lights(&c, &v);
    colours(&c, look);
    view_constants(&c, &v, &w);
    begin_passes();
    glow(&c);
    final_pass(&c, &v.vr);
    if (cfg.debug) time_log(ee_now() - t0, &v, &w, (int)c.fx1[0]);
}
