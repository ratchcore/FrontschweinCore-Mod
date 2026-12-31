// The renderer (_d3d.dll) keeps two DirectDraw surfaces for each texture page: one in the memory of the graphics card, which it
// draws with, and one in ordinary memory, from which it fills the first again when Windows took it away. It makes all of
// them 256 x 256. We replace both by surfaces of 1024 x 1024: a face's place on a page is a fraction, so nothing else changes.
#include "hud.h"
#include "skin.h"
#include "sheet.h"
#include "live.h"
#include "gdip.h"

#define SURFACES    0x1A25D20       // for each page: the card's surface, the one in memory
#define CURRENT     0x1AB9490       // the surface set last
#define DEVICE      0x1AB9470       // IDirect3DDevice7
#define DIRECTDRAW  0x1B6A2F0       // IDirectDraw7
#define FORMAT      0x13E420        // the pixel format of the game's pages
#define METHOD(object, offset, ...) ((HRESULT (WINAPI *)(__VA_ARGS__))(*(DWORD **)(object))[(offset) / 4])
#define LEVELS      4               // 1024, 512, 256, 128: smaller ones would mix the pieces of the sheet

typedef struct { DWORD size, flags, fourcc, bits, red, green, blue, alpha; } FORMAT8;
typedef struct {                    // DDSURFACEDESC2
    DWORD size, flags, height, width; LONG pitch; DWORD back, levels, alpha_depth, reserved; BYTE *pixels;
    DWORD keys[8]; FORMAT8 format; DWORD caps, caps2, caps3, caps4, stage;
} DESC;
typedef struct { UINT w, h; INT stride, format; BYTE *pixels; UINT_PTR reserved; } BITS;
G(GdipBitmapLockBits, GP, const void *, UINT, INT, BITS *) G(GdipBitmapUnlockBits, GP, BITS *)

static void *put_there[32];         // our surface on the page

static HMODULE self(void) {
    MEMORY_BASIC_INFORMATION m;
    return VirtualQuery((const void *)sheet_put, &m, sizeof m) ? (HMODULE)m.AllocationBase : NULL;
}
// a picture of the plugin, locked for reading
static BOOL picture(int id, GP *bitmap, BITS *bits) {
    HMODULE us = (id == 70 || id == 71) && live_module ? live_module : self(); HRSRC r = FindResourceA(us, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA); IStream *stream; HGLOBAL mem; UINT w = 0, h = 0;
    if (!r || !(mem = GlobalAlloc(GMEM_MOVEABLE, SizeofResource(us, r)))) return FALSE;
    CopyMemory(GlobalLock(mem), LockResource(LoadResource(us, r)), SizeofResource(us, r)); GlobalUnlock(mem);
    if (CreateStreamOnHGlobal(mem, TRUE, &stream)) { GlobalFree(mem); return FALSE; }
    int failed = GdipCreateBitmapFromStream(stream, bitmap);
    stream->lpVtbl->Release(stream);                                            // GDI+ keeps it as long as it needs it
    if (failed) return FALSE;
    GdipGetImageWidth(*bitmap, &w); GdipGetImageHeight(*bitmap, &h);
    if (w == SHEET_SIZE && h == SHEET_SIZE && !GdipBitmapLockBits(*bitmap, NULL, 1, 0x26200A, bits)) {         // to read, 32 bits
        if (bits->stride == SHEET_SIZE * 4) return TRUE;
        GdipBitmapUnlockBits(*bitmap, bits);
    }
    GdipDisposeImage(*bitmap);
    return FALSE;
}
static BOOL painted(DWORD *to, const char *file, BOOL modern) {
    static BOOL started; ULONG_PTR token; struct { UINT32 version; void *callback; BOOL a, b; } in = { 1, NULL, FALSE, FALSE };
    if (!started && GdiplusStartup(&token, &in, NULL)) return FALSE;
    started = TRUE;
    GP sheet, mask; BITS a = { 0 }, b = { 0 }; BOOL ok = FALSE;
    if (!picture(modern ? 70 : 50, &sheet, &a)) return FALSE;
    if (picture(modern ? 71 : 51, &mask, &b)) {
        ok = (modern ? live_paint : skin_paint)(a.pixels, b.pixels, to, SHEET_SIZE * SHEET_SIZE, file);
        GdipBitmapUnlockBits(mask, &b); GdipDisposeImage(mask);
    }
    GdipBitmapUnlockBits(sheet, &a); GdipDisposeImage(sheet);
    return ok;
}

void sheet_drop(void *surface);
static DWORD fit(DWORD value, DWORD mask) {                 // 8 bits into the place of the mask
    int low = 0, bits = 0;
    if (!mask) return 0;
    while (!(mask >> low & 1)) low++;
    while (low + bits < 32 && mask >> (low + bits) & 1) bits++;
    return (bits >= 8 ? value << (bits - 8) : value >> (8 - bits)) << low;
}
static BOOL fill(void *surface, const DWORD *from, int size) {
    DESC d; ZeroMemory(&d, sizeof d); d.size = sizeof d;
    if (METHOD(surface, 0x64, void *, void *, DESC *, DWORD, HANDLE)(surface, NULL, &d, 1, NULL)) return FALSE;              // Lock, wait
    BOOL ok = d.width == (DWORD)size && d.height == (DWORD)size && d.pixels && (d.format.bits == 32 || d.format.bits == 16);
    const FORMAT8 *f = &d.format;
    for (int y = 0; ok && y < size; y++) for (int x = 0; x < size; x++) {
        DWORD v = from[y * size + x], out;
        if (f->bits == 32 && f->red == 0xFF0000 && f->green == 0xFF00 && f->blue == 0xFF) out = v;
        else out = fit(v >> 16 & 255, f->red) | fit(v >> 8 & 255, f->green) | fit(v & 255, f->blue) | f->alpha;
        if (f->bits == 32) ((DWORD *)(d.pixels + y * d.pitch))[x] = out; else ((WORD *)(d.pixels + y * d.pitch))[x] = (WORD)out;
    }
    METHOD(surface, 0x80, void *, RECT *)(surface, NULL);                       // Unlock
    return ok;
}
void sheet_drop(void *surface) { if (surface) METHOD(surface, 0x08, void *)(surface); }
static void *surface(BYTE *renderer, const FORMAT8 *format, DWORD caps, int levels) {
    void *dd = *(void **)(renderer + DIRECTDRAW), *made = NULL; DESC d;
    ZeroMemory(&d, sizeof d);
    d.size = sizeof d; d.flags = 0x1007 | (levels > 1 ? 0x20000 : 0); d.width = d.height = SHEET_SIZE; d.format = *format;
    d.levels = levels > 1 ? levels : 0; d.caps = caps | (levels > 1 ? 0x400008 : 0);                                // a chain of smaller ones
    return METHOD(dd, 0x18, void *, DESC *, void **, void *)(dd, &d, &made, NULL) ? NULL : made;
}
static BOOL fill_levels(void *top, DWORD *pixels, int levels) {          // spoils the pixels
    void *at = top; int size = SHEET_SIZE; BOOL ok = fill(top, pixels, size);
    for (int l = 1; ok && l < levels; l++) {
        DWORD caps[4] = { 0x401000, 0, 0, 0 }; void *next = NULL;
        size /= 2;
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {             // each the mean of four
            const DWORD *p = pixels + 2 * y * 2 * size + 2 * x; DWORD q[4] = { p[0], p[1], p[2 * size], p[2 * size + 1] }, odd = 0, even = 0;
            DWORD alpha = 0;
            for (int k = 0; k < 4; k++) { odd += q[k] & 0xFF00FF; even += q[k] >> 8 & 0xFF; alpha += q[k] >> 24; }
            pixels[y * size + x] = (alpha >> 2) << 24 | (odd >> 2 & 0xFF00FF) | (even >> 2) << 8;
        }
        if (METHOD(at, 0x30, void *, DWORD *, void **)(at, caps, &next)) next = NULL;                              // GetAttachedSurface
        if (at != top) sheet_drop(at);
        ok = next && fill(next, pixels, size); at = next;
    }
    if (at && at != top) sheet_drop(at);
    return ok;
}

static const FORMAT8 best_format = { 32, 0x41, 0, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000 };
void *sheet_make(BYTE *renderer, DWORD *pixels) {
    void *card = surface(renderer, &best_format, 0x5000, LEVELS);
    if (card && !fill_levels(card, pixels, LEVELS)) { sheet_drop(card); card = NULL; }
    return card;
}

BOOL sheet_put(BYTE *renderer, int page, const char *file, BOOL modern) {
    static const FORMAT8 best = { 32, 0x41, 0, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000 };
    const DWORD bytes = SHEET_SIZE * SHEET_SIZE * 4; void **slot = (void **)(renderer + SURFACES) + 2 * page; char text[100];
    if (!slot[0] || !slot[1] || !*(void **)(renderer + DIRECTDRAW)) return FALSE;
    DWORD *pixels = VirtualAlloc(NULL, 2 * bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!pixels) return FALSE;
    void *card = NULL, *memory = NULL; int levels = 0, wide = 0;
    if (painted(pixels, file, modern)) for (int way = 0; way < 4 && !card; way++) {          // our format or the game's, with smaller sizes or without
        FORMAT8 format = way < 2 ? best : *(const FORMAT8 *)(renderer + FORMAT);
        levels = way & 1 ? 1 : LEVELS; wide = format.bits;
        CopyMemory(pixels + SHEET_SIZE * SHEET_SIZE, pixels, bytes);
        if (!(memory = surface(renderer, &format, 0x1800, 1))) continue;
        if ((card = surface(renderer, &format, 0x5000, levels)) && fill(memory, pixels, SHEET_SIZE) && fill_levels(card, pixels + SHEET_SIZE * SHEET_SIZE, levels)) break;
        sheet_drop(card); sheet_drop(memory); card = memory = NULL;
    }
    VirtualFree(pixels, 0, MEM_RELEASE);
    if (!card) return FALSE;
    if (*(void **)(renderer + CURRENT) == slot[0]) *(void **)(renderer + CURRENT) = NULL;
    sheet_drop(slot[0]); sheet_drop(slot[1]);
    slot[0] = put_there[page] = card; slot[1] = memory;                             // the renderer releases them with its own
    wsprintfA(text, "Sturmkeiler: Textur %ux%u, %u Bit, %u Stufen", SHEET_SIZE, SHEET_SIZE, wide, levels); note(text);
    return TRUE;
}
BOOL sheet_there(BYTE *renderer, int page) { return put_there[page] && ((void **)(renderer + SURFACES))[2 * page] == put_there[page]; }

void sheet_smooth(BYTE *renderer, BOOL on) {
    static DWORD before = 1; void *device = *(void **)(renderer + DEVICE);
    if (!device) return;
    if (on && METHOD(device, 0x90, void *, DWORD, DWORD, DWORD *)(device, 0, 18, &before)) before = 1;                 // the filter between the sizes
    METHOD(device, 0x94, void *, DWORD, DWORD, DWORD)(device, 0, 18, on ? 3 : before);
}
