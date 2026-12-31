/* wiki_store.c - the wiki's pages and pictures, from the files of EE+ (wiki_show.h). */
#include "wiki_show.h"
#include <stdio.h>
#include <stdlib.h>

static void in_folder(const char *file, char *out, int cap)
{
    snprintf(out, (size_t)cap, "%s\\" EEP_DIR "\\wiki\\%s", g_dir, file);
}
void wiki_word(int id, wchar_t *out, int cap)
{
    HMODULE lang = GetModuleHandleA("Language.dll");
    out[0] = 0;
    if (lang) LoadStringW(lang, (UINT)id, out, cap);
}
static int load_pages(WikiPage **out)
{
    char path[MAX_PATH];
    in_folder("wiki.txt", path, sizeof path);
    FILE *f = fopen(path, "rb");
    char *text = f ? calloc(1, 512 * 1024) : NULL;
    int n = 0;
    if (text) {
        fread(text, 1, 512 * 1024 - 1, f);
        n = wiki_parse(text, out);
        wiki_words(*out, n, wiki_word);
    }
    free(text);
    if (f) fclose(f);
    ee_log("wiki: %d pages", n);
    return n;
}
static int load_picture(int number, DWORD *out)
{
    char path[MAX_PATH];
    in_folder("pictures.dat", path, sizeof path);
    return wiki_picture(path, number, out);
}
static const WikiGame real = { load_pages, load_picture, mi_selected_object, mi_in_match };
const WikiGame *wiki_game = &real;
WikiPage *wiki_page;
int wiki_n = NONE;

int wiki_ready(void)
{
    if (wiki_n == NONE) wiki_n = page_game->enabled("Wiki") ? wiki_game->load(&wiki_page) : 0;
    return wiki_n > 0;
}
/* the last pictures shown; NULL when the page has none */
static const DWORD *picture_of(const WikiPage *w)
{
    enum { KEPT = 24 };
    static struct { int number; unsigned used; DWORD *px; } kept[KEPT];
    static unsigned now;
    int old = 0;
    if (w->picture < 0) return NULL;
    for (int i = 0; i < KEPT; i++) {
        if (kept[i].px && kept[i].number == w->picture) { kept[i].used = ++now; return kept[i].px; }
        if (kept[i].used < kept[old].used) old = i;
    }
    if (!kept[old].px) kept[old].px = malloc(WIKI_PIC * WIKI_PIC * 4);
    if (!kept[old].px) return NULL;
    kept[old].number = NONE;
    if (!wiki_game->picture(w->picture, kept[old].px)) return NULL;
    kept[old].number = w->picture;
    kept[old].used = ++now;
    return kept[old].px;
}
void wiki_draw_picture(Page *p, Place r, const WikiPage *w)
{
    const DWORD *px = picture_of(w);
    look_sunk(&p->look, r, LOOK_SUNK, 14);
    if (px) page_image(p, look_inside(r, 2), (PagePicture){ px, WIKI_PIC, WIKI_PIC, WIKI_PIC });
}
