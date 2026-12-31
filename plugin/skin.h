// The Sturmkeiler's own look: a texture page of his own (icons/sturmkeiler_sheet.py) in the colours of his team, and his own
// parts in 3D (model.c). Only his figure is told to use that page.
#include <windows.h>
#define SHEET_SIZE 1024                              // our page is so many pixels wide and high; the game's have 256
// colours the picture where the mask says so; both have 4 bytes a pixel. `file` names the team. FALSE: an unknown team
BOOL skin_paint(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file);
BOOL skin_hooks(void);                          // watches the game loading the team textures
void skin_give(DWORD pig);                      // after the pig of a battle was made
void skin_menu(BOOL sturm);                     // the figure the menu is about to draw is a Sturmkeiler
void modern_give(DWORD pig);                    // after any pig of a battle was made: the new look for its team
