/*
 *  pmgpi_draw.c - OS/2 16/32-bit GPI Drawing & Text Primitives
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdint.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

#pragma pack(push, 1)
typedef struct _OS2_POINTL {
    LONG x;
    LONG y;
} OS2_POINTL, *POS2_POINTL;

typedef struct _OS2_RECTL {
    LONG xLeft;
    LONG yBottom;
    LONG xRight;
    LONG yTop;
} OS2_RECTL, *POS2_RECTL;

typedef struct _OS2_RGNRECT {
    ULONG ircStart;
    ULONG crc;
    ULONG crcReturned;
    ULONG ulDirection;
} OS2_RGNRECT, *POS2_RGNRECT;
#pragma pack(pop)

/* Coordinate Y from OS/2 (down->up) to Win32 GDI (up->down) */
static inline int os2_y_to_gdi(HDC hdc, LONG os2_y) {
    HWND hwnd = WindowFromDC(hdc);
    RECT rc;
    if (hwnd && GetClientRect(hwnd, &rc)) {
        return (rc.bottom - rc.top) - (int)os2_y;
    }
    return (int)os2_y;
}

/* Map default OS/2 PM (CLR_*) colors to COLORREF Win32 */
static COLORREF map_os2_color(LONG lColor) {
    switch (lColor) {
        case -3: /* CLR_BACKGROUND */ return GetSysColor(COLOR_WINDOW);
        case -2: /* CLR_NEUTRAL    */
        case 7:  /* CLR_BLACK      */ return RGB(0, 0, 0);
        case -1: /* CLR_DEFAULT    */
        case 0:  /* CLR_FALSE      */ return RGB(0, 0, 0);
        case 1:  /* CLR_TRUE       */
        case -4: /* CLR_WHITE      */ return RGB(255, 255, 255);
        case 2:  /* CLR_BLUE       */ return RGB(0, 0, 255);
        case 3:  /* CLR_RED        */ return RGB(255, 0, 0);
        case 4:  /* CLR_PINK       */ return RGB(255, 0, 255);
        case 5:  /* CLR_GREEN      */ return RGB(0, 128, 0);
        case 6:  /* CLR_CYAN       */ return RGB(0, 255, 255);
        case 8:  /* CLR_YELLOW     */ return RGB(255, 255, 0);
        case 9:  /* CLR_DARKGRAY   */ return RGB(128, 128, 128);
        case 10: /* CLR_DARKBLUE   */ return RGB(0, 0, 128);
        case 11: /* CLR_DARKRED    */ return RGB(128, 0, 0);
        case 12: /* CLR_DARKPINK   */ return RGB(128, 0, 128);
        case 13: /* CLR_DARKGREEN  */ return RGB(0, 100, 0);
        case 14: /* CLR_DARKCYAN   */ return RGB(0, 128, 128);
        case 15: /* CLR_BROWN      */ return RGB(128, 128, 0);
        case 16: /* CLR_PALEGRAY   */ return RGB(192, 192, 192);
        default:
            /* Direct RGB mode (GpiCreateLogColorTable LCOLF_RGB) */
            return RGB((lColor >> 16) & 0xFF, (lColor >> 8) & 0xFF, lColor & 0xFF);
    }
}

/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

/* GpiSetColor (#511) */
BOOL32 CDECL os2_GpiSetColor(ULONG hps, LONG lColor) {
    HDC hdc = (HDC)(uintptr_t)hps;
    COLORREF cr;
    HPEN hPen, hOldPen;

    if (!hdc) return FALSE;
    cr = map_os2_color(lColor);
    SetTextColor(hdc, cr);

    hPen = CreatePen(PS_SOLID, 1, cr);
    hOldPen = (HPEN)SelectObject(hdc, hPen);
    if (hOldPen && hOldPen != GetStockObject(BLACK_PEN)) DeleteObject(hOldPen);
    return TRUE;
}

/* GpiMove (#412) */
BOOL32 CDECL os2_GpiMove(ULONG hps, POS2_POINTL pptl) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc || !pptl) return FALSE;
    return MoveToEx(hdc, (int)pptl->x, os2_y_to_gdi(hdc, pptl->y), NULL) ? TRUE : FALSE;
}

/* GpiLine (#409) */
LONG CDECL os2_GpiLine(ULONG hps, POS2_POINTL pptlEnd) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc || !pptlEnd) return 0; /* GPI_ERROR */
    return LineTo(hdc, (int)pptlEnd->x, os2_y_to_gdi(hdc, pptlEnd->y)) ? 2 : 0; /* 2 = GPI_OK */
}

/* GpiCharStringAt (#361) */
LONG CDECL os2_GpiCharStringAt(ULONG hps, POS2_POINTL pptlStart, LONG lCount, const char *pchString) {
    HDC hdc = (HDC)(uintptr_t)hps;
    int gy;
    if (!hdc || !pptlStart || !pchString || lCount <= 0) return 0;

    SetBkMode(hdc, TRANSPARENT);
    /* No OS/2, pptlStart->y é a linha de base; ajustamos com TA_BASELINE */
    SetTextAlign(hdc, TA_LEFT | TA_BASELINE);
    gy = os2_y_to_gdi(hdc, pptlStart->y);
    TextOutA(hdc, (int)pptlStart->x, gy, pchString, (int)lCount);
    return 2; /* GPI_OK */
}

/* WinFillRect (muito usado no WM_PAINT do OS/2; vive no PMWIN, ord 34 16b / 743 32b) */
BOOL32 CDECL os2_GpiFillRectHelper(ULONG hps, POS2_RECTL prcl, LONG lColor) {
    HDC hdc = (HDC)(uintptr_t)hps;
    RECT rc;
    HBRUSH hBr;
    if (!hdc || !prcl) return FALSE;

    rc.left   = (int)prcl->xLeft;
    rc.right  = (int)prcl->xRight;
    rc.top    = os2_y_to_gdi(hdc, prcl->yTop);
    rc.bottom = os2_y_to_gdi(hdc, prcl->yBottom);

    hBr = CreateSolidBrush(map_os2_color(lColor));
    FillRect(hdc, &rc, hBr);
    DeleteObject(hBr);
    return TRUE;
}

ULONG CDECL os2_GpiCreateRegion(ULONG hps, LONG lCount, POS2_RECTL arclRectangles) {
    (void)hps;
    if (lCount <= 0 || !arclRectangles) {
        return (ULONG)(uintptr_t)CreateRectRgn(0, 0, 0, 0);
    }

    HRGN hrgnTotal = CreateRectRgn(arclRectangles[0].xLeft, arclRectangles[0].yBottom,
                                   arclRectangles[0].xRight, arclRectangles[0].yTop);
    for (LONG i = 1; i < lCount; i++) {
        HRGN hrgnTmp = CreateRectRgn(arclRectangles[i].xLeft, arclRectangles[i].yBottom,
                                     arclRectangles[i].xRight, arclRectangles[i].yTop);
        CombineRgn(hrgnTotal, hrgnTotal, hrgnTmp, RGN_OR);
        DeleteObject(hrgnTmp);
    }
    return (ULONG)(uintptr_t)hrgnTotal;
}

BOOL32 CDECL os2_GpiQueryRegionRects(ULONG hps, ULONG hrgn, POS2_RECTL prclBound,
                                     POS2_RGNRECT prgnrcControl, POS2_RECTL prclRect) {
    (void)hps;
    HRGN hRgn = (HRGN)(uintptr_t)hrgn;
    if (!hRgn || !prgnrcControl) return 0;

    DWORD bytes = GetRegionData(hRgn, 0, NULL);
    if (bytes == 0) return 0;

    RGNDATA *data = (RGNDATA *)malloc(bytes);
    if (!data) return 0;
    GetRegionData(hRgn, bytes, data);

    if (prclBound) {
        prclBound->xLeft   = data->rdh.rcBound.left;
        prclBound->yBottom = data->rdh.rcBound.top;
        prclBound->xRight  = data->rdh.rcBound.right;
        prclBound->yTop    = data->rdh.rcBound.bottom;
    }

    ULONG total_rects = data->rdh.nCount;
    if (!prclRect) {
        prgnrcControl->crcReturned = total_rects;
        free(data);
        return 1;
    }

    RECT *win_rects = (RECT *)data->Buffer;
    ULONG start  = (prgnrcControl->ircStart > 0) ? (prgnrcControl->ircStart - 1) : 0;
    ULONG copied = 0;

    for (ULONG i = start; i < total_rects && copied < prgnrcControl->crc; i++) {
        prclRect[copied].xLeft   = win_rects[i].left;
        prclRect[copied].yBottom = win_rects[i].top;
        prclRect[copied].xRight  = win_rects[i].right;
        prclRect[copied].yTop    = win_rects[i].bottom;
        copied++;
    }
    prgnrcControl->crcReturned = copied;
    free(data);
    return 1;
}

BOOL32 CDECL os2_GpiDestroyRegion(ULONG hps, ULONG hrgn) {
    (void)hps;
    return DeleteObject((HRGN)(uintptr_t)hrgn) ? 1 : 0;
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Gpi16SetColor (Ord 145) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetColor(CPU286_Context *ctx) {
    uint32_t hps    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lColor = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetColor(hps, (LONG)lColor) ? 1 : 0;
}

/* Gpi16Move (Ord 153) -> 8 bytes */
uint16_t CDECL os2_Gpi16Move(CPU286_Context *ctx) {
    uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pt_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pt_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_POINTL pptl = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return os2_GpiMove(hps, pptl) ? 1 : 0;
}

/* Gpi16Line (Ord 154) -> 8 bytes */
uint16_t CDECL os2_Gpi16Line(CPU286_Context *ctx) {
    uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pt_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pt_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_POINTL pptl = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_GpiLine(hps, pptl));
}

/* Gpi16CharStringAt (Ord 161) -> 16 bytes */
uint16_t CDECL os2_Gpi16CharStringAt(CPU286_Context *ctx) {
    uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t pt_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t pt_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    int32_t  lCount  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t str_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t str_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_POINTL pptl = (pt_sel  || pt_off)  ? (POS2_POINTL)mode16to32(pt_sel, pt_off)   : NULL;
    const char *psz  = (str_sel || str_off) ? (const char *)mode16to32(str_sel, str_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_GpiCharStringAt(hps, pptl, (LONG)lCount, psz));
}

/* GpiBox (#356) - Plot contour until pptlPoint */
LONG CDECL os2_GpiBox(ULONG hps, LONG lControl, POS2_POINTL pptlPoint, LONG lHRound, LONG lVRound) {
    HDC hdc = (HDC)(uintptr_t)hps;
    POINT ptCur;
    RECT rc;
    (void)lHRound; (void)lVRound;

    if (!hdc || !pptlPoint) return 0; /* GPI_ERROR */

    if (!GetCurrentPositionEx(hdc, &ptCur)) {
        ptCur.x = 0;
        ptCur.y = 0;
    }

    int x2 = (int)pptlPoint->x;
    int y2 = os2_y_to_gdi(hdc, pptlPoint->y);

    rc.left   = (ptCur.x < x2) ? ptCur.x : x2;
    rc.right  = (ptCur.x > x2) ? ptCur.x : x2;
    rc.top    = (ptCur.y < y2) ? ptCur.y : y2;
    rc.bottom = (ptCur.y > y2) ? ptCur.y : y2;

    /* DRO_FILL = 1, DRO_OUTLINE = 2, DRO_OUTLINEFILL = 3 */
    if (lControl == 1 || lControl == 3) {
        COLORREF cr = GetTextColor(hdc);
        HBRUSH hBr = CreateSolidBrush(cr);
        FillRect(hdc, &rc, hBr);
        DeleteObject(hBr);
    }
    if (lControl == 2 || lControl == 3) {
        HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, rc.left, rc.top, rc.right + 1, rc.bottom + 1);
        SelectObject(hdc, hOldBr);
    }

    MoveToEx(hdc, (int)pptlPoint->x, y2, NULL);
    return 2; /* GPI_OK */
}

/* GpiCloseSegment (#361) */
BOOL32 CDECL os2_GpiCloseSegment(ULONG hps) {
    (void)hps;
    return TRUE;
}

/* GpiDeleteSegments (#377) */
BOOL32 CDECL os2_GpiDeleteSegments(ULONG hps, LONG lFirstSegment, LONG lLastSegment) {
    (void)hps; (void)lFirstSegment; (void)lLastSegment;
    return TRUE;
}

/* GpiPaintRegion (#409) */
LONG CDECL os2_GpiPaintRegion(ULONG hps, ULONG hrgn) {
    HDC hdc = (HDC)(uintptr_t)hps;
    HRGN hRgn = (HRGN)(uintptr_t)hrgn;
    if (!hdc || !hRgn) return 0; /* GPI_ERROR */
    HBRUSH hBr = CreateSolidBrush(GetTextColor(hdc));
    FillRgn(hdc, hRgn, hBr);
    DeleteObject(hBr);
    return 2; /* GPI_OK */
}

/* GpiPointArc (#412) */
LONG CDECL os2_GpiPointArc(ULONG hps, POS2_POINTL pptl2) {
    (void)hps; (void)pptl2;
    return 2; /* GPI_OK */
}

/* GpiGetCharDirection (#511) */
LONG CDECL os2_GpiGetCharDirection(ULONG hps) {
    (void)hps;
    return 0; /* CHDIRN_DEFAULT */
}

/* GpiSetLineEnd (#528) */
BOOL32 CDECL os2_GpiSetLineEnd(ULONG hps, LONG lLineEnd) {
    (void)hps; (void)lLineEnd;
    return TRUE;
}

/* GpiSetLineJoin (#529) */
BOOL32 CDECL os2_GpiSetLineJoin(ULONG hps, LONG lLineJoin) {
    (void)hps; (void)lLineJoin;
    return TRUE;
}

/* GpiSetLineType (#530) */
BOOL32 CDECL os2_GpiSetLineType(ULONG hps, LONG lLineType) {
    (void)hps; (void)lLineType;
    return TRUE;
}

/* GpiSetLineWidth (#531) */
BOOL32 CDECL os2_GpiSetLineWidth(ULONG hps, LONG fxLineWidth) {
    (void)hps; (void)fxLineWidth;
    return TRUE;
}

/* GpiSetLineWidthGeom (#532) */
BOOL32 CDECL os2_GpiSetLineWidthGeom(ULONG hps, LONG lLineWidth) {
    (void)hps; (void)lLineWidth;
    return TRUE;
}


/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Gpi32SetColor(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetColor(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32Move(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiMove(args[0], (POS2_POINTL)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Gpi32Line(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiLine(args[0], (POS2_POINTL)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Gpi32CharStringAt(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiCharStringAt(args[0], (POS2_POINTL)(uintptr_t)args[1],
                                         (LONG)args[2], (const char *)(uintptr_t)args[3]);
}

uint32_t os2_Gpi32CreateRegion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_GpiCreateRegion(args[0], (LONG)args[1], (POS2_RECTL)(uintptr_t)args[2]);
}

uint32_t os2_Gpi32QueryRegionRects(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_GpiQueryRegionRects(args[0], args[1], (POS2_RECTL)(uintptr_t)args[2],
                                   (POS2_RGNRECT)(uintptr_t)args[3], (POS2_RECTL)(uintptr_t)args[4]);
}

uint32_t os2_Gpi32DestroyRegion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_GpiDestroyRegion(args[0], args[1]);
}

uint32_t CDECL os2_Gpi32Box(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiBox(args[0], (LONG)args[1], (POS2_POINTL)(uintptr_t)args[2],
                                (LONG)args[3], (LONG)args[4]);
}

uint32_t CDECL os2_Gpi32CloseSegment(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiCloseSegment(args[0]);
}

uint32_t CDECL os2_Gpi32DeleteSegments(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiDeleteSegments(args[0], (LONG)args[1], (LONG)args[2]);
}

uint32_t CDECL os2_Gpi32PaintRegion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiPaintRegion(args[0], args[1]);
}

uint32_t CDECL os2_Gpi32PointArc(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiPointArc(args[0], (POS2_POINTL)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Gpi32GetCharDirection(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiGetCharDirection(args[0]);
}

uint32_t CDECL os2_Gpi32SetLineEnd(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetLineEnd(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32SetLineJoin(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetLineJoin(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32SetLineType(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetLineType(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32SetLineWidth(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetLineWidth(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32SetLineWidthGeom(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiSetLineWidthGeom(args[0], (LONG)args[1]);
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_CONTEXT)
 * ========================================================================= */

/* Gpi16CloseSegment (Ord 46) -> 4 bytes */
uint16_t CDECL os2_Gpi16CloseSegment(CPU286_Context *ctx) {
    uint32_t hps = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiCloseSegment(hps) ? 1 : 0;
}

/* Gpi16DeleteSegments (Ord 47) -> 12 bytes */
uint16_t CDECL os2_Gpi16DeleteSegments(CPU286_Context *ctx) {
    uint32_t hps           = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    int32_t  lFirstSegment = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lLastSegment  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiDeleteSegments(hps, (LONG)lFirstSegment, (LONG)lLastSegment) ? 1 : 0;
}

/* Gpi16SetLineType (Ord 116) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetLineType(CPU286_Context *ctx) {
    uint32_t hps       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lLineType = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetLineType(hps, (LONG)lLineType) ? 1 : 0;
}

/* Gpi16SetLineWidth (Ord 118) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetLineWidth(CPU286_Context *ctx) {
    uint32_t hps         = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  fxLineWidth = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetLineWidth(hps, (LONG)fxLineWidth) ? 1 : 0;
}

/* Gpi16SetLineWidthGeom (Ord 120) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetLineWidthGeom(CPU286_Context *ctx) {
    uint32_t hps        = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lLineWidth = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetLineWidthGeom(hps, (LONG)lLineWidth) ? 1 : 0;
}

/* Gpi16SetLineEnd (Ord 122) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetLineEnd(CPU286_Context *ctx) {
    uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lLineEnd = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetLineEnd(hps, (LONG)lLineEnd) ? 1 : 0;
}

/* Gpi16SetLineJoin (Ord 124) -> 8 bytes */
uint16_t CDECL os2_Gpi16SetLineJoin(CPU286_Context *ctx) {
    uint32_t hps       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lLineJoin = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiSetLineJoin(hps, (LONG)lLineJoin) ? 1 : 0;
}

/* Gpi16Box (Ord 131) -> 20 bytes */
uint32_t CDECL os2_Gpi16Box(CPU286_Context *ctx) {
    uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    int32_t  lControl = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t pt_sel   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t pt_off   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    int32_t  lHRound  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lVRound  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_POINTL pptl  = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_GpiBox(hps, (LONG)lControl, pptl, (LONG)lHRound, (LONG)lVRound));
}

/* Gpi16PointArc (Ord 136) -> 8 bytes */
uint32_t CDECL os2_Gpi16PointArc(CPU286_Context *ctx) {
    uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pt_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pt_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_POINTL pptl = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_GpiPointArc(hps, pptl));
}

/* Gpi16QueryCharDirection (Ord 177) -> 4 bytes */
uint32_t CDECL os2_Gpi16GetCharDirection(CPU286_Context *ctx) {
    uint32_t hps = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_GpiGetCharDirection(hps));
}

/* Gpi16CreateRegion (Ord 208) -> 10 bytes:
 * HRGN APIENTRY GpiCreateRegion(HPS hps, SHORT cRectangles, PRECTL arclRectangles) */
uint32_t CDECL os2_Gpi16CreateRegion(CPU286_Context *ctx) {
    uint32_t hps         = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cRectangles = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rc_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rc_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_RECTL arcl      = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_GpiCreateRegion(hps, (LONG)cRectangles, arcl));
}

/* Gpi16DestroyRegion (Ord 210) -> 8 bytes */
uint16_t CDECL os2_Gpi16DestroyRegion(CPU286_Context *ctx) {
    uint32_t hps  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hrgn = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiDestroyRegion(hps, hrgn) ? 1 : 0;
}

/* Gpi16PaintRegion (Ord 224) -> 8 bytes */
uint32_t CDECL os2_Gpi16PaintRegion(CPU286_Context *ctx) {
    uint32_t hps  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hrgn = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_GpiPaintRegion(hps, hrgn));
}

/* Gpi16QueryRegionRects (Ord 217) -> 20 bytes */
uint16_t CDECL os2_Gpi16QueryRegionRects(CPU286_Context *ctx) {
    uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t hrgn     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t bnd_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t bnd_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t ctl_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t ctl_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rct_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rct_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_RECTL prclBound     = (bnd_sel || bnd_off) ? (POS2_RECTL)mode16to32(bnd_sel, bnd_off)   : NULL;
    POS2_RGNRECT prgnControl = (ctl_sel || ctl_off) ? (POS2_RGNRECT)mode16to32(ctl_sel, ctl_off) : NULL;
    POS2_RECTL prclRect      = (rct_sel || rct_off) ? (POS2_RECTL)mode16to32(rct_sel, rct_off)   : NULL;
    return os2_GpiQueryRegionRects(hps, hrgn, prclBound, prgnControl, prclRect) ? 1 : 0;
}
