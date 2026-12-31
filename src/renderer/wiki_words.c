/* wiki_words.c - the words of the wiki's pages, out of Language.dll, and their pictures (wiki_data.h). */
#include "wiki_data.h"
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* the game's text without the brackets, dashes and spaces around it */
static void tidy(wchar_t *t)
{
    static const wchar_t AROUND[] = L" []-";
    size_t from = wcsspn(t, AROUND), n = wcslen(t);
    while (n > from && wcschr(AROUND, t[n - 1])) n--;
    memmove(t, t + from, (n - from) * sizeof *t);
    t[n - from] = 0;
}
void wiki_words(WikiPage *page, int n, void (*word)(int id, wchar_t *out, int cap))
{
    for (WikiPage *p = page; p < page + n; p++) {
        wchar_t t[224];
        t[0] = 0;
        word(p->word, t, 224);
        t[223] = 0;
        wchar_t *more = p->kind == WK_TECHS ? wcschr(t, L':') : NULL;       /* "Mysticism: Increase Prophet HP" */
        if (more) *more++ = 0;
        _snwprintf(p->name, 63, L"%ls", t);
        _snwprintf(p->text, 159, L"%ls", more ? more : L"");
        if (p->text_word) word(p->text_word, p->text, 160);
        p->name[63] = p->text[159] = 0;
        tidy(p->name);
        tidy(p->text);
    }
}
int wiki_picture(const char *path, int number, DWORD *out)
{
    enum { SIDE = WIKI_PIC, EACH = 1024 + WIKI_PIC * WIKI_PIC };
    static BYTE dot[SIDE * SIDE];
    DWORD head[3], colour[256];
    FILE *f = number >= 0 ? fopen(path, "rb") : NULL;
    if (!f) return 0;
    int ok = fread(head, 4, 3, f) == 3 && !memcmp(head, "EEWP", 4) && head[2] == SIDE;
    ok = ok && (DWORD)number < min(head[1], MOST_PAGES) && !fseek(f, 12 + (long)number * EACH, SEEK_SET);
    ok = ok && fread(colour, 4, 256, f) == 256 && fread(dot, 1, sizeof dot, f) == sizeof dot;
    fclose(f);
    for (int i = 0; ok && i < SIDE * SIDE; i++) out[i] = colour[dot[i]];
    return ok;
}
