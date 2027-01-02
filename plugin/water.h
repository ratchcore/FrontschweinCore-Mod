// Pigs in the water lie in it instead of standing on it (water.c)
void water_pig(DWORD pig);                          // every pig of a battle, as it is made
BOOL water_wanted(void);
BOOL water_poisonous(void);                         // the water of this map is the poisonous one
void water_map(const char *pmg_path);                // the map the game is loading (remake.c sees it)
void water_draw(BYTE *renderer, const DWORD *stack, void (*draw)(DWORD, DWORD), DWORD mesh, DWORD flags);
float water_depth(const char *pmg_path, DWORD map, DWORD pig);    // in the figure's units (water_depth.c)
void surface_hook(BYTE *renderer);                   // the see-through surface over the pigs (water_surface.c)
