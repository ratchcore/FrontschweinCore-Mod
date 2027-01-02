// Changing the pigs while the game runs (test builds only, -DFC_LIVE): FrontschweinSchweine.dll in the game's folder holds
// modern.c and its pictures, and water_depth.c. When that file changes, it takes the place of what the plugin has built in (live.c).
#ifndef LIVE_H
#define LIVE_H
#include "modern.h"
#include "water.h"
#include "music.h"
#include "water_look.h"
#ifdef FC_LIVE
extern BOOL (*live_figure)(DWORD mesh, const BYTE *tiles, DWORD *face, DWORD *body);
extern BOOL (*live_paint)(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file);
extern float (*live_depth)(const char *pmg_path, DWORD map, DWORD pig);
extern int (*live_turn)(void *, int, int, int, int, int);
extern int (*live_after)(void *, int, int, int, int, int);
extern void (*live_step)(const BYTE *);
extern void (*live_water)(DWORD *, DWORD *, DWORD, WATER_SPAN *);
extern HMODULE live_module;         // where the pictures come from, NULL: the plugin's own
BOOL live_check(void);              // looks once a second; TRUE: new ones were loaded, their pictures are to be put again
#else
#define live_figure modern_figure
#define live_paint  modern_paint
#define live_depth  water_depth
#define live_turn   music_turn
#define live_after  music_after
#define live_step   music_step
#define live_water  water_look
#define live_module ((HMODULE)NULL)
#define live_check() FALSE
#endif
#endif
