/* device.h - the Direct3D 7 device of d3d_device.c, for the files that look into it: trace.c and hud.c */
#ifndef EEPLUS_DEVICE_H
#define EEPLUS_DEVICE_H
#include "d3d11_backend.h"

#define MAX_LIGHTS 64
#define MAX_SB 256

typedef struct {
    int used;
    BYTE rs_mask[256], tss_mask[8][32], tr_mask[24], tex_mask[8];
    int vp_set, mat_set;
    DWORD rs[256], tss[8][32];
    D3DMATRIX tr[24];
    Surf *tex[8];
    D3DVIEWPORT7 vp;
    D3DMATERIAL7 mat;
} SBlock;

struct Dev {
    IDirect3DDevice7Vtbl *lpVtbl;
    LONG ref;
    DDraw *dd;
    Surf *rt;
    DWORD rs[256];
    DWORD tss[8][32];
    D3DMATRIX tr[24];         /* 0 world, 1 view, 2 projection, 16.. texture 0..7 (index = 16 + stage) */
    D3DVIEWPORT7 vp;
    D3DMATERIAL7 mat;
    D3DLIGHT7 light[MAX_LIGHTS];
    BYTE light_on[MAX_LIGHTS], light_set[MAX_LIGHTS];
    Surf *tex[8];
    int vs_dirty;
    int in_scene;
    SBlock *sb[MAX_SB];
    int recording;
    SBlock *rec;
    /* last bound D3D11 objects */
    void *cur_blend, *cur_depth, *cur_rast, *cur_samp[2];
    int cur_soft;
    UINT cur_stencil_ref;
    DWORD last_fvf;           /* the vertex layout the vertex constants were made for */
    D3D11_VIEWPORT cur_vp;
    float alpha_mul;          /* stage 3: this draw's alpha is scaled (the game's blob shadows) */
};

/* where a vertex of the game keeps what (from its FVF code) */
typedef struct { int stride, pos, posn, nrm, dif, spc, ntex, tex[8], tsz[8]; } Layout;
void fvf_layout(DWORD fvf, Layout *L);

static inline void mat_mul(const D3DMATRIX *a, const D3DMATRIX *b, D3DMATRIX *o)
{
    const float *A = &a->_11, *B = &b->_11;
    float R[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            R[i * 4 + j] = A[i * 4] * B[j] + A[i * 4 + 1] * B[4 + j] + A[i * 4 + 2] * B[8 + j] + A[i * 4 + 3] * B[12 + j];
    memcpy(&o->_11, R, sizeof R);
}

static inline void identity(D3DMATRIX *m)
{
    memset(m, 0, sizeof *m);
    m->_11 = m->_22 = m->_33 = m->_44 = 1.0f;
}
static inline int is_identity(const D3DMATRIX *m)
{
    D3DMATRIX I;
    identity(&I);
    return !memcmp(m, &I, sizeof I);
}

/* draw from vertex data in any FVF; idx may be NULL */
void device_draw(Dev *d, D3DPRIMITIVETYPE pt, DWORD fvf, const BYTE *v, int stride, int nv, const WORD *idx, int ni);

/* the box of nv points of the game on the screen: left, top, right, bottom, nearest and farthest depth. Points
   behind the viewer are left out when asked (the 3D view). */
void screen_bounds(const Dev *d, const void *points, size_t stride, int nv, int skip_behind, float box[6]);

/* trace.c */
void trace_draw(const Dev *d, DWORD fvf, const BYTE *v, int stride, int nv, int ni);
void trace_dump(const Dev *d, D3DPRIMITIVETYPE pt, DWORD fvf, const Layout *L, const BYTE *v, int stride, int nv, int ni, int upright);

/* hud.c */
int hud_vertices(Dev *d, CVert *v, int nv);        /* a 2D draw, its colours may change; 0: not to be drawn */
void popup_solid(CVert *v, int nv, const RECT *at);  /* an untextured 2D draw at this place: is it an open list? */
int hud_protect_clear(const RECT *r, RECT *ext);   /* a depth clear of the game: 1 and the extra area to protect */
void hud_note_view(const Dev *d);                  /* the ground is drawn: the 3D view's matrices */
float rings_view_top(void);                       /* where the 3D view starts on the screen */
void hud_ground_parts(RECT view, RECT part[3]);   /* where the ground is seen: over the unit panel, between, over the minimap */
void hud_view_done(Dev *d);                        /* the first 2D draw after the 3D view: the selection rings */

#endif
