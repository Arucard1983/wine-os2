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

typedef struct _OS2_FATTRS {
    USHORT usRecordLength;
    USHORT fsSelection;
    LONG   lMatch;
    CHAR   szFacename[32];
    USHORT idRegistry;
    USHORT usCodePage;
    LONG   lMaxBaselineExt;
    LONG   lAveCharWidth;
    USHORT fsType;
    USHORT fsFontUse;
} OS2_FATTRS, *POS2_FATTRS;

typedef struct _OS2_SIZEF {
    LONG cx; /* FIXED 16.16 */
    LONG cy; /* FIXED 16.16 */
} OS2_SIZEF, *POS2_SIZEF;

typedef struct _OS2_ARCPARAMS {
    LONG lP;
    LONG lQ;
    LONG lR;
    LONG lS;
} OS2_ARCPARAMS, *POS2_ARCPARAMS;

typedef struct _OS2_CHARBUNDLE {
    LONG   lColor;
    LONG   lBackColor;
    USHORT usMixMode;
    USHORT usBackMixMode;
    USHORT usSet;
    USHORT usPrecision;
    OS2_SIZEF sizfxCell;
    LONG   ptlAngle_x;
    LONG   ptlAngle_y;
    LONG   ptlShear_x;
    LONG   ptlShear_y;
    USHORT usDirection;
    USHORT usTextAlign;
    LONG   fxExtra;
    LONG   fxBreakExtra;
} OS2_CHARBUNDLE, *POS2_CHARBUNDLE;

typedef struct _OS2_LINEBUNDLE {
    LONG   lColor;
    LONG   lBackColor;
    USHORT usMixMode;
    USHORT usBackMixMode;
    LONG   fxWidth;
    LONG   lGeomWidth;
    USHORT usType;
    USHORT usEnd;
    USHORT usJoin;
    USHORT usReserved;
} OS2_LINEBUNDLE, *POS2_LINEBUNDLE;

typedef struct _OS2_AREABUNDLE {
    LONG   lColor;
    LONG   lBackColor;
    USHORT usMixMode;
    USHORT usBackMixMode;
    USHORT usSet;
    USHORT usSymbol;
    LONG   ptlRefPoint_x;
    LONG   ptlRefPoint_y;
} OS2_AREABUNDLE, *POS2_AREABUNDLE;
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

/* Tabela simples de fontes lógicas por lcid */
#define MAX_GPI_FONTS 64
static struct {
    LONG  lcid;
    HFONT hFont;
} g_gpi_fonts[MAX_GPI_FONTS];

/* Parâmetros de arco por HDC */
static OS2_ARCPARAMS g_arc_params = { 1, 1, 0, 0 };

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

    HBRUSH hBrush = CreateSolidBrush(cr);
    HBRUSH hOldBrush = (HBRUSH)SelectObject(hdc, hBrush);
    if (hOldBrush && hOldBrush != GetStockObject(WHITE_BRUSH) && hOldBrush != GetStockObject(BLACK_BRUSH)) {
        DeleteObject(hOldBrush);
    }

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

/* GpiBeginElement (#352 / 16-bit #70) */
BOOL32 CDECL os2_GpiBeginElement(ULONG hps, LONG lType, const char *pszDesc) {
    (void)hps; (void)lType; (void)pszDesc;
    return TRUE;
}

/* GpiCreateLogFont (#368 / 16-bit #154) -> retorna FONT_MATCH (2) */
LONG CDECL os2_GpiCreateLogFont(ULONG hps, PVOID pName, LONG lcid, POS2_FATTRS pfat) {
    (void)hps; (void)pName;
    if (!pfat || lcid <= 0 || lcid >= MAX_GPI_FONTS) return 0; /* GPI_ERROR */

    int height = (pfat->lMaxBaselineExt > 0) ? (int)pfat->lMaxBaselineExt : 14;
    int width  = (pfat->lAveCharWidth > 0)   ? (int)pfat->lAveCharWidth   : 0;
    int weight = (pfat->fsSelection & 0x0020U) ? FW_BOLD : FW_NORMAL; /* FATTR_SEL_BOLD */
    BOOL italic = (pfat->fsSelection & 0x0001U) ? TRUE : FALSE;       /* FATTR_SEL_ITALIC */
    BOOL under  = (pfat->fsSelection & 0x0002U) ? TRUE : FALSE;       /* FATTR_SEL_UNDERSCORE */
    BOOL strike = (pfat->fsSelection & 0x0004U) ? TRUE : FALSE;       /* FATTR_SEL_STRIKEOUT */

    const char *face = (pfat->szFacename[0] != '\0') ? pfat->szFacename : "System";
    if (_stricmp(face, "Helv") == 0 || _stricmp(face, "Helvetica") == 0) face = "Arial";
    else if (_stricmp(face, "Tms Rmn") == 0 || _stricmp(face, "Times") == 0) face = "Times New Roman";
    else if (_stricmp(face, "System Monospaced") == 0) face = "Courier New";

    HFONT hf = CreateFontA(
        -height, width, 0, 0, weight, italic, under, strike,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face
    );
    if (!hf) return 0;

    if (g_gpi_fonts[lcid].hFont) {
        DeleteObject(g_gpi_fonts[lcid].hFont);
    }
    g_gpi_fonts[lcid].lcid  = lcid;
    g_gpi_fonts[lcid].hFont = hf;
    return 2; /* FONT_MATCH */
}

/* GpiSetCharSet (#513 / 16-bit #168) */
BOOL32 CDECL os2_GpiSetCharSet(ULONG hps, LONG lcid) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc) return FALSE;
    if (lcid == 0) {
        SelectObject(hdc, GetStockObject(SYSTEM_FONT));
        return TRUE;
    }
    if (lcid > 0 && lcid < MAX_GPI_FONTS && g_gpi_fonts[lcid].hFont) {
        SelectObject(hdc, g_gpi_fonts[lcid].hFont);
        return TRUE;
    }
    return TRUE;
}

/* GpiSetCharBox (#510 / 16-bit #170) */
BOOL32 CDECL os2_GpiSetCharBox(ULONG hps, POS2_SIZEF psizfxBox) {
    (void)hps; (void)psizfxBox;
    return TRUE;
}

/* GpiCharString (#358 / 16-bit #180) -> escreve na posição atual (Current Position) */
LONG CDECL os2_GpiCharString(ULONG hps, LONG lCount, const char *pchString) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc || !pchString || lCount <= 0) return 0;

    char oem_buf[1024], ansi_buf[1024];
    int len = (lCount < (LONG)sizeof(oem_buf) - 1) ? (int)lCount : (int)sizeof(oem_buf) - 1;
    memcpy(oem_buf, pchString, (size_t)len);
    oem_buf[len] = '\0';
    OemToCharBuffA(oem_buf, ansi_buf, (DWORD)len);
    ansi_buf[len] = '\0';

    POINT pt;
    GetCurrentPositionEx(hdc, &pt);

    int old_bk = SetBkMode(hdc, TRANSPARENT);
    UINT old_align = SetTextAlign(hdc, TA_LEFT | TA_BASELINE | TA_NOUPDATECP);
    TextOutA(hdc, pt.x, pt.y, ansi_buf, len);
    SetTextAlign(hdc, old_align);
    SetBkMode(hdc, old_bk);

    SIZE sz = {0};
    if (GetTextExtentPoint32A(hdc, ansi_buf, len, &sz)) {
        MoveToEx(hdc, pt.x + sz.cx, pt.y, NULL);
    }
    return 2; /* GPI_OK */
}

/* GpiSetArcParams (#502 / 16-bit #134) */
BOOL32 CDECL os2_GpiSetArcParams(ULONG hps, POS2_ARCPARAMS parcp) {
    (void)hps;
    if (!parcp) return FALSE;
    g_arc_params = *parcp;
    return TRUE;
}

/* GpiFullArc (#393 / 16-bit #137) -> lControl: DRO_FILL (1), DRO_OUTLINE (2), DRO_OUTLINEFILL (3); fxMultiplier: FIXED 16.16 */
LONG CDECL os2_GpiFullArc(ULONG hps, LONG lControl, LONG fxMultiplier) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc) return 0;

    POINT pt;
    GetCurrentPositionEx(hdc, &pt);

    double mult = (double)fxMultiplier / 65536.0;
    if (mult <= 0.0) mult = 1.0;

    int rx = (int)(abs((int)g_arc_params.lP) * mult + 0.5);
    int ry = (int)(abs((int)g_arc_params.lQ) * mult + 0.5);
    if (rx <= 0) rx = 1;
    if (ry <= 0) ry = 1;

    HGDIOBJ old_brush = NULL;
    HGDIOBJ old_pen   = NULL;

    if (lControl == 2) { /* DRO_OUTLINE -> sem preenchimento */
        old_brush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    } else if (lControl == 1) { /* DRO_FILL -> sem contorno */
        old_pen = SelectObject(hdc, GetStockObject(NULL_PEN));
    }

    Ellipse(hdc, pt.x - rx, pt.y - ry, pt.x + rx, pt.y + ry);

    if (old_brush) SelectObject(hdc, old_brush);
    if (old_pen)   SelectObject(hdc, old_pen);
    return 2; /* GPI_OK */
}

/* Shared state between GpiBeginArea / GpiEndArea */
static ULONG g_area_options = 0;

/* GpiBeginArea (#326 / 16-bit #150) */
BOOL32 CDECL os2_GpiBeginArea(ULONG hps, ULONG flOptions) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc) return FALSE;

    g_area_options = flOptions;
    /* BA_WINDING = 0x0002, BA_ALTERNATE = 0x0000 */
    SetPolyFillMode(hdc, (flOptions & 0x0002U) ? WINDING : ALTERNATE);
    return BeginPath(hdc) ? TRUE : FALSE;
}

/* GpiEndArea (#385 / 16-bit #151) - versão corrigida */
LONG CDECL os2_GpiEndArea(ULONG hps) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc) return 0;

    if (!EndPath(hdc)) return 0;

    /* BA_BOUNDARY = 0x0001 */
    if (g_area_options & 0x0001U) {
        StrokeAndFillPath(hdc);
    } else {
        FillPath(hdc);
    }
    return 2; /* GPI_OK */
}

/* GpiSetAttrs (#588 / 16-bit #97) -> flPrimType: PRIM_LINE(1), PRIM_CHAR(2), PRIM_MARKER(3), PRIM_AREA(4), PRIM_IMAGE(5) */
BOOL32 CDECL os2_GpiSetAttrs(ULONG hps, LONG lPrimType, ULONG flAttrMask, ULONG flDefMask, PVOID ppbunAttrs) {
    HDC hdc = (HDC)(uintptr_t)hps;
    if (!hdc || !ppbunAttrs) return FALSE;
    (void)flDefMask;

    /* Helper inline de conversão CLR_* -> COLORREF */
    #define map_os2_color(c) ( \
        ((c) == -2 || (c) == 0 || (c) == 7) ? RGB(255,255,255) : \
        ((c) == -1 || (c) == 1)             ? RGB(0,0,0) : \
        ((c) == 2)  ? RGB(0,0,128)   : ((c) == 3)  ? RGB(128,0,0) : \
        ((c) == 4)  ? RGB(255,0,255) : ((c) == 5)  ? RGB(0,128,0) : \
        ((c) == 6)  ? RGB(0,128,128) : ((c) == 8)  ? RGB(128,128,128) : \
        ((c) == 9)  ? RGB(0,0,255)   : ((c) == 10) ? RGB(255,0,0) : \
        ((c) == 11) ? RGB(128,0,128) : ((c) == 12) ? RGB(0,255,0) : \
        ((c) == 13) ? RGB(0,255,255) : ((c) == 14) ? RGB(128,128,0) : \
        ((c) == 15) ? RGB(192,192,192) : RGB(((c)>>16)&0xFF, ((c)>>8)&0xFF, (c)&0xFF) )

    if (lPrimType == 1) { /* PRIM_LINE */
        POS2_LINEBUNDLE plb = (POS2_LINEBUNDLE)ppbunAttrs;
        if (flAttrMask & 0x0001U) { /* LBB_COLOR */
            HPEN hp = CreatePen(PS_SOLID, 1, map_os2_color(plb->lColor));
            HGDIOBJ old = SelectObject(hdc, hp);
            if (old) DeleteObject(old);
        }
    } else if (lPrimType == 2) { /* PRIM_CHAR */
        POS2_CHARBUNDLE pcb = (POS2_CHARBUNDLE)ppbunAttrs;
        if (flAttrMask & 0x0001U) SetTextColor(hdc, map_os2_color(pcb->lColor));     /* CBB_COLOR */
        if (flAttrMask & 0x0002U) SetBkColor(hdc, map_os2_color(pcb->lBackColor));   /* CBB_BACK_COLOR */
        if (flAttrMask & 0x0010U) os2_GpiSetCharSet(hps, pcb->usSet);          /* CBB_SET */
    } else if (lPrimType == 4) { /* PRIM_AREA */
        POS2_AREABUNDLE pab = (POS2_AREABUNDLE)ppbunAttrs;
        if (flAttrMask & 0x0001U) { /* ABB_COLOR */
            HBRUSH hb = CreateSolidBrush(map_os2_color(pab->lColor));
            HGDIOBJ old = SelectObject(hdc, hb);
            if (old) DeleteObject(old);
        }
    }
    #undef map_os2_color
    return TRUE;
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

uint32_t CDECL os2_Gpi32BeginElement(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiBeginElement(args[0], (LONG)args[1], (const char *)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Gpi32CharString(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiCharString(args[0], (LONG)args[1], (const char *)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Gpi32CreateLogFont(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiCreateLogFont(args[0], (PVOID)(uintptr_t)args[1], (LONG)args[2], (POS2_FATTRS)(uintptr_t)args[3]);
}

uint32_t CDECL os2_Gpi32BeginArea(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiBeginArea(args[0], args[1]);
}

uint32_t CDECL os2_Gpi32EndArea(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiEndArea(args[0]);
}

uint32_t CDECL os2_Gpi32FullArc(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiFullArc(args[0], (LONG)args[1], (LONG)args[2]);
}

uint32_t CDECL os2_Gpi32SetArcParams(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return (uint32_t)os2_GpiSetArcParams(args[0], (POS2_ARCPARAMS)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Gpi32SetCharBox(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return (uint32_t)os2_GpiSetCharBox(args[0], (POS2_SIZEF)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Gpi32SetCharSet(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return (uint32_t)os2_GpiSetCharSet(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Gpi32SetAttrs(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return (uint32_t)os2_GpiSetAttrs(args[0], (LONG)args[1], args[2], args[3], (PVOID)(uintptr_t)args[4]);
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

/* Gpi16BeginElement (Ord 70) -> 12 bytes: (HPS hps, LONG lType, PSZ pszDesc) */
uint16_t CDECL os2_Gpi16BeginElement(CPU286_Context *ctx) {
uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
int32_t  lType    = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t desc_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t desc_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
const char *psz   = (desc_sel || desc_off) ? (const char *)mode16to32(desc_sel, desc_off) : NULL;
return os2_GpiBeginElement(hps, (LONG)lType, psz) ? 1 : 0;
}

/* Gpi16SetAttrs (Ord 97) -> 18 bytes: (HPS hps, SHORT lPrimType, ULONG flAttrMask, ULONG flDefMask, PBUNDLE ppbunAttrs) */
uint16_t CDECL os2_Gpi16SetAttrs(CPU286_Context *ctx) {
uint32_t hps       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 14);
int16_t  lPrimType = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 12);
uint32_t flAttr    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
uint32_t flDef     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t bun_sel   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t bun_off   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
PVOID pbun         = (bun_sel || bun_off) ? mode16to32(bun_sel, bun_off) : NULL;
return os2_GpiSetAttrs(hps, (LONG)lPrimType, flAttr, flDef, pbun) ? 1 : 0;
}

/* Gpi16SetArcParams (Ord 134) -> 8 bytes: (HPS hps, PARCPARAMS parcp) */
uint16_t CDECL os2_Gpi16SetArcParams(CPU286_Context *ctx) {
uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t arc_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t arc_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
POS2_ARCPARAMS parcp = (arc_sel || arc_off) ? (POS2_ARCPARAMS)mode16to32(arc_sel, arc_off) : NULL;
return os2_GpiSetArcParams(hps, parcp) ? 1 : 0;
}

/* Gpi16FullArc (Ord 137) -> 10 bytes: (HPS hps, SHORT lControl, FIXED fxMultiplier) */
uint16_t CDECL os2_Gpi16FullArc(CPU286_Context *ctx) {
uint32_t hps          = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
int16_t  lControl     = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
int32_t  fxMultiplier = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
return (uint16_t)os2_GpiFullArc(hps, (LONG)lControl, (LONG)fxMultiplier);
}

uint16_t CDECL os2_Gpi16BeginArea(CPU286_Context *ctx) {
    uint32_t hps       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t flOptions = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_GpiBeginArea(hps, flOptions) ? 1 : 0;
}

/* Gpi16EndArea (Ord 151) -> 4 bytes: (HPS hps) */
uint16_t CDECL os2_Gpi16EndArea(CPU286_Context *ctx) {
uint32_t hps = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
return (uint16_t)os2_GpiEndArea(hps);
}

/* Gpi16CreateLogFont (Ord 154) -> 14 bytes: (HPS hps, PSTR8 pName, SHORT lcid, PFATTRS pfat) */
uint16_t CDECL os2_Gpi16CreateLogFont(CPU286_Context *ctx) {
uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
uint16_t nam_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
uint16_t nam_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
int16_t  lcid     = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t fat_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t fat_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
PVOID pName       = (nam_sel || nam_off) ? mode16to32(nam_sel, nam_off) : NULL;
POS2_FATTRS pfat  = (fat_sel || fat_off) ? (POS2_FATTRS)mode16to32(fat_sel, fat_off) : NULL;
return (uint16_t)os2_GpiCreateLogFont(hps, pName, (LONG)lcid, pfat);
}

/* Gpi16SetCharSet (Ord 168) -> 6 bytes: (HPS hps, SHORT lcid) */
uint16_t CDECL os2_Gpi16SetCharSet(CPU286_Context *ctx) {
uint32_t hps  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
int16_t  lcid = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
return os2_GpiSetCharSet(hps, (LONG)lcid) ? 1 : 0;
}

/* Gpi16SetCharBox (Ord 170) -> 8 bytes: (HPS hps, PSIZEF psizfxBox) */
uint16_t CDECL os2_Gpi16SetCharBox(CPU286_Context *ctx) {
uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t box_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t box_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
POS2_SIZEF pbox  = (box_sel || box_off) ? (POS2_SIZEF)mode16to32(box_sel, box_off) : NULL;
return os2_GpiSetCharBox(hps, pbox) ? 1 : 0;
}

/* Gpi16CharString (Ord 180) -> 12 bytes: (HPS hps, LONG lCount, PCH pchString) */
uint16_t CDECL os2_Gpi16CharString(CPU286_Context *ctx) {
uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
int32_t  lCount  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t str_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t str_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
const char *psz  = (str_sel || str_off) ? (const char *)mode16to32(str_sel, str_off) : NULL;
return (uint16_t)os2_GpiCharString(hps, (LONG)lCount, psz);
}