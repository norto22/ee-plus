/* post.c: the player's age from the top bar, in any language; what happens when the glow's targets do not fit in video memory. */
#include "test_graphics_fake.h"
static const char *const *t_names;                        /* the "Language.dll": 30145 .. 30158 */
static int WINAPI test_string(HINSTANCE h, UINT id, char *out, int n)
{
    (void)h;
    out[0] = 0;
    if (!t_names || id < 30145 || id > 30158) return 0;
    snprintf(out, (size_t)n, "%s", t_names[id - 30145]);
    return (int)strlen(out);
}
#undef LoadStringA
#define LoadStringA test_string
#include "../../src/renderer/post.c"
#include "check.h"

int main(void)
{
    static const char *const german[14] = { "Vorgeschichte", "Steinzeit", "Kupferzeit", "Bronzezeit", "Dunkles Zeitalter", "Mittelalter", "Renaissance",
        "Imperialzeitalter", "Industriezeitalter", "Atomzeitalter - WK1", "Atomzeitalter - WK2", "Atomzeitalter - Moderne", "Digitalzeitalter", "Nanozeitalter" };
    static const char *const english[14] = { "Prehistoric Age", "Stone Age", "Copper Age", "Bronze Age", "Dark Age", "Middle Ages", "Renaissance", "Imperial Age",
        "Industrial Age", "Atomic Age - WW1", "Atomic Age - WW2", "Atomic Age - Modern", "Digital Age", "Nano Age" };
    HMODULE any = (HMODULE)1;
    f_start();
    G.rt_w = 1920; G.rt_h = 1080;
    int ok = 1;
    for (int e = 0; e < 14; e++) ok &= post_age_of(english[e]) == e + 1;
    CHECK("the English names without a Language.dll", ok);
    CHECK("the long names of the wars", post_age_of("Atomic Age - World War I") == 10 && post_age_of("Atomic Age - World War II") == 11);
    t_names = english; post_age_names(any); ok = 1;
    for (int e = 0; e < 14; e++) ok &= post_age_of(english[e]) == e + 1;
    CHECK("the game's own English names", ok);
    t_names = german; post_age_names(any); ok = 1;
    for (int e = 0; e < 14; e++) ok &= post_age_of(german[e]) == e + 1;
    CHECK("the names of another language", ok);
    CHECK("inside a longer text too", post_age_of("  Bronzezeit  ") == 4);
    CHECK("other words are no age", !post_age_of("Stein: 200") && !post_age_of("Bevoelkerung 12/80") && !post_age_of(""));
    static const char *const wars[14] = { "a1x", "b2x", "c3x", "d4x", "e5x", "f6x", "g7x", "h8x", "i9x", "Guerre I", "Guerre II", "k12", "l13", "m14" };
    t_names = wars; post_age_names(any);
    CHECK("a name that is part of another one", post_age_of("Guerre II") == 11 && post_age_of("Guerre I") == 10);
    t_names = NULL; post_age_names(any);
    CHECK("a Language.dll without names: the English words", post_age_of("Bronze Age") == 4);

    CHECK("the name in the top bar sets the age", post_note_text("Bronze Age", 900, 20) && g_epoch == 4);
    CHECK("a chat line in the corner does not", !post_note_text("Stone Age", 20, 20) && !post_note_text("Stone Age", 900, 300) && g_epoch == 4);

    InitializeCriticalSection(&G.cs);
    fake_create_device(NULL, 0, NULL, 0, NULL, 0, 0, &G.dev, &G.fl, &G.ctx);
    cfg.post = 1;
    f_max_width = 100;
    int tries = f_textures;
    for (int i = 0; i < 20; i++) ensure_targets();
    CHECK("targets that do not fit are not tried with every picture", f_textures == tries + 1);
    f_max_width = 1 << 30;
    g_target_gen++;
    CHECK("they are with a new setting", ensure_targets());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), (UINT)g_failed);
    return g_failed;
}
