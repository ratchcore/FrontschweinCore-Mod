// The parts of the remake that only work on bytes; see remake_paint.c
#define REMAKE_MOST 40          // things added to the map
// page: 256 x 256 ARGB; atlas: 512 x 2176 ARGB (assets/remake-ground.png); big: 1024 x 1024; number: of the page
void remake_paint(const unsigned *page, const unsigned *atlas, int number, unsigned *big);
// new light into the map's heights file, with the shadows of the things on the map
void remake_light(unsigned char *pmg, const unsigned char *pog, unsigned pog_size);
// the list of things with more trees; returns its new size, or 0: take the old one
int remake_things(unsigned char *pmg, const unsigned char *pog, unsigned pog_size, unsigned char *out, unsigned room);
