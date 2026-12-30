// Drawing for the windows above the game, used by the weapon menu and the pause menu. Both have a thread of their own, so
// each file gets its own copy of everything here.
#include "gdip.h"

extern int english;
enum { BOLD, SEMI };
static GP g, font_family[2], centred, right;

static const void *resource(HMODULE self, int id, DWORD *size) {
    HRSRC r = FindResourceA(self, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA);
    if (!r) return NULL;
    *size = SizeofResource(self, r);
    return LockResource(LoadResource(self, r));
}
static BOOL load_fonts(HMODULE self) {
    ULONG_PTR token; struct { UINT32 version; void *callback; BOOL a, b; } in = { 1, NULL, FALSE, FALSE };
    DWORD size; const void *data;
    if (GdiplusStartup(&token, &in, NULL)) return FALSE;
    for (int i = 0; i < 2; i++) {
        GP collection; INT found = 0;
        if (!(data = resource(self, 20 + i, &size)) || GdipNewPrivateFontCollection(&collection) || GdipPrivateAddMemoryFont(collection, data, size)) return FALSE;
        if (GdipGetFontCollectionFamilyList(collection, 1, &font_family[i], &found) || !found) return FALSE;
    }
    if (GdipCreateStringFormat(0x1000, 0, &centred) || GdipCreateStringFormat(0x1000, 0, &right)) return FALSE;            // one line
    GdipSetStringFormatAlign(centred, 1); GdipSetStringFormatLineAlign(centred, 1);
    GdipSetStringFormatAlign(right, 2); GdipSetStringFormatLineAlign(right, 0);
    return TRUE;
}
static __attribute__((unused)) BOOL load_picture(HMODULE self, int id, GP *to) {
    IStream *stream; HGLOBAL mem; DWORD size;
    if (english && FindResourceA(self, MAKEINTRESOURCEA(id + 100), (LPCSTR)RT_RCDATA)) id += 100;     // pictures with words
    const void *data = resource(self, id, &size);
    if (!data || !(mem = GlobalAlloc(GMEM_MOVEABLE, size))) return FALSE;
    CopyMemory(GlobalLock(mem), data, size); GlobalUnlock(mem);
    return !CreateStreamOnHGlobal(mem, TRUE, &stream) && !GdipCreateBitmapFromStream(stream, to);       // GDI+ keeps the stream
}

// Part of a picture (in stored pixels) at a place of the template
static __attribute__((unused)) void put(GP from, REAL sx, REAL sy, REAL sw, REAL sh, REAL x, REAL y, REAL w, REAL h, REAL alpha) {
    static REAL m[25] = { 1, 0, 0, 0, 0,  0, 1, 0, 0, 0,  0, 0, 1, 0, 0,  0, 0, 0, 1, 0,  0, 0, 0, 0, 1 }; GP a;
    if (GdipCreateImageAttributes(&a)) return;
    GdipSetImageAttributesWrapMode(a, 3, 0, FALSE);             // no blending with the transparent outside at the edges
    m[18] = alpha;
    if (alpha < 1) GdipSetImageAttributesColorMatrix(a, 0, TRUE, m, NULL, 0);
    GdipDrawImageRectRect(g, from, x, y, w, h, sx, sy, sw, sh, 2, a, NULL, NULL);
    GdipDisposeImageAttributes(a);
}
static __attribute__((unused)) GP rounded(REAL x, REAL y, REAL w, REAL h, REAL r) {
    GP p = NULL; GdipCreatePath(0, &p);
    GdipAddPathArc(p, x, y, 2 * r, 2 * r, 180, 90); GdipAddPathArc(p, x + w - 2 * r, y, 2 * r, 2 * r, 270, 90);
    GdipAddPathArc(p, x + w - 2 * r, y + h - 2 * r, 2 * r, 2 * r, 0, 90); GdipAddPathArc(p, x, y + h - 2 * r, 2 * r, 2 * r, 90, 90);
    GdipClosePathFigure(p);
    return p;
}
static REAL text(int face, REAL size, DWORD colour, GP format, RectF box, const WCHAR *s) {     // returns the width
    GP font, brush; RectF used = { 0 }; INT a, b;
    if (GdipCreateFont(font_family[face], size, face == BOLD ? 1 : 0, 2, &font)) return 0;
    GdipMeasureString(g, s, -1, font, &box, format, &used, &a, &b);
    if (colour && !GdipCreateSolidFill(colour, &brush)) { GdipDrawString(g, s, -1, font, &box, format, brush); GdipDeleteBrush(brush); }
    GdipDeleteFont(font);
    return used.w;
}
static __attribute__((unused)) void glowing(REAL size, RectF box, const WCHAR *s) {
    static const REAL dx[8] = { 1, .7f, 0, -.7f, -1, -.7f, 0, .7f }, dy[8] = { 0, .7f, 1, .7f, 0, -.7f, -1, -.7f };
    for (int r = 1; r < 4; r++)
        for (int k = 0; k < 8; k++) { RectF b = box; b.x += dx[k] * r * 4; b.y += dy[k] * r * 4; text(BOLD, size, 0x12FFFFFF, centred, b, s); }
    text(BOLD, size, 0xFFFFFFFF, centred, box, s);
}

// The memory a window is painted from: 32 bits per pixel with premultiplied alpha
typedef struct { HDC dc; HBITMAP bmp; HGDIOBJ before; DWORD *bits; GP image, graphics; SIZE size; } SHEET;
static void sheet_free(SHEET *s) {
    if (s->graphics) GdipDeleteGraphics(s->graphics);
    if (s->image) GdipDisposeImage(s->image);
    if (s->bmp) { SelectObject(s->dc, s->before); DeleteObject(s->bmp); }
    if (s->dc) DeleteDC(s->dc);
    ZeroMemory(s, sizeof *s);
}
static BOOL sheet_make(SHEET *s, SIZE size, int width, int height) {
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    sheet_free(s);
    s->size = size; s->dc = CreateCompatibleDC(NULL);
    if (!(s->bmp = CreateDIBSection(s->dc, &bi, DIB_RGB_COLORS, (void **)&s->bits, NULL, 0))) return FALSE;
    s->before = SelectObject(s->dc, s->bmp);
    if (GdipCreateBitmapFromScan0(size.cx, size.cy, size.cx * 4, 0xE200B, (BYTE *)s->bits, &s->image) || GdipGetImageGraphicsContext(s->image, &s->graphics)) return FALSE;
    GdipSetSmoothingMode(s->graphics, 4); GdipSetPixelOffsetMode(s->graphics, 4); GdipSetTextRenderingHint(s->graphics, 4); GdipSetInterpolationMode(s->graphics, 7);
    GdipScaleWorldTransform(s->graphics, (REAL)size.cx / width, (REAL)size.cy / height, 0);
    return TRUE;
}
static __attribute__((unused)) void sheet_copy(SHEET *to, const SHEET *from) { CopyMemory(to->bits, from->bits, from->size.cx * from->size.cy * 4); }
