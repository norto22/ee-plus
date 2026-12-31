/* The food tooltip's split and the 3-minute rate, on a made-up player (resource.c included as it is). */
#include "../../src/renderer/resource.c"
#define readable source_readable
#include "../../src/renderer/resource_source.c"
#undef readable
#include "../../src/renderer/resource_tip.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static BYTE t_pl[0x1000];
static struct W { BYTE e[0x50], u[0x200], goal[0x40], target[0x40], type[0x500], ttype[0x500]; } t_w[5];

static void worker_at(int i, int kind, int target_id, int carried_type)
{
    struct W *w = &t_w[i];
    *(DWORD *)(w->e + 0x14) = 1; *(int *)(w->e + 0x3c) = 20; *(DWORD *)(w->e + 0x24) = 100 + i;
    *(BYTE **)(w->e + 0x2c) = w->type; *(BYTE **)(w->e + 0x30) = w->u; *(int *)(w->e + 0x38) = carried_type;
    *(int *)(w->type + 0x4b4) = kind;
    *(BYTE **)(w->u + 0x1ec) = w->goal; *(DWORD *)w->goal = EE_GATHER_VT; *(BYTE **)(w->goal + 0x38) = w->target;
    *(BYTE **)(w->target + 0x2c) = w->ttype; *(int *)(w->ttype + 0x4b8) = target_id;
    if (i) *(BYTE **)(t_w[i - 1].e + 0x0c) = w->e; else *(BYTE **)(t_pl + 0x450) = w->e;
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    worker_at(0, KIND_CITIZEN, 42, 2);      /* farm */
    worker_at(1, KIND_CITIZEN, 42, 2);
    worker_at(2, KIND_CITIZEN, 55, 2);      /* forage */
    worker_at(3, KIND_BOAT, 315, 2);        /* fish */
    worker_at(4, KIND_CITIZEN, 238, 3);     /* wood */
    int total[5] = { 0 };
    ResRow row[3];
    double ms = 1000;
    for (int step = 0; step <= 480; step++, ms += 500) {        /* 4 minutes */
        for (int i = 0; i < 4; i++) *(int *)(t_w[i].e + 0x40) = step % 10 == 9 ? 0 : step % 10;   /* a delivery every 5 s */
        total[0] = step < 120 ? step * 10 : 1190 + (step - 120);    /* 1200 a minute at first, then 120 */
        total[1] = step / 2;
        res_sample(t_pl, ms, total);
        if (step == 40) CHECK("before 30 s there is no rate", res_rate(0) == -1);
    }
    CHECK("the rate is over the last 3 minutes, not the whole match", res_rate(0) == 120);
    CHECK("wood", res_rate(1) == 60);
    CHECK("food in three parts", res_rows(0, row) == 3 && row[0].workers == 2 && row[1].workers == 1 && row[2].boats == 1);
    CHECK("farming brings half, the other two a quarter each", row[0].rate == 60 && row[1].rate == 30 && row[2].rate == 30);
    CHECK("wood: its citizens and what each brings", res_rows(1, row) == 2 && row[0].workers == 1 && row[0].rate == 60 && row[1].rate == 60);
    res_sample(t_pl, 500, total);
    CHECK("an earlier clock is another match", res_rate(0) == -1);
    return 0;
}
