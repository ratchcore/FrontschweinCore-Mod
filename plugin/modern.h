// The modern look of the nine classes (modern.c).
#include <windows.h>
// For a figure of one of the classes: the two meshes to draw instead of `mesh`. `face` (0 if there is none) holds the
// game's own eyes, mouth and tail and is drawn with the figure's own page; `body` with ours. FALSE: leave it to the game.
BOOL modern_figure(DWORD mesh, const BYTE *tiles, DWORD *face, DWORD *body);
// colours our page for the team that `file` names. FALSE: an unknown team
BOOL modern_paint(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file);
