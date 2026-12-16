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
#pragma pack(pop)

/* Converte coordenada Y do OS/2 (baixo->cima) para Win32 GDI (cima->baixo) */
static inline int os2_y_to_gdi(HDC hdc, LONG os2_y) {
    HWND hwnd = WindowFromDC(hdc);
    RECT rc;
    if (hwnd && GetClientRect(hwnd, &rc)) {
        return (rc.bottom - rc.top) - (int)os2_y;
    }
    return (int)os2_y;
}

/* Mapeia índices de cores padrão do OS/2 PM (CLR_*) para COLORREF Win32 */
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
            /* Modo RGB direto (GpiCreateLogColorTable LCOLF_RGB) */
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
