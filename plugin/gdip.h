// The parts of GDI+ the plugin uses; mingw has no C header for it.
#include <windows.h>
typedef float REAL; typedef void *GP;
typedef struct { REAL x, y; } PointF;
typedef struct { REAL x, y, w, h; } RectF;
#define G(name, ...) int WINAPI name(__VA_ARGS__);
G(GdiplusStartup, ULONG_PTR *, const void *, void *) G(GdipCreateBitmapFromScan0, INT, INT, INT, INT, BYTE *, GP *) G(GdipDisposeImage, GP)
G(GdipGetImageGraphicsContext, GP, GP *) G(GdipDeleteGraphics, GP) G(GdipSetSmoothingMode, GP, int) G(GdipSetTextRenderingHint, GP, int)
G(GdipScaleWorldTransform, GP, REAL, REAL, int) G(GdipFlush, GP, int) G(GdipSetPixelOffsetMode, GP, int)
G(GdipCreateSolidFill, DWORD, GP *) G(GdipDeleteBrush, GP) G(GdipCreatePen1, DWORD, REAL, int, GP *) G(GdipDeletePen, GP) G(GdipSetPenLineJoin, GP, int)
G(GdipCreateLineBrushI, const POINT *, const POINT *, DWORD, DWORD, int, GP *) G(GdipCreatePen2, GP, REAL, int, GP *)
G(GdipCreatePath, int, GP *) G(GdipDeletePath, GP) G(GdipAddPathArc, GP, REAL, REAL, REAL, REAL, REAL, REAL) G(GdipClosePathFigure, GP)
G(GdipAddPathLine, GP, REAL, REAL, REAL, REAL) G(GdipDrawPath, GP, GP, GP) G(GdipFillPath, GP, GP, GP) G(GdipDrawLine, GP, GP, REAL, REAL, REAL, REAL) G(GdipDrawCurve, GP, GP, const PointF *, INT)
G(GdipFillPolygon2, GP, GP, const PointF *, INT) G(GdipFillEllipse, GP, GP, REAL, REAL, REAL, REAL)
G(GdipNewPrivateFontCollection, GP *) G(GdipPrivateAddMemoryFont, GP, const void *, INT) G(GdipGetFontCollectionFamilyList, GP, INT, GP *, INT *)
G(GdipCreateFont, GP, REAL, INT, INT, GP *) G(GdipDeleteFont, GP) G(GdipGetCellAscent, GP, INT, UINT16 *) G(GdipGetEmHeight, GP, INT, UINT16 *) G(GdipIsStyleAvailable, GP, INT, BOOL *)
G(GdipStringFormatGetGenericTypographic, GP *) G(GdipDrawString, GP, const WCHAR *, INT, GP, const RectF *, GP, GP)
G(GdipMeasureString, GP, const WCHAR *, INT, GP, const RectF *, GP, RectF *, INT *, INT *)
G(GdipCreateBitmapFromStream, void *, GP *) G(GdipDrawImageRectRect, GP, GP, REAL, REAL, REAL, REAL, REAL, REAL, REAL, REAL, int, GP, void *, void *)
G(GdipSetInterpolationMode, GP, int) G(GdipGetImageWidth, GP, UINT *) G(GdipGetImageHeight, GP, UINT *) G(GdipSetClipPath, GP, GP, int) G(GdipResetClip, GP)
G(GdipCreateImageAttributes, GP *) G(GdipSetImageAttributesColorMatrix, GP, int, BOOL, const REAL *, const void *, int) G(GdipDisposeImageAttributes, GP)
G(GdipSetImageAttributesWrapMode, GP, int, DWORD, BOOL)
G(GdipCreateStringFormat, INT, WORD, GP *) G(GdipSetStringFormatAlign, GP, int) G(GdipSetStringFormatLineAlign, GP, int)
G(GdipGraphicsClear, GP, DWORD) G(GdipResetWorldTransform, GP)
G(GdipTranslateWorldTransform, GP, REAL, REAL, int) G(GdipRotateWorldTransform, GP, REAL, int) G(GdipDrawArc, GP, GP, REAL, REAL, REAL, REAL, REAL, REAL) G(GdipFillPie, GP, GP, REAL, REAL, REAL, REAL, REAL, REAL) G(GdipSetPenStartCap, GP, int) G(GdipSetPenEndCap, GP, int)
