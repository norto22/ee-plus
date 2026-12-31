/* page_setup_map.h - a small map painted for the Random Map page from what the game calls it. */
#ifndef EEPLUS_PAGE_SETUP_MAP_H
#define EEPLUS_PAGE_SETUP_MAP_H
#include <windows.h>
#include <wchar.h>

#define MAP_PX 256
const DWORD *map_painting(const wchar_t *name);           /* MAP_PX by MAP_PX, BGRA; kept until another name */
#endif
