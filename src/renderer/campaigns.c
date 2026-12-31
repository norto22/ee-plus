/* campaigns.c - the campaigns of Empire Earth and The Art of Conquest: their words, files and paintings (campaigns.h). */
#define COBJMACROS
#define INITGUID
#include "campaigns.h"
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>

static const Known EMPIRE_EARTH[] = { { 398, 8609, NULL, "EETheGreeks.ssa" }, { 399, 8610, NULL, "EETheBritish.ssa" },
                                      { 400, 8611, NULL, "EETheGermans.ssa" }, { 401, 8612, NULL, "EETheFuture.ssa" } };
static const Known CONQUEST[] = { { 398, 8609, NULL, "AOCRoman.ssa" }, { 399, 8610, NULL, "AOCPacific.ssa" }, { 400, 8611, NULL, "AOCAsian.ssa" },
                                  { SP_LEARNING, 0, L"Learning scenarios", "EELearningCampaign.ssa" },
                                  { 0, 0, L"Ancient Greece", "EETheGreeks.ssa" }, { 0, 0, L"England", "EETheBritish.ssa" },
                                  { 0, 0, L"Germany", "EETheGermans.ssa" }, { 0, 0, L"Russia", "EETheFuture.ssa" } };
Card camp_card[MOST];
const Known *camp_known;
int camp_n;

static void in_folder(const char *name, char *out, int cap) { snprintf(out, (size_t)cap, "%s\\Data\\Campaigns\\%s", g_dir, name); }
static void lang_words(int id, wchar_t *out, int cap)
{
    HMODULE lang = GetModuleHandleA("Language.dll");
    out[0] = 0;
    if (lang) LoadStringW(lang, (UINT)id, out, cap);
}
static int read_file(const char *name, Campaign *out)
{
    char path[MAX_PATH];
    in_folder(name, path, sizeof path);
    int ok = campaign_read(path, out);
    if (!ok) ee_log("campaigns: %s cannot be read", name);
    return ok;
}
/* a JPEG in memory as PIC_W x PIC_H pixels, by Windows' own picture reader */
static int decode(BYTE *jpg, DWORD n, DWORD *px)
{
    IWICImagingFactory *make = NULL;
    IWICStream *in = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICBitmapScaler *small = NULL;
    IWICFormatConverter *conv = NULL;
    HRESULT own = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HRESULT r = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&make);
    if (SUCCEEDED(r)) r = IWICImagingFactory_CreateStream(make, &in);
    if (SUCCEEDED(r)) r = IWICStream_InitializeFromMemory(in, jpg, n);
    if (SUCCEEDED(r)) r = IWICImagingFactory_CreateDecoderFromStream(make, (IStream *)in, NULL, WICDecodeMetadataCacheOnLoad, &dec);
    if (SUCCEEDED(r)) r = IWICBitmapDecoder_GetFrame(dec, 0, &frame);
    if (SUCCEEDED(r)) r = IWICImagingFactory_CreateBitmapScaler(make, &small);
    if (SUCCEEDED(r)) r = IWICBitmapScaler_Initialize(small, (IWICBitmapSource *)frame, PIC_W, PIC_H, WICBitmapInterpolationModeFant);
    if (SUCCEEDED(r)) r = IWICImagingFactory_CreateFormatConverter(make, &conv);
    if (SUCCEEDED(r)) r = IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)small, &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(r)) r = IWICFormatConverter_CopyPixels(conv, NULL, PIC_W * 4, PIC_W * PIC_H * 4, (BYTE *)px);
    IUnknown *all[] = { (IUnknown *)conv, (IUnknown *)small, (IUnknown *)frame, (IUnknown *)dec, (IUnknown *)in, (IUnknown *)make };
    for (int i = 0; i < 6; i++) if (all[i]) IUnknown_Release(all[i]);
    if (SUCCEEDED(own)) CoUninitialize();
    return SUCCEEDED(r);
}
static int read_painting(const char *name, const Campaign *c, DWORD *px)
{
    char path[MAX_PATH];
    DWORD n = 0;
    in_folder(name, path, sizeof path);
    BYTE *jpg = campaign_painting(path, c, &n);
    int ok = jpg && decode(jpg, n, px);
    free(jpg);
    return ok;
}
static int is_conquest(void)
{
    char exe[MAX_PATH];
    const char *name = GetModuleFileNameA(NULL, exe, sizeof exe) ? strrchr(exe, '\\') : NULL;
    return name && !_stricmp(name + 1, "EE-AOC.exe");
}
static int file_there(const char *name)
{
    char path[MAX_PATH];
    in_folder(name, path, sizeof path);
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}
static const CampGame real = { lang_words, read_file, read_painting, is_conquest, file_there };
const CampGame *camp_game = &real;

static void read_words(Card *c, const Known *k)
{
    wchar_t t[1000] = L"";
    if (k->words) camp_game->words(k->words, t, 1000);       /* "Campaign I: Ancient Greece\nThe civilization of ..." */
    wchar_t *rest = wcschr(t, L'\n'), *name = wcschr(t, L':');
    if (rest) *rest++ = 0;
    name = name && (!rest || name < rest) ? name + 1 + wcsspn(name + 1, L" ") : t;
    _snwprintf(c->name, 63, L"%ls", *name ? name : k->name ? k->name : L"Campaign");
    _snwprintf(c->words, 899, L"%ls", rest ? rest : L"");
}
void camp_read(void)
{
    if (camp_known) return;
    camp_known = camp_game->conquest() ? CONQUEST : EMPIRE_EARTH;
    camp_n = camp_known == EMPIRE_EARTH || !camp_game->there("EETheGreeks.ssa") ? 4 : MOST;
    for (int i = 0; i < camp_n; i++) {
        read_words(&camp_card[i], &camp_known[i]);
        camp_card[i].readable = camp_game->file(camp_known[i].file, &camp_card[i].file);
    }
}
const DWORD *camp_painting(int i)
{
    Card *c = &camp_card[i];
    if (!c->painted) {
        c->px = c->readable ? malloc(PIC_W * PIC_H * 4) : NULL;
        c->painted = c->px && camp_game->painting(camp_known[i].file, &c->file, c->px) ? 1 : -1;
    }
    return c->painted > 0 ? c->px : NULL;
}
