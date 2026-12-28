// The Sturmkeiler's own figure: the game's figure with a gas mask and tusks added in 3D.
#include <windows.h>
// The mesh to draw instead of `mesh`, or `mesh` itself if it does not look as expected. `tiles`: the renderer's table of tiles.
DWORD model_with_parts(DWORD mesh, const BYTE *tiles);
void model_drawn(DWORD mesh, DWORD ours);       // after the drawing: what the renderer keeps in a mesh goes back
