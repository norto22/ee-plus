/* wiki_data.h - the wiki's pages (3.13): numbers and links from the game's data, made by src/tools/gen_wiki.py, with the
   words from the game's own Language.dll. page_wiki.c shows them. */
#ifndef EEPLUS_WIKI_DATA_H
#define EEPLUS_WIKI_DATA_H
#include <windows.h>

enum { WK_UNITS, WK_BUILDINGS, WK_TECHS, WK_AGES, WK_POWERS, WK_HEROES, WK_WONDERS, WK_KINDS };
enum { WS_HP, WS_ATTACK, WS_WEAPON, WS_NEAR, WS_RANGE, WS_RELOAD, WS_SPEED, WS_SIGHT, WS_POP, WS_CARRY, WS_FUEL, WS_ARMOUR, WS_STATS = 17 };
enum { WL_MADE, WL_BEFORE, WL_AFTER, WL_STRONG, WL_WEAK, WL_LISTS };
#define WIKI_LINKS 8
#define WIKI_BONUSES 24
#define WIKI_PIC 128
#define MOST_PAGES 1000

typedef struct { short page, percent; } WikiLink;                /* percent: of the usual damage (strong and weak) */
typedef struct { int word, percent, points; } WikiBonus;
typedef struct {
    int kind, group, first, last, object, word, text_word, picture;
    int price[5], seconds;                                       /* food, wood, gold, stone, iron */
    float stat[WS_STATS];
    int stats, links[WL_LISTS], bonuses;                         /* how many there are */
    WikiLink link[WL_LISTS][WIKI_LINKS];
    WikiBonus bonus[WIKI_BONUSES];
    wchar_t name[64], text[160];
} WikiPage;

/* the pages of a text file's contents: how many, 0 when a line of it is not as it must be. *out is the caller's to free */
int wiki_parse(const char *text, WikiPage **out);
void wiki_words(WikiPage *page, int n, void (*word)(int id, wchar_t *out, int cap));
/* the pages that answer to the words typed, the best first; returns how many */
int wiki_search(const WikiPage *page, int n, const wchar_t *typed, short *found, int max);
int wiki_of_object(const WikiPage *page, int n, int object);     /* -1: none */
/* one picture (BGRA, WIKI_PIC on a side) out of pictures.dat; 0: not there */
int wiki_picture(const char *path, int number, DWORD *out);
extern const wchar_t *const WIKI_KIND[WK_KINDS];
#endif
