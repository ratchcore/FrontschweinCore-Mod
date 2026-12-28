// The Sturmkeiler's texture in the colours of his team. Free of the game: tests run it alone.
#include "skin.h"

typedef struct { BYTE r, g, b; } RGB;
// the uniform, the trim (collar, shoulders, piping of the cap) and the stripe on the sleeve, after the design picture of all seven
static const struct { char initial; RGB cloth, trim, stripe; } teams[7] = {
    { 'b', { 60, 88, 54 }, { 190, 165, 92 }, { 168, 150, 92 } },            // british: green
    { 'a', { 86, 168, 214 }, { 200, 192, 160 }, { 34, 46, 60 } },            // american: light blue
    { 'f', { 40, 78, 178 }, { 204, 196, 160 }, { 214, 220, 228 } },          // french: blue
    { 'g', { 62, 62, 67 }, { 168, 168, 170 }, { 112, 112, 116 } },           // german: black
    { 'r', { 186, 27, 33 }, { 214, 160, 62 }, { 54, 16, 18 } },              // russian: red
    { 'j', { 218, 154, 34 }, { 124, 66, 32 }, { 78, 50, 24 } },              // japanese: yellow
    { 't', { 124, 46, 164 }, { 230, 62, 165 }, { 230, 62, 165 } },           // teamlard: purple
};
#define CLOTH 88                    // how light the cloth of the sheet is on the whole
#define TRIM  110

static BYTE mix(int own, int light, const int *part, const BYTE *colour) {       // part: of 255
    int rest = 255 - part[0] - part[1] - part[2], v = (rest < 0 ? 0 : rest) * own;
    v += part[0] * (colour[0] * light / CLOTH) + (part[1] * colour[1] + part[2] * colour[2]) * light / TRIM;
    v /= 255;
    return (BYTE)(v > 255 ? 255 : v);
}
BOOL skin_paint(const BYTE *picture, const BYTE *mask, DWORD *to, int pixels, const char *file) {
    const char *base = file; int team = 0;
    for (const char *p = file; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
    while (team < 7 && teams[team].initial != (*base | 32)) team++;
    if (team == 7) return FALSE;
    RGB c = teams[team].cloth, t = teams[team].trim, s = teams[team].stripe;
    const BYTE red[3] = { c.r, t.r, s.r }, green[3] = { c.g, t.g, s.g }, blue[3] = { c.b, t.b, s.b };
    for (int i = 0; i < pixels; i++, picture += 4, mask += 4) {                 // both blue, green, red, alpha
        int part[3] = { mask[2], mask[1], mask[0] }, light = (picture[2] * 3 + picture[1] * 6 + picture[0]) / 10;
        to[i] = 0xFF000000 | mix(picture[2], light, part, red) << 16 | mix(picture[1], light, part, green) << 8 | mix(picture[0], light, part, blue);
    }
    return TRUE;
}
