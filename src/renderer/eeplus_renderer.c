/*
 * EE+ Renderer  -  a new renderer plugin for Empire Earth (2001),
 * part of EE+
 *
 * The game discovers renderer plugins by their four C exports (PIMGetType / PIMGetName /
 * PIMIsValid / RPIMGetRasterizer) and picks the one whose name matches the registry value
 * HKCU\Software\SSSI\Empire Earth\"Rasterizer Name" (NeoEE: Software\Neo\Empire Earth).
 *
 * Stage 1 ("wrap, then replace"): we load a private copy of the original "Direct3D Hardware TnL"
 * plugin and hand the engine its rasterizer object, with the object's 82-slot vtable routed
 * through our own table (profiler + per-slot replacement).
 *
 * Stage 2 (Backend=d3d11, the default): the copy's DirectDraw imports are pointed at our own
 * DirectDraw 7 / Direct3D 7 implementation, which draws everything with Direct3D 11
 * (d3d11_backend.h). No dgVoodoo or other wrapper is involved; the classic path (real DirectDraw,
 * dgVoodoo if installed) is still there with Backend=classic.
 * All settings come from eeplus_renderer.ini next to the DLL.
 *
 * Build: i686-w64-mingw32-gcc (see Makefile). No code from other projects is used.
 */
#include "d3d11_backend.h"
#include "build.h"
#include "music.h"
#include <stdarg.h>

#define NSLOTS 82
#define ORIGINAL_PLUGIN "DX7HRTnLDisplay.dll"
#define OUR_NAME EEP_RENDERER_NAME
#define OLD_NAME EEP_FOREIGN_RENDERER            /* a name the registry may still hold */
#define LAUNCHER EEP_LAUNCHER_EXE
static const char *g_our_name = OUR_NAME;
static void startup_once(void);
#define RAST_TYPE 0x72617374u            /* 'rast' */

/* ------------------------------------------------------------------ settings + log */
char g_dir[MAX_PATH];
eeplus_cfg_t cfg = {
    .backend = 1, .vsync = -1, .scaling = 0, .sharp = 1, .anisotropy = 16, .trilinear = 1, .lod_bias = -0.25f,
    .sun = 1.0f, .ambient = 1.0f, .specular = 0, .spec_power = 24.0f, .debug = 0, .force32 = 1, .msaa = 4, .a2c = 1, .text_light = 1, .hud_protect = 1, .post = 1, .epoch_look = 1.0f, .bloom = 0.35f, .haze = 1.0f, .mist = 1.0f, .weather = -1, .weather_amount = 1.0f, .pixel_light = 1, .highlights = 0.6f, .fps_limit = 0, .fps_counter = 0, .water = 1, .water_amount = 1.0f, .water_reflect = 1.0f, .water_foam = 1.0f,
    .text_mode = 1, .text_contrast = 1.0f, .font_replace = "",
    .shadows = 1, .shadow_strength = 0.5f, .shadow_map = 2048, .shadow_soft = 1, .blob_alpha = 0.35f,
    .sun_fixed = 0, .sun_az = 0, .sun_el = 0, .sun_min_el = 38.0f, .ao = 1, .ao_strength = 0.6f,
    .fire_light = 1.0f, .heat_shimmer = 1.0f, .soft_particles = 1, .wind = 1.0f, .cloud_shadows = 1.0f, .ground_weather = 1,
    .terrain_detail = 1.0f,
};
static int g_profile;               /* write the slot profile to eeplus_renderer.log */
static int g_d3d11;                 /* stage 2 backend active */

static CRITICAL_SECTION g_logcs;
#define LOG_MAX  (2 * 1024 * 1024)           /* a log of this size starts again with its last part */
#define LOG_KEEP (256 * 1024)
static void log_shorten(const char *path)
{
    char *b = malloc(LOG_KEEP);
    FILE *f = b ? fopen(path, "rb") : NULL;
    size_t n = 0, at = 0;
    if (f && !fseek(f, -(long)LOG_KEEP, SEEK_END)) n = fread(b, 1, LOG_KEEP, f);
    if (f) fclose(f);
    while (at < n && b[at] != '\n') at++;    /* from a whole line on */
    if (at < n && (f = fopen(path, "wb")) != NULL) {
        fputs("(the older part of this log was removed)\r\n", f);
        fwrite(b + at + 1, 1, n - at - 1, f);
        fclose(f);
    }
    free(b);
}
void ee_log(const char *fmt, ...)
{
    char path[MAX_PATH], buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof buf - 1, fmt, ap);
    buf[sizeof buf - 1] = 0;
    va_end(ap);
    EnterCriticalSection(&g_logcs);
    snprintf(path, sizeof path, "%s\\" EEP_LOG, g_dir);
    FILE *f = fopen(path, "a");
    if (f) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "[%02d:%02d:%02d] %s\n", t.wHour, t.wMinute, t.wSecond, buf);
        long size = ftell(f);
        fclose(f);
        if (size > LOG_MAX) log_shorten(path);
    }
    LeaveCriticalSection(&g_logcs);
}

static float ini_float(const char *sec, const char *key, float def, const char *ini)
{
    char v[64], d[64];
    snprintf(d, sizeof d, "%g", def);
    GetPrivateProfileStringA(sec, key, d, v, sizeof v, ini);
    return (float)atof(v);
}

static void load_config(void)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    char b[32];
    GetPrivateProfileStringA("Renderer", "Backend", "d3d11", b, sizeof b, ini);
    cfg.backend = _stricmp(b, "classic") != 0;
    GetPrivateProfileStringA("Renderer", "VSync", "game", b, sizeof b, ini);
    cfg.vsync = !_stricmp(b, "on") || !strcmp(b, "1") ? 1 : (!_stricmp(b, "off") || !strcmp(b, "0") ? 0 : -1);
    GetPrivateProfileStringA("Renderer", "Scaling", "aspect", b, sizeof b, ini);
    cfg.scaling = !_stricmp(b, "stretch") ? 1 : (!_stricmp(b, "integer") ? 2 : 0);
    cfg.sharp = GetPrivateProfileIntA("Renderer", "SharpWholeNumberScaling", cfg.sharp, ini);
    cfg.window = GetPrivateProfileIntA("Renderer", "Window", 0, ini) != 0;             /* 3.6 */
    cfg.window_pct = GetPrivateProfileIntA("Renderer", "WindowSize", 85, ini);
    if (cfg.window_pct < 40) cfg.window_pct = 40;
    if (cfg.window_pct > 100) cfg.window_pct = 100;
    cfg.fps_limit = GetPrivateProfileIntA("Renderer", "FrameRateLimit", cfg.fps_limit, ini);
    if (cfg.fps_limit < 0) cfg.fps_limit = 0;
    if (cfg.fps_limit > 0 && cfg.fps_limit < 20) cfg.fps_limit = 20;
    cfg.fps_counter = GetPrivateProfileIntA("Renderer", "FrameRateCounter", cfg.fps_counter, ini);
    cfg.msaa = GetPrivateProfileIntA("Renderer", "AntiAliasing", cfg.msaa, ini);
    cfg.a2c = GetPrivateProfileIntA("Renderer", "AlphaToCoverage", cfg.a2c, ini);
    cfg.hud_protect = GetPrivateProfileIntA("Renderer", "HudProtect", cfg.hud_protect, ini);
    cfg.hud_skip_test = GetPrivateProfileIntA("Debug", "HudSkipTest", 0, ini);
    cfg.post = GetPrivateProfileIntA("World", "Enabled", cfg.post, ini);
    cfg.epoch_look = ini_float("World", "EpochColour", cfg.epoch_look, ini);
    cfg.bloom = ini_float("World", "Bloom", cfg.bloom, ini);
    cfg.haze = ini_float("World", "Haze", cfg.haze, ini);
    cfg.mist = ini_float("World", "Mist", cfg.mist, ini);              /* 3.9.1 */
    {
        char w[32];
        GetPrivateProfileStringA("World", "Weather", "auto", w, sizeof w, ini);
        cfg.weather = !_stricmp(w, "off") || !strcmp(w, "0") ? 0 : !_stricmp(w, "snow") ? 1 : !_stricmp(w, "rain") ? 2 : -1;
    }
    cfg.weather_amount = ini_float("World", "WeatherAmount", cfg.weather_amount, ini);
    cfg.pixel_light = GetPrivateProfileIntA("World", "PixelLighting", cfg.pixel_light, ini);
    cfg.highlights = ini_float("World", "Highlights", cfg.highlights, ini);
    cfg.water = GetPrivateProfileIntA("World", "Water", cfg.water, ini);
    cfg.water_amount = ini_float("World", "Waves", cfg.water_amount, ini);
    cfg.water_reflect = ini_float("World", "Reflections", cfg.water_reflect, ini);
    cfg.water_foam = ini_float("World", "ShoreFoam", cfg.water_foam, ini);
    cfg.fire_light = ini_float("World", "FireLight", cfg.fire_light, ini);
    cfg.heat_shimmer = ini_float("World", "HeatShimmer", cfg.heat_shimmer, ini);
    cfg.soft_particles = GetPrivateProfileIntA("World", "SoftSmoke", cfg.soft_particles, ini);
    cfg.wind = ini_float("World", "Wind", cfg.wind, ini);
    cfg.cloud_shadows = ini_float("World", "CloudShadows", cfg.cloud_shadows, ini);
    cfg.ground_weather = GetPrivateProfileIntA("World", "GroundWeather", cfg.ground_weather, ini);
    cfg.terrain_detail = ini_float("World", "TerrainDetail", cfg.terrain_detail, ini);
    cfg.force32 = GetPrivateProfileIntA("Textures", "Force32Bit", cfg.force32, ini);
    GetPrivateProfileStringA("Text", "Mode", "smooth", b, sizeof b, ini);
    cfg.text_mode = !_stricmp(b, "original") ? 0 : (!_stricmp(b, "cleartype") ? 2 : 1);
    cfg.text_contrast = ini_float("Text", "Contrast", cfg.text_contrast, ini);
    cfg.text_light = GetPrivateProfileIntA("Text", "LightOnDark", cfg.text_light, ini);
    GetPrivateProfileStringA("Text", "FontReplace", "", cfg.font_replace, sizeof cfg.font_replace, ini);
    cfg.debug = GetPrivateProfileIntA("Debug", "TraceCalls", cfg.debug, ini);
    cfg.trace_blits = GetPrivateProfileIntA("Debug", "TraceBlits", 0, ini);
    g_profile = GetPrivateProfileIntA("Debug", "Profile", g_profile, ini);
    g_nodepth = GetPrivateProfileIntA("Debug", "NoDepth", 0, ini);
    cfg.anisotropy = GetPrivateProfileIntA("Textures", "Anisotropy", cfg.anisotropy, ini);
    cfg.trilinear = GetPrivateProfileIntA("Textures", "Trilinear", cfg.trilinear, ini);
    cfg.lod_bias = ini_float("Textures", "LodBias", cfg.lod_bias, ini);
    cfg.sun = ini_float("Lighting", "SunStrength", cfg.sun, ini);
    cfg.ambient = ini_float("Lighting", "AmbientStrength", cfg.ambient, ini);
    cfg.specular = GetPrivateProfileIntA("Lighting", "Specular", cfg.specular, ini);
    cfg.spec_power = ini_float("Lighting", "SpecularPower", cfg.spec_power, ini);
    cfg.shadows = GetPrivateProfileIntA("Shadows", "Enabled", cfg.shadows, ini);
    cfg.shadow_strength = ini_float("Shadows", "Strength", cfg.shadow_strength, ini);
    cfg.shadow_map = GetPrivateProfileIntA("Shadows", "MapSize", cfg.shadow_map, ini);
    cfg.shadow_soft = GetPrivateProfileIntA("Shadows", "Soft", cfg.shadow_soft, ini);
    cfg.blob_alpha = ini_float("Shadows", "BlobShadows", cfg.blob_alpha, ini);
    if (cfg.blob_alpha < 0) cfg.blob_alpha = 0;
    if (cfg.blob_alpha > 1) cfg.blob_alpha = 1;
    GetPrivateProfileStringA("Shadows", "SunDirection", "auto", b, sizeof b, ini);
    if (_stricmp(b, "auto") && sscanf(b, "%f,%f", &cfg.sun_az, &cfg.sun_el) == 2) cfg.sun_fixed = 1;
    cfg.sun_min_el = ini_float("Shadows", "MinSunHeight", cfg.sun_min_el, ini);
    if (cfg.sun_min_el > 89) cfg.sun_min_el = 89;
    cfg.ao = GetPrivateProfileIntA("Lighting", "AmbientOcclusion", cfg.ao, ini);
    cfg.ao_strength = ini_float("Lighting", "AmbientOcclusionStrength", cfg.ao_strength, ini);
    if (cfg.shadow_strength < 0) cfg.shadow_strength = 0;
    if (cfg.shadow_strength > 1) cfg.shadow_strength = 1;
    if (cfg.shadow_map < 512) cfg.shadow_map = 512;
    if (cfg.shadow_map > 8192) cfg.shadow_map = 8192;
    if (cfg.anisotropy > 16) cfg.anisotropy = 16;
    if (cfg.anisotropy < 0) cfg.anisotropy = 0;
}

void eeplus_reload_config(void) { load_config(); ee_log("settings read again"); }   /* debug: a file "eeplus_reload" */

/* ------------------------------------------------------------------ the original plugin */
typedef unsigned int (*pim_type_fn)(void);
typedef void *(*pim_name_fn)(void);
typedef unsigned char (*pim_valid_fn)(void);
typedef void *(*pim_rast_fn)(void);

static HMODULE g_orig;
static int g_renamed;

static void rename_rasterizer(void *obj)
{
    /* GERasterizer keeps its display name in a UString at +0x54 (GERasterizer::GetName);
       the engine matches the registry "Rasterizer Name" against it. */
    typedef void *(__attribute__((thiscall)) *ustr_assign)(void *self, const char *s);
    HMODULE lle = GetModuleHandleA("Low-Level Engine.dll");
    ustr_assign assign = lle ? (ustr_assign)GetProcAddress(lle, "??4UString@@QAEAAV0@PBD@Z") : NULL;
    if (!obj || !assign || g_renamed) return;
    assign((char *)obj + 0x54, g_our_name);
    g_renamed = 1;
    ee_log("rasterizer %p renamed to \"%s\"", obj, g_our_name);
}
static pim_type_fn o_type;
static pim_name_fn o_name;
static pim_valid_fn o_valid;
static pim_rast_fn o_rast;

static int load_original(void)
{
    startup_once();
    /* A private copy of the original TnL plugin in EEPlus\ gives us our own rasterizer object
       (its own globals), so the stock "Direct3D Hardware TnL" entry stays untouched. The game
       only scans its own folder for plugins, so the copy is not listed twice. */
    char src[MAX_PATH], sub[MAX_PATH], path[MAX_PATH];
    static int broken;                       /* its exports are missing: not asked again */
    if (g_orig) return 1;
    if (broken) return 0;
    snprintf(src, sizeof src, "%s\\" ORIGINAL_PLUGIN, g_dir);
    snprintf(sub, sizeof sub, "%s\\" EEP_DIR, g_dir);
    snprintf(path, sizeof path, "%s\\" EEP_DIR "\\" EEP_FILE_PREFIX "tnl_base.dll", g_dir);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        CreateDirectoryA(sub, NULL);
        if (!CopyFileA(src, path, TRUE)) { ee_log("cannot copy %s (error %lu)", src, GetLastError()); return 0; }
    }
    load_config();
    { void ee_install_crash_log(void); ee_install_crash_log(); }
    { void lang_patch(void); lang_patch(); }       /* 3.4: "Age" instead of "Epoch" */
    g_orig = LoadLibraryExA(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_orig) { ee_log("cannot load %s (error %lu)", path, GetLastError()); return 0; }
    if (cfg.backend) {
        /* stage 2: the copy's DirectDraw calls go to our Direct3D 11 implementation */
        if (eeplus_d3d11_available()) { eeplus_d3d11_patch_imports(g_orig); g_d3d11 = 1; }
        else ee_log("Direct3D 11 backend unavailable: using the classic DirectDraw path");
    }
    o_type = (pim_type_fn)GetProcAddress(g_orig, "PIMGetType");
    o_name = (pim_name_fn)GetProcAddress(g_orig, "PIMGetName");
    o_valid = (pim_valid_fn)GetProcAddress(g_orig, "PIMIsValid");
    o_rast = (pim_rast_fn)GetProcAddress(g_orig, "RPIMGetRasterizer");
    if (!o_type || !o_name || !o_valid || !o_rast) {
        ee_log("original plugin exports missing");
        broken = 1;
        g_orig = NULL;                       /* left in memory: its imports may be in use */
        return 0;
    }
    rename_rasterizer(o_rast());
    return 1;
}

/* ------------------------------------------------------------------ rasterizer vtable wrap */
static volatile LONG g_count[NSLOTS];       /* calls per slot since the last report */
static LONG g_total[NSLOTS];
static void *g_table[NSLOTS + 1];           /* [0] = RTTI locator, [1..] = slots */
static void *g_orig_vt[NSLOTS];
static void *g_rast;                        /* the original's rasterizer object */

static unsigned char *make_counting_thunks(void)
{
    /* per slot: inc dword [g_count+4i] ; jmp dword [g_orig_vt+4i]   (ecx and stack untouched) */
    unsigned char *code = VirtualAlloc(NULL, NSLOTS * 12, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!code) return NULL;
    for (int i = 0; i < NSLOTS; i++) {
        unsigned char *p = code + i * 12;
        DWORD cnt = (DWORD)(ULONG_PTR)&g_count[i], tgt = (DWORD)(ULONG_PTR)&g_orig_vt[i];
        p[0] = 0xFF; p[1] = 0x05; memcpy(p + 2, &cnt, 4);
        p[6] = 0xFF; p[7] = 0x25; memcpy(p + 8, &tgt, 4);
    }
    FlushInstructionCache(GetCurrentProcess(), code, NSLOTS * 12);
    return code;
}

static int wrap_rasterizer(void *obj)
{
    void **vt = *(void ***)obj;
    if (vt == &g_table[1]) return 1;                     /* already wrapped */
    unsigned char *thunks = make_counting_thunks();
    if (!thunks) return 0;
    g_table[0] = vt[-1];                                 /* keep RTTI so dynamic_cast still works */
    for (int i = 0; i < NSLOTS; i++) {
        g_orig_vt[i] = vt[i];
        g_table[i + 1] = thunks + i * 12;
    }
    *(void ***)obj = &g_table[1];
    ee_log("rasterizer %p wrapped: %d slots routed through " EEP_SHORT, obj, NSLOTS);
    return 1;
}

static volatile LONG g_scenes;
static DWORD WINAPI profile_thread(void *unused)
{
    (void)unused;
    for (;;) {
        Sleep(15000);
        void **vt = g_rast ? *(void ***)g_rast : NULL;
        LONG sc = InterlockedExchange(&g_scenes, 0);
        ee_log("frames (BeginScene) in 15 s: %ld, rasterizer vtable %s", sc,
               vt == &g_table[1] ? "ours" : "REPLACED by the game");
        char line[1400];
        int n = 0;
        LONG busiest = 0;
        for (int i = 0; i < NSLOTS; i++) {
            LONG c = InterlockedExchange(&g_count[i], 0);
            g_total[i] += c;
            if (c > busiest) busiest = c;
            if (c && n < (int)sizeof line - 24) n += snprintf(line + n, sizeof line - n, " %d:%ld", i, c);
        }
        if (n) ee_log("slot calls (15 s):%s", line);
    }
    return 0;
}

/* ------------------------------------------------------------------ Direct3D 7 device hooks */
typedef HRESULT (WINAPI *tss_fn)(IDirect3DDevice7 *, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
typedef HRESULT (WINAPI *rs_fn)(IDirect3DDevice7 *, D3DRENDERSTATETYPE, DWORD);
typedef HRESULT (WINAPI *light_fn)(IDirect3DDevice7 *, DWORD, D3DLIGHT7 *);
typedef HRESULT (WINAPI *mat_fn)(IDirect3DDevice7 *, D3DMATERIAL7 *);
typedef HRESULT (WINAPI *bs_fn)(IDirect3DDevice7 *);
static bs_fn o_bs;
static HRESULT WINAPI hk_bs(IDirect3DDevice7 *dev) { InterlockedIncrement(&g_scenes); return o_bs(dev); }
typedef HRESULT (WINAPI *cdev_fn)(IDirect3D7 *, REFCLSID, IDirectDrawSurface7 *, IDirect3DDevice7 **);

static tss_fn o_tss;
static rs_fn o_rs;
static light_fn o_light;
static mat_fn o_mat;
static cdev_fn o_cdev;
static LONG g_light_log;

static void patch_ptr(void **slot, void *fn, void **save)
{
    DWORD old;
    if (*slot == fn) return;
    if (save && !*save) *save = *slot;
    VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    *slot = fn;
    VirtualProtect(slot, sizeof(void *), old, &old);
}

static void apply_stage_quality(IDirect3DDevice7 *dev, DWORD stage)
{
    if (cfg.anisotropy > 1) o_tss(dev, stage, D3DTSS_MAXANISOTROPY, (DWORD)cfg.anisotropy);
    if (cfg.lod_bias != 0.0f) {
        DWORD bits;
        memcpy(&bits, &cfg.lod_bias, 4);
        o_tss(dev, stage, D3DTSS_MIPMAPLODBIAS, bits);
    }
}

static HRESULT WINAPI hk_tss(IDirect3DDevice7 *dev, DWORD stage, D3DTEXTURESTAGESTATETYPE t, DWORD v)
{
    if (cfg.anisotropy > 1) {
        if (t == D3DTSS_MINFILTER && v == D3DTFN_LINEAR) v = D3DTFN_ANISOTROPIC;
        else if (t == D3DTSS_MAGFILTER && v == D3DTFG_LINEAR) v = D3DTFG_ANISOTROPIC;
    }
    if (cfg.trilinear && t == D3DTSS_MIPFILTER && v == D3DTFP_POINT) v = D3DTFP_LINEAR;
    HRESULT hr = o_tss(dev, stage, t, v);
    if (t == D3DTSS_MINFILTER) apply_stage_quality(dev, stage);
    return hr;
}

static HRESULT WINAPI hk_rs(IDirect3DDevice7 *dev, D3DRENDERSTATETYPE s, DWORD v)
{
    if (s == D3DRENDERSTATE_AMBIENT && cfg.ambient != 1.0f) {
        DWORD a = v & 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8) {
            float c = (float)((v >> sh) & 0xff) * cfg.ambient;
            a |= (DWORD)(c > 255.f ? 255 : (c < 0.f ? 0 : (int)c)) << sh;
        }
        v = a;
    }
    if (s == D3DRENDERSTATE_SPECULARENABLE && cfg.specular) v = TRUE;
    return o_rs(dev, s, v);
}

static HRESULT WINAPI hk_light(IDirect3DDevice7 *dev, DWORD idx, D3DLIGHT7 *l)
{
    if (l && InterlockedIncrement(&g_light_log) <= 6)
        ee_log("SetLight %lu type %d diffuse %.2f %.2f %.2f ambient %.2f %.2f %.2f dir %.2f %.2f %.2f",
             idx, l->dltType, l->dcvDiffuse.r, l->dcvDiffuse.g, l->dcvDiffuse.b,
             l->dcvAmbient.r, l->dcvAmbient.g, l->dcvAmbient.b,
             l->dvDirection.x, l->dvDirection.y, l->dvDirection.z);
    if (l && l->dltType == D3DLIGHT_DIRECTIONAL && (cfg.sun != 1.0f || cfg.specular)) {
        D3DLIGHT7 m = *l;
        m.dcvDiffuse.r *= cfg.sun; m.dcvDiffuse.g *= cfg.sun; m.dcvDiffuse.b *= cfg.sun;
        if (cfg.specular) {
            m.dcvSpecular.r = m.dcvDiffuse.r * 0.6f;
            m.dcvSpecular.g = m.dcvDiffuse.g * 0.6f;
            m.dcvSpecular.b = m.dcvDiffuse.b * 0.6f;
        }
        return o_light(dev, idx, &m);
    }
    return o_light(dev, idx, l);
}

static HRESULT WINAPI hk_mat(IDirect3DDevice7 *dev, D3DMATERIAL7 *m)
{
    if (m && cfg.specular) {
        D3DMATERIAL7 c = *m;
        if (c.dcvSpecular.r + c.dcvSpecular.g + c.dcvSpecular.b < 0.01f) {
            c.dcvSpecular.r = c.dcvSpecular.g = c.dcvSpecular.b = 0.35f;
            c.dvPower = cfg.spec_power;
        }
        return o_mat(dev, &c);
    }
    return o_mat(dev, m);
}

static void hook_device(IDirect3DDevice7 *dev)
{
    IDirect3DDevice7Vtbl *vt = (IDirect3DDevice7Vtbl *)dev->lpVtbl;
    patch_ptr((void **)&vt->SetTextureStageState, (void *)hk_tss, (void **)&o_tss);
    patch_ptr((void **)&vt->SetRenderState, (void *)hk_rs, (void **)&o_rs);
    patch_ptr((void **)&vt->SetLight, (void *)hk_light, (void **)&o_light);
    patch_ptr((void **)&vt->SetMaterial, (void *)hk_mat, (void **)&o_mat);
    patch_ptr((void **)&vt->BeginScene, (void *)hk_bs, (void **)&o_bs);
    if (cfg.specular) o_rs(dev, D3DRENDERSTATE_SPECULARENABLE, TRUE);
    for (DWORD s = 0; s < 2; s++) apply_stage_quality(dev, s);
    D3DDEVICEDESC7 caps;
    memset(&caps, 0, sizeof caps);
    if (SUCCEEDED(dev->lpVtbl->GetCaps(dev, &caps)))
        ee_log("device %p hooked: max anisotropy %lu, filter caps 0x%lx", dev, caps.dwMaxAnisotropy,
             caps.dpcTriCaps.dwTextureFilterCaps);
}

static HRESULT WINAPI hk_cdev(IDirect3D7 *d3d, REFCLSID cls, IDirectDrawSurface7 *rt, IDirect3DDevice7 **out)
{
    HRESULT hr = o_cdev(d3d, cls, rt, out);
    if (SUCCEEDED(hr) && out && *out) hook_device(*out);
    return hr;
}

static void install_d3d_hooks(void)
{
    /* The COM vtables are shared by every object of the same class, so a throw-away
       IDirect3D7 is enough to hook CreateDevice for the devices the rasterizer will create. */
    typedef HRESULT (WINAPI *ddce_fn)(GUID *, void **, REFIID, IUnknown *);
    HMODULE dd = LoadLibraryA("ddraw.dll");
    ddce_fn create = dd ? (ddce_fn)GetProcAddress(dd, "DirectDrawCreateEx") : NULL;
    IDirectDraw7 *ddraw = NULL;
    IDirect3D7 *d3d = NULL;
    if (!create || FAILED(create(NULL, (void **)&ddraw, &IID_IDirectDraw7, NULL)) || !ddraw) {
        ee_log("DirectDrawCreateEx failed: device hooks not installed");
        return;
    }
    if (SUCCEEDED(ddraw->lpVtbl->QueryInterface(ddraw, &IID_IDirect3D7, (void **)&d3d)) && d3d) {
        patch_ptr((void **)&((IDirect3D7Vtbl *)d3d->lpVtbl)->CreateDevice, (void *)hk_cdev, (void **)&o_cdev);
        ee_log("Direct3D 7 CreateDevice hooked");
        d3d->lpVtbl->Release(d3d);
    }
    ddraw->lpVtbl->Release(ddraw);
}

/* ------------------------------------------------------------------ start-up (EE+ 3.0) */
/* Runs at the game's first call into the plugin, while it is still starting up (before it loads
   its interface data and opens its screen):
   - the renderer's name: the registry may still hold OLD_NAME. This start
     keeps answering to that name (the engine has already read it); the registry gets the new name
     for the next start.
   - the launcher: when "Empire Earth.exe" was started directly (GOG Galaxy, the game's own shortcut)
     and not by the launcher, the launcher opens first, waits for Play (the game then goes on with
     the new settings) or Exit (the game closes). [Launcher] OpenWithGame=0 turns this off. */
/* 3.1: the menus' screen size. The game switches to 1024x768 for its menus (the installer patches
   the exe file to 2560x1440); here the eight hard-coded sizes are set in memory to the game's own
   resolution (Game Window Width / Height, chosen in the launcher), so the menus match every screen
   size, also when the launcher changed it a moment ago. */
/* 3.5: the game's registry key. Each edition's program names its own (NeoEE's; Steam's The Art of Conquest has Mad
   Doc's), so it is read out of the program file, never guessed from the folder. */
static const char *ee_key_in(const char *exe, int aoc)
{
    /* Steam's The Art of Conquest also names Empire Earth's key, to find Empire Earth: its own comes first.
       Kept without their first letter: a program that holds this code (the tests) must not find these in itself. */
    static const char *const ee[] = { "oftware\\Neo\\Empire Earth", "oftware\\SSSI\\Empire Earth", NULL };
    static const char *const add_on[] = { "oftware\\Neo\\Art of Conquest", "oftware\\Mad Doc Software\\EE-AOC",
                                          "oftware\\SSSI\\Art of Conquest", NULL };
    static char found[64];
    const char *const *known = aoc ? add_on : ee;
    int hit = 0;
    FILE *f = fopen(exe, "rb");
    if (!f) return NULL;
    long n = !fseek(f, 0, SEEK_END) ? ftell(f) : 0;
    char *b = n > 0 && n < (32 << 20) && !fseek(f, 0, SEEK_SET) ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    for (; b && *known && !hit; known++) {
        size_t l = strlen(*known) + 1;                     /* with its end: not the start of a longer key */
        for (const char *p = b; (size_t)(b + n - p) > l && (p = memchr(p, 'S', (size_t)(b + n - p) - l)) != NULL; p++)
            if (!memcmp(p + 1, *known, l)) { snprintf(found, sizeof found, "S%s", *known); hit = 1; break; }
    }
    free(b);
    return hit ? found : NULL;
}
/* the key of one program; one that names no known one gets the name used until now */
static void ee_key_of(const char *program, char *key, size_t n)
{
    char exe[MAX_PATH], *slash;
    snprintf(exe, sizeof exe, "%s", program);
    slash = strrchr(exe, '\\');
    int aoc = slash && !_stricmp(slash + 1, "EE-AOC.exe");
    const char *found = ee_key_in(exe, aoc);
    if (found) { snprintf(key, n, "%s", found); return; }
    int neo = 0;
    if (aoc) {
        strcpy(slash + 1, "neoee.dll");
        neo = GetFileAttributesA(exe) != INVALID_FILE_ATTRIBUTES;
    }
    snprintf(key, n, "S%s", !aoc ? "oftware\\SSSI\\Empire Earth" : neo ? "oftware\\Neo\\Art of Conquest" : "oftware\\SSSI\\Art of Conquest");
}
const char *ee_regkey(void)
{
    static char key[64];
    if (key[0]) return key;
    char exe[MAX_PATH] = "";
    GetModuleFileNameA(NULL, exe, sizeof exe);
    ee_key_of(exe, key, sizeof key);
    const char *leaf = strrchr(exe, '\\');
    ee_log("game: %s%s (HKCU\\%s)", strstr(key, "\\Neo\\") ? "NeoEE" : EEP_EDITIONS, leaf && !_stricmp(leaf + 1, "EE-AOC.exe") ? ", The Art of Conquest" : "", key);
    return key;
}

/* where each pushed value is, in at[]; 0: not the expected code, nothing is to be changed */
static int menu_sites(const DWORD *sites, int count, BYTE **at)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    for (int i = 0; i < count; i++) {
        at[i] = nt->OptionalHeader.ImageBase == 0x400000 && nt->OptionalHeader.SizeOfImage > 0x662000 ? (BYTE *)sites[i] : NULL;
        if (!at[i] || at[i][-1] != 0x68) { ee_log("menu screen size: not this game build, left as it is"); return 0; }
        DWORD v = *(DWORD *)at[i];
        int height = !(i & 1);                     /* the pairs push the height first, then the width */
        if (height ? (v < 600 || v > 4320) : (v < 800 || v > 7680)) { ee_log("menu screen size: unexpected values, left as it is"); return 0; }
    }
    return 1;
}

/* the height and width of each pair, written in one go; 0: the code could not be made writable */
static int menu_write(BYTE **at, int count, DWORD w, DWORD h)
{
    BYTE *low = NULL;
    const BYTE *high = NULL;
    for (int i = 0; i < count; i++) {
        if (!low || at[i] - 1 < low) low = at[i] - 1;
        if (at[i] + 4 > high) high = at[i] + 4;
    }
    DWORD old;
    if (!VirtualProtect(low, (SIZE_T)(high - low), PAGE_EXECUTE_READWRITE, &old)) return 0;
    for (int i = 0; i < count; i++) *(DWORD *)at[i] = (i & 1) ? w : h;
    VirtualProtect(low, (SIZE_T)(high - low), old, &old);
    FlushInstructionCache(GetCurrentProcess(), low, (SIZE_T)(high - low));
    return 1;
}

static void patch_menu_mode(void)
{
    /* the push immediates, height and width of each pair (addresses: the same in the GOG and the NeoEE exe). The Art
       of Conquest's Scenario Editor pushes 1024x768 too: that is not the menus' size, editor.c changes it */
    static const DWORD empire[] = { 0x538b38, 0x538b3d, 0x65f2f9, 0x65f304, 0x65fac9, 0x65face, 0x661358, 0x66135d };
    static const DWORD conquest[] = { 0x543c90, 0x543c95, 0x6768e3, 0x6768ee, 0x6770bd, 0x6770c2, 0x6789a2, 0x6789a7 };
    const DWORD *sites = ON_AOC ? conquest : empire;
    const int count = 8;
    DWORD w = 0, h = 0, n = sizeof w;
    HKEY k;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, ee_regkey(), 0, KEY_READ, &k)) return;
    RegQueryValueExA(k, "Game Window Width", NULL, NULL, (BYTE *)&w, &n);
    n = sizeof h;
    RegQueryValueExA(k, "Game Window Height", NULL, NULL, (BYTE *)&h, &n);
    RegCloseKey(k);
    if (w < 1024 || h < 768 || w > 7680 || h > 4320) return;
    char own[MAX_PATH];             /* The Art of Conquest without EE+'s menus keeps its own 4:3 ones */
    snprintf(own, sizeof own, "%s\\Data\\db\\dbuiback.dat", g_dir);
    if (ON_AOC && GetFileAttributesA(own) == INVALID_FILE_ATTRIBUTES) return;
    BYTE *at[12];
    if (!menu_sites(sites, count, at)) return;
    if (!menu_write(at, count, w, h)) return;
    ee_log("menu screen size %lux%lu", w, h);
}

/* 3.6: how the last game ended, for the launcher's problem report. EEPlus-backup\session.txt is written when the
   game starts ("running") and removed when it closes normally; a crash adds "crashed", the freeze check
   "no pictures". A file left over means the last game did not close normally (a crash, or ended in Task Manager). */
static void session_path(char *p, size_t n) { snprintf(p, n, "%s\\" EEP_BACKUP_DIR "\\session.txt", g_dir); }
void ee_session_note(const char *what)
{
    char p[MAX_PATH];
    session_path(p, sizeof p);
    FILE *f = fopen(p, what ? "a" : "w");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    if (what) fprintf(f, "%s %04d-%02d-%02d %02d:%02d:%02d\n", what, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    else fprintf(f, "running %lu %04d-%02d-%02d %02d:%02d:%02d\n", GetCurrentProcessId(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    fclose(f);
}
static void session_end(void)
{
    char p[MAX_PATH];
    session_path(p, sizeof p);
    DeleteFileA(p);
}

static void run_launcher(void);
static void startup_once(void)
{
    static int done;
    if (done) return;
    done = 1;
    run_launcher();                                 /* it may change the HUD files, hotkeys and settings read below */
    vanilla_early();
    editor_early();
    net_early();   /* 3.5: before the game makes its data-check number */
    net_watch_mode();   /* 3.7: single player, host or join */
    modes_init();   /* 3.9.8: game modes */
    music_fix();    /* 3.13.0: no crash after Load or Restart with the music on */
    ee_session_note(NULL);                          /* 3.6: the game is running (see session_end) */
    discord_start();   /* 3.9.7 */
    patch_menu_mode();
}

static void run_launcher(void)
{
    HKEY k;
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, ee_regkey(), 0, KEY_READ | KEY_WRITE, &k)) {
        char v[64] = "";
        DWORD n = sizeof v - 1, t = 0;
        if (!RegQueryValueExA(k, "Rasterizer Name", NULL, &t, (BYTE *)v, &n) && t == REG_SZ && !strcmp(v, OLD_NAME)) {
            g_our_name = OLD_NAME;
            RegSetValueExA(k, "Rasterizer Name", 0, REG_SZ, (const BYTE *)OUR_NAME, (DWORD)sizeof OUR_NAME);
        }
        RegCloseKey(k);
    }
    char ini[MAX_PATH], exe[MAX_PATH], env[8];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    snprintf(exe, sizeof exe, "%s\\" LAUNCHER, g_dir);
    if (GetEnvironmentVariableA(EEP_LAUNCHED_ENV, env, sizeof env)) return;      /* the launcher started us */
    if (!GetPrivateProfileIntA("Launcher", "OpenWithGame", 1, ini)) return;
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES) return;
    char cmd[MAX_PATH + 32];
    snprintf(cmd, sizeof cmd, "\"%s\" --from-game %lu", exe, GetCurrentProcessId());
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) return;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    ee_log("launcher closed (%lu)", code);
    if (code == 2) TerminateProcess(GetCurrentProcess(), 0);      /* Exit in the launcher: no game */
    if (code == 3) {                                               /* 3.1: a new screen size: the launcher starts us again */
        ee_log("launcher: new screen size, the game starts again");
        TerminateProcess(GetCurrentProcess(), 0);
    }
}

/* ------------------------------------------------------------------ the four plugin exports */
static unsigned char g_name[256];           /* engine UString, built by the engine's own ctor */
static int g_name_ok;

__declspec(dllexport) unsigned int PIMGetType(void)
{
    startup_once();
    return RAST_TYPE;
}

__declspec(dllexport) void *PIMGetName(void)
{
    startup_once();
    if (!g_name_ok) {
        typedef void *(__attribute__((thiscall)) *ustr_ctor)(void *self, const char *s);
        HMODULE lle = GetModuleHandleA("Low-Level Engine.dll");
        ustr_ctor ctor = lle ? (ustr_ctor)GetProcAddress(lle, "??0UString@@QAE@PBD@Z") : NULL;
        if (!ctor) { ee_log("UString constructor not found"); return NULL; }
        ctor(g_name, g_our_name);
        g_name_ok = 1;
    }
    return g_name;
}

__declspec(dllexport) unsigned char PIMIsValid(void)
{
    if (!load_original()) return 0;
    unsigned char ok = o_valid();
    ee_log("PIMIsValid -> %d", ok);
    return ok;
}

__declspec(dllexport) void *RPIMGetRasterizer(void)
{
    static int once;
    if (!load_original()) return NULL;
    void *r = o_rast();
    if (r && !once) {
        once = 1;
        g_rast = r;
        ee_log(EEP_RENDERER_NAME " 3.0: %s backend, anisotropy %d, trilinear %d, lod bias %.2f, sun %.2f, ambient %.2f, specular %d",
             g_d3d11 ? "Direct3D 11" : "classic DirectDraw", cfg.anisotropy, cfg.trilinear, cfg.lod_bias, cfg.sun,
             cfg.ambient, cfg.specular);
        if (g_d3d11)
            ee_log("anti-aliasing %dx requested, alpha to coverage %d", cfg.msaa, cfg.a2c);
        if (g_d3d11)
            ee_log("shadows %s (strength %.2f, map %d, soft %d, blobs %.2f, sun %s), ambient occlusion %s (%.2f)",
                   cfg.shadows ? "on" : "off", cfg.shadow_strength, cfg.shadow_map, cfg.shadow_soft, cfg.blob_alpha,
                   cfg.sun_fixed ? "fixed" : "game", cfg.ao ? "on" : "off", cfg.ao_strength);
        wrap_rasterizer(r);
        if (!g_d3d11) install_d3d_hooks();           /* stage 1 quality hooks on the real Direct3D 7 */
        if (g_profile) CreateThread(NULL, 0, profile_thread, NULL, 0, NULL);
    }
    return r;
}


/* ------------------------------------------------------------------ crash report */
/* A crash writes the faulting module + offset, the registers and the module return addresses
   found on the stack into eeplus_renderer.log, so a crash on any PC can be traced to its code. */
void ee_addr_name(DWORD a, char *out, size_t n)
{
    HMODULE m = NULL;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(UINT_PTR)a, &m) && m) {
        GetModuleFileNameA(m, path, sizeof path);
        const char *b = strrchr(path, '\\');
        snprintf(out, n, "%s+%lx", b ? b + 1 : path, (unsigned long)(a - (DWORD)(UINT_PTR)m));
    } else snprintf(out, n, "%08lx", (unsigned long)a);
}
int ee_is_code(DWORD a)
{
    MEMORY_BASIC_INFORMATION mi;
    if (a < 0x10000 || !VirtualQuery((LPCVOID)(UINT_PTR)a, &mi, sizeof mi)) return 0;
    return mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) &&
           mi.Type == MEM_IMAGE;
}
/* can n bytes be read there? from, to (may be NULL): the whole piece of memory around them that can */
int ee_memory(const void *p, size_t n, const BYTE **from, const BYTE **to)
{
    MEMORY_BASIC_INFORMATION mi;
    if (!p || (UINT_PTR)p + n < (UINT_PTR)p || !VirtualQuery(p, &mi, sizeof mi)) return 0;
    if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    if (from) *from = mi.BaseAddress;
    if (to) *to = (const BYTE *)mi.BaseAddress + mi.RegionSize;
    return (const BYTE *)p + n <= (const BYTE *)mi.BaseAddress + mi.RegionSize;
}
static void crash_report(EXCEPTION_POINTERS *e, const char *kind)
{
    EXCEPTION_RECORD *x = e->ExceptionRecord;
    CONTEXT *c = e->ContextRecord;
    char at[160];
    ee_addr_name((DWORD)(UINT_PTR)x->ExceptionAddress, at, sizeof at);
    ee_log("%s: exception %08lx at %s, thread %lu", kind, x->ExceptionCode, at, GetCurrentThreadId());
    if (x->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && x->NumberParameters >= 2)
        ee_log("  %s of address %08lx", x->ExceptionInformation[0] == 0 ? "read" : x->ExceptionInformation[0] == 1 ? "write" : "execute",
               (unsigned long)x->ExceptionInformation[1]);
#ifdef _M_IX86
    ee_log("  eax %08lx ebx %08lx ecx %08lx edx %08lx esi %08lx edi %08lx ebp %08lx esp %08lx", c->Eax, c->Ebx, c->Ecx, c->Edx,
           c->Esi, c->Edi, c->Ebp, c->Esp);
    DWORD *sp = (DWORD *)(UINT_PTR)c->Esp;
    int found = 0;
    for (int i = 0; i < 4096 && found < 16; i++) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(sp + i, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & PAGE_GUARD)) break;
        DWORD v = sp[i];
        if (ee_is_code(v)) { ee_addr_name(v, at, sizeof at); ee_log("  stack +%03x: %s", i * 4, at); found++; }
    }
#else
    (void)c;
#endif
}
static LONG WINAPI unhandled_filter(EXCEPTION_POINTERS *e)
{
    crash_report(e, "CRASH");
    ee_session_note("crashed");
    return EXCEPTION_CONTINUE_SEARCH;
}
static LONG WINAPI first_chance(EXCEPTION_POINTERS *e)
{
    /* access violations only, and only the first few: the game may handle some itself */
    static LONG n;
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if ((code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
         code == EXCEPTION_STACK_OVERFLOW) && InterlockedIncrement(&n) <= 4)
        crash_report(e, "exception (the game may still handle it)");
    return EXCEPTION_CONTINUE_SEARCH;
}
void ee_install_crash_log(void)
{
    static int done;
    if (done++) return;
    AddVectoredExceptionHandler(0, first_chance);
    SetUnhandledExceptionFilter(unhandled_filter);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    if (reason == DLL_PROCESS_DETACH && r) session_end();     /* the game closes normally (ExitProcess) */
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        char *s = strrchr(g_dir, '\\');
        if (s) *s = 0;
    }
    return TRUE;
}
