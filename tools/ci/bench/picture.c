/* What two jobs of the drawing code cost, on a real Direct3D 11 device (dd_main.c is included as it is: DD_MAIN names
   3.10.0's or this one's). Prints the milliseconds the game's thread spends on one:
   picture.exe cursor     putting the picture under the cursor back, while the card still has work to do
   picture.exe minimap    one change of the minimap, both of its textures (128 and 64)
   picture.exe draws      a thousand small lit objects with two textures in turn */
#include DD_MAIN
#include <stdio.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
#define N 200

static IDirectDrawSurface7 *surface(IDirectDraw7 *dd, DWORD caps, int size)
{
    DDSURFACEDESC2 d;
    IDirectDrawSurface7 *s = NULL;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | (size ? DDSD_WIDTH | DDSD_HEIGHT : 0) | (caps & DDSCAPS_FLIP ? DDSD_BACKBUFFERCOUNT : 0);
    d.dwBackBufferCount = 1; d.dwWidth = d.dwHeight = (DWORD)size;
    d.ddsCaps.dwCaps = caps;
    IDirectDraw7_CreateSurface(dd, &d, &s, NULL);
    return s;
}

static double cursor(IDirectDraw7 *dd, IDirectDrawSurface7 *back)
{
    IDirectDrawSurface7 *kept = surface(dd, DDSCAPS_OFFSCREENPLAIN, 64), *big = surface(dd, DDSCAPS_OFFSCREENPLAIN, 512);
    RECT at = { 10, 10, 74, 74 };
    double spent = 0;
    for (int i = 0; i < N; i++) {
        for (int k = 0; k < 40; k++) IDirectDrawSurface7_Blt(back, NULL, big, NULL, 0, NULL);    /* the picture so far */
        IDirectDrawSurface7_Blt(kept, NULL, back, &at, 0, NULL);
        double t = ee_now();
        IDirectDrawSurface7_Blt(back, &at, kept, NULL, 0, NULL);
        spent += ee_now() - t;
        IDirectDrawSurface7_Flip(back, NULL, 0);
    }
    return spent / N;
}

static double minimap(IDirectDraw7 *dd)
{
    Surf *s[2] = { surf_from(surface(dd, DDSCAPS_TEXTURE, 128)), surf_from(surface(dd, DDSCAPS_TEXTURE, 64)) };
    unsigned r = 7;
    double spent = 0;
    for (int i = 0; i < N; i++)
        for (int k = 0; k < 2; k++) {
            for (int p = 0; p < s[k]->h * s[k]->pitch; p++) { r = r * 1103515245u + 12345u; s[k]->mem[p] = (BYTE)(r >> 16); }
            s[k]->minimap = 1; s[k]->dirty = 1; s[k]->mm_t = -1000;
            double t = ee_now();
            surf_upload(s[k]);
            spent += ee_now() - t;
            if (!s[k]->minimap || s[k]->tex_w != 512) { printf("the minimap was not made larger\n"); return -1; }
        }
    return spent / N;
}

typedef struct { float x, y, z, nx, ny, nz, u, v; } Vert;
static double draws(IDirectDraw7 *dd, IDirectDrawSurface7 *front)
{
    IDirectDrawSurface7 *z = surface(dd, DDSCAPS_ZBUFFER, 0), *tex[2] = { surface(dd, DDSCAPS_TEXTURE, 64), surface(dd, DDSCAPS_TEXTURE, 64) };
    IDirect3D7 *d3 = NULL;
    IDirect3DDevice7 *dev = NULL;
    IDirectDrawSurface7_AddAttachedSurface(front, z);
    IDirectDraw7_QueryInterface(dd, &IID_IDirect3D7, (void **)&d3);
    IDirect3D7_CreateDevice(d3, &IID_IDirect3DHALDevice, front, &dev);
    if (!dev) return -1;
    D3DMATRIX m = { ._11 = 1, ._22 = 1, ._33 = 1, ._44 = 1 };
    D3DVIEWPORT7 vp = { 0, 0, 1024, 768, 0, 1 };
    IDirect3DDevice7_SetViewport(dev, &vp);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_VIEW, &m);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_PROJECTION, &m);
    static const Vert v[3] = { { 0, 0, .5f, 0, 0, -1, 0, 0 }, { .01f, 0, .5f, 0, 0, -1, 1, 0 }, { 0, .01f, .5f, 0, 0, -1, 0, 1 } };
    double spent = 0;
    for (int i = 0; i < 40; i++) {
        IDirect3DDevice7_Clear(dev, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1, 0);
        IDirect3DDevice7_BeginScene(dev);
        double t = ee_now();
        for (int k = 0; k < 1000; k++) {
            m._41 = (float)(k % 100) / 100;
            IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_WORLD, &m);
            IDirect3DDevice7_SetTexture(dev, 0, tex[k / 4 & 1]);
            IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1, (void *)v, 3, 0);
        }
        if (i >= 10) spent += ee_now() - t;                /* the first pictures make the textures and buffers */
        IDirect3DDevice7_EndScene(dev);
        IDirectDrawSurface7_Flip(front, NULL, 0);
    }
    return spent / 30;
}

int main(int argc, char **argv)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    cfg.shadows = cfg.ao = cfg.msaa = 0;
    WNDCLASSA c = { .lpfnWndProc = DefWindowProcA, .hInstance = GetModuleHandleA(NULL), .lpszClassName = "bench" };
    RegisterClassA(&c);
    HWND w = CreateWindowA("bench", "bench", WS_POPUP, 0, 0, 1024, 768, NULL, NULL, c.hInstance, NULL);
    IDirectDraw7 *dd = NULL;
    double ms = -1;
    if (argc == 2 && w && my_DirectDrawCreateEx(NULL, (void **)&dd, &IID_IDirectDraw7, NULL) == DD_OK) {
        IDirectDraw7_SetCooperativeLevel(dd, w, DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE);
        IDirectDraw7_SetDisplayMode(dd, 1024, 768, 32, 0, 0);
        IDirectDrawSurface7 *front = surface(dd, DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE, 0), *back = NULL;
        DDSCAPS2 caps = { .dwCaps = DDSCAPS_BACKBUFFER };
        IDirectDrawSurface7_GetAttachedSurface(front, &caps, &back);
        printf("(%s)\n", G.adapter);
        ms = !back ? -1 : argv[1][0] == 'c' ? cursor(dd, back) : argv[1][0] == 'm' ? minimap(dd) : draws(dd, front);
    }
    printf("%.4f\n", ms);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), ms < 0);
    return 1;
}
