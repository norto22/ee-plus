/* page_saves.h - what the Saved Games page's two files share: page_saves.c draws it over the game's screens,
   page_save_work.c does what it asks: the files, and the game's Load, Save and Delete. */
#ifndef EEPLUS_PAGE_SAVES_H
#define EEPLUS_PAGE_SAVES_H
#include "page.h"

#define MAX_SAVES 1000

/* bad: it cannot be loaded. doubt: its parts do not follow each other as in a saved game. ms: the match time, 0 when
   it is not known. looked: its packed parts were tried */
typedef struct { wchar_t name[128]; ULONGLONG at; int bad, doubt, looked; DWORD ms; } Save;
typedef struct { int list, go, del, cancel, edit; const wchar_t *title, *go_word; } Screen;
struct Saves {
    const Screen *at;                                     /* the game's screen it is over */
    Save save[MAX_SAVES];
    int saves, view[MAX_SAVES], views, row, by_name, rename;
    wchar_t chosen[128], find[64], typed_name[128], new_name[128];
    const wchar_t *note;                                  /* why the last Rename did nothing */
};
extern struct Saves sv;

void sv_folder_read(void);
int sv_lists_saves(void *form, int list);                 /* the game's list holds saved games, not scenarios */
void sv_view_make(void);                                  /* the saves the search leaves */
const Save *sv_chosen(void);
void sv_rename_chosen(void);
void sv_when(const Save *s, wchar_t *out);                /* 40 long */
void sv_name_to_game(void);                               /* the typed name into the game's name box */
void sv_take_row(void);
int sv_can_go(void);
void sv_go(void);                                         /* Load or Save */
void sv_delete_chosen(void);
#endif
