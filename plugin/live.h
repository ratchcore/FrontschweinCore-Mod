// Changing the pigs while the game runs (test builds only, -DFC_LIVE): FrontschweinSchweine.dll in the game's folder holds
// modern.c and its pictures. When that file changes, it takes the place of what the plugin has built in (live.c).
#ifndef LIVE_H
#define LIVE_H
#include "modern.h"
#ifdef FC_LIVE
extern BOOL (*live_figure)(DWORD mesh, const BYTE *tiles, DWORD *face, DWORD *body);
extern BOOL (*live_paint)(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file);
extern HMODULE live_module;         // where the pictures come from, NULL: the plugin's own
BOOL live_check(void);              // looks once a second; TRUE: new ones were loaded, their pictures are to be put again
#else
#define live_figure modern_figure
#define live_paint  modern_paint
#define live_module ((HMODULE)NULL)
#define live_check() FALSE
#endif
#endif
