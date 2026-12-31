/* The wiki's pages: read, given their words, searched (wiki_data.c). The numbers come from tests/python/test_wiki.py's side. */
#include "check.h"
#include <string.h>
#include "../../src/renderer/wiki_data.c"
#include "../../src/renderer/wiki_search.c"
#include "../../src/renderer/wiki_words.c"

static const char *const NAME[] = { "Horseman", "Horse Archer", "Stable", "Bull's Horn", "Oracle: +1 Prophet Speed", "Hoplite", "Author", "Harbor" };
static void word(int id, wchar_t *out, int cap)
{
    out[0] = 0;
    if (id >= 1 && id <= 8) MultiByteToWideChar(CP_ACP, 0, NAME[id - 1], -1, out, cap);
    if (id == 20) wcscpy(out, L"[Illuminates Water]");
    if (id == 21) wcscpy(out, L"- Warrior ");
    if (id == 22) wcscpy(out, L"Made by horses");
}
#define STATS "240,17,0,0,0.6,2,0.8,4,2,0,0,0,6,0,0,0,0"
static const char FILE8[] = "EEWIKI 1 8\n"
    "0\t3\t2\t8\t136\t1\t0\t0\t60,0,60,0,0\t43\t" STATS "\t2\t\t1\t1:200,5:150\t3:300\t\n"
    "0\t3\t4\t8\t137\t2\t0\t1\t0,60,45,0,0\t38\t" STATS "\t2\t0\t\t\t0:200\t\n"
    "1\t0\t2\t13\t64\t3\t22\t2\t0,250,0,0,0\t60\t" STATS "\t\t\t\t\t\t\n"
    "0\t1\t0\t13\t5\t4\t0\t-1\t0,0,0,0,0\t0\t" STATS "\t\t\t\t\t\t\n"
    "2\t0\t3\t13\t0\t5\t0\t3\t150,0,0,0,0\t15\t\t\t\t\t\t\t\n"
    "5\t0\t3\t13\t9\t6\t21\t4\t0,0,0,0,0\t0\t" STATS "\t\t\t\t\t\t\n"
    "4\t0\t0\t13\t0\t7\t0\t-1\t0,0,0,0,0\t0\t\t\t\t\t\t\t29717:20:4,29718:25:2\n"
    "6\t0\t2\t13\t11\t8\t20\t5\t0,500,500,500,0\t900\t" STATS "\t\t\t\t\t\t\n";

static WikiPage *g_page;
static int refused(const char *from, const char *to)              /* the file with one place of it changed */
{
    static char t[8192];
    const char *at = strstr(FILE8, from);
    WikiPage *p = NULL;
    if (!at) return 0;
    snprintf(t, sizeof t, "%.*s%s%s", (int)(at - FILE8), FILE8, to, at + strlen(from));
    int n = wiki_parse(t, &p);
    free(p);
    return n == 0 && !p;
}
static int first_of(const wchar_t *typed)
{
    short found[8];
    int n = wiki_search(g_page, 8, typed, found, 8);
    return n ? found[0] : -1;
}
int main(void)
{
    int n = wiki_parse(FILE8, &g_page);
    CHECK("eight pages are read", n == 8);
    if (n != 8) return g_failed;
    wiki_words(g_page, 8, word);
    const WikiPage *h = &g_page[0];
    CHECK("price, time and numbers", h->price[0] == 60 && h->price[2] == 60 && h->seconds == 43 && h->stat[WS_HP] == 240 && h->stat[WS_RANGE] > 0.59f);
    CHECK("links with their percent", h->links[WL_STRONG] == 2 && h->link[WL_STRONG][1].page == 5 && h->link[WL_STRONG][1].percent == 150 && h->link[WL_AFTER][0].page == 1);
    CHECK("bonuses", g_page[6].bonuses == 2 && g_page[6].bonus[1].word == 29718 && g_page[6].bonus[1].points == 2);
    CHECK("a technology's name and what it does", !wcscmp(g_page[4].name, L"Oracle") && !wcscmp(g_page[4].text, L"+1 Prophet Speed"));
    CHECK("no brackets or dashes around a text", !wcscmp(g_page[7].text, L"Illuminates Water") && !wcscmp(g_page[5].text, L"Warrior"));

    short found[8];
    int m = wiki_search(g_page, 8, L"hor", found, 8);
    CHECK("\"hor\": names that begin with it, then words, then the rest", m == 5 && found[0] == 0 && found[1] == 1 && found[2] == 3 && found[3] == 2 && found[4] == 6);
    CHECK("every word must be answered to", first_of(L"horse arch") == 1 && first_of(L"horse xyz") == -1);
    CHECK("by kind", first_of(L"wonder") == 7 && first_of(L"heroes") == 5);
    CHECK("capital letters do not matter", first_of(L"STABLE") == 2);
    CHECK("nothing typed finds nothing", first_of(L"") == -1 && first_of(L"   ") == -1);
    CHECK("no more than there is room for, the best", wiki_search(g_page, 8, L"hor", found, 2) == 2 && found[0] == 0 && found[1] == 1);
    CHECK("the page of a unit", wiki_of_object(g_page, 8, 137) == 1 && wiki_of_object(g_page, 8, 999) == -1 && wiki_of_object(g_page, 8, 0) == -1);

    CHECK("a link past the last page is refused", refused("1:200,5:150", "1:200,8:150"));
    CHECK("more links than there is room for", refused("1:200,5:150", "1:1,1:1,1:1,1:1,1:1,1:1,1:1,1:1,1:1"));
    CHECK("a link without its percent", refused("1:200,5:150", "1:200,5"));
    CHECK("letters in place of a number", refused("60,0,60,0,0", "60,0,six,0,0"));
    CHECK("a price that is missing", refused("60,0,60,0,0", "60,0,60,0"));
    CHECK("a kind that does not exist", refused("5\t0\t3\t13\t9", "7\t0\t3\t13\t9"));
    CHECK("an age that does not exist", refused("0\t3\t2\t8\t136", "0\t3\t2\t14\t136"));
    CHECK("a cell too few", refused("\t2\t\t1\t1:200", "\t2\t1\t1:200"));
    CHECK("fewer lines than it says", refused("EEWIKI 1 8", "EEWIKI 1 9"));
    CHECK("another format", refused("EEWIKI 1 8", "EEWIKI 2 8"));
    CHECK("a count that is too large", refused("EEWIKI 1 8", "EEWIKI 1 100000"));

    static DWORD px[WIKI_PIC * WIKI_PIC];
    static BYTE one[2][1024 + WIKI_PIC * WIKI_PIC];
    DWORD head[3] = { 0, 2, WIKI_PIC };
    memcpy(head, "EEWP", 4);
    for (int i = 0; i < 1024; i++) one[1][i] = (BYTE)i;
    memset(one[1] + 1024, 2, WIKI_PIC * WIKI_PIC);
    FILE *f = fopen("wiki_pictures.tmp", "wb");
    if (f) { fwrite(head, 4, 3, f); fwrite(one, 1, sizeof one, f); fclose(f); }
    CHECK("the second picture", wiki_picture("wiki_pictures.tmp", 1, px) && px[0] == 0x0b0a0908 && px[WIKI_PIC * WIKI_PIC - 1] == 0x0b0a0908);
    CHECK("no third picture, none before the first, no file", !wiki_picture("wiki_pictures.tmp", 2, px) && !wiki_picture("wiki_pictures.tmp", -1, px) && !wiki_picture("gone.tmp", 0, px));
    f = fopen("wiki_pictures.tmp", "wb");
    if (f) { fwrite(head, 4, 3, f); fwrite(one, 1, sizeof one[0] + 2000, f); fclose(f); }
    CHECK("a file that is cut off", !wiki_picture("wiki_pictures.tmp", 1, px));
    remove("wiki_pictures.tmp");
    return g_failed;
}
