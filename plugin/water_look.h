// The look of our water: two small pictures painted by the mod itself, moving. The body is the water's own colour with
// slowly shifting patches; the shine lies on top and only adds light: long streaks of the sky and glints.
#ifndef WATER_LOOK_H
#define WATER_LOOK_H
#include <windows.h>
#define WATER_PICTURE 128
// how many units of the world one picture spans, and how far it drifts in a second
typedef struct { float body, body_x, body_y, shine, shine_x, shine_y; } WATER_SPAN;
void water_look(DWORD *body, DWORD *shine, DWORD milliseconds, WATER_SPAN *span);
#endif
