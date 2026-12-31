// Puts our own texture in the place of one of the renderer's pages
#include <windows.h>
BOOL sheet_put(BYTE *renderer, int page, const char *file, BOOL modern);   // `file` names the team; modern: the classes' page
BOOL sheet_there(BYTE *renderer, int page);                     // the page still has our texture
void sheet_smooth(BYTE *renderer, BOOL on);                     // around a drawing: the smaller sizes of it far away
void *sheet_make(BYTE *renderer, DWORD *pixels);             // a texture with its smaller sizes from SHEET_SIZE^2 pixels, which it spoils
void sheet_drop(void *surface);                               // lets a surface go
