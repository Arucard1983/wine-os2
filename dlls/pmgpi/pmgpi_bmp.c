/*
 *  pmgpi_bmp.c - OS/2 32-bit GPI Bitmap Resource Loader
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

#define OS2_RT_BITMAP 2

typedef const void* (CDECL *PFN_wineos2_find_lx_resource)(uint16_t type, uint16_t id, uint32_t *out_size);

/* GpiLoadBitmap (#399) */
ULONG CDECL os2_GpiLoadBitmap(ULONG hps, ULONG hmod, ULONG idBitmap, LONG lWidth, LONG lHeight) {
    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_find_lx_resource pfnFindRsrc;
    uint32_t rsrc_size = 0;
    const uint8_t *base;

    pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    base = pfnFindRsrc
        ? (const uint8_t *)pfnFindRsrc(OS2_RT_BITMAP, (uint16_t)idBitmap, &rsrc_size)
        : NULL;

    printf("[PMGPI] GpiLoadBitmap hps=0x%08X id=%u rsrc=%p size=%u\n",
           hps, idBitmap, base, rsrc_size);
    fflush(stdout);

    if (!base || rsrc_size < 26) return 0;

    /* On OS/2 RT_BITMAP, the resource includes BITMAPFILEHEADER ('BM') at beginning */
    const uint8_t *dib_ptr = base;
    const uint8_t *bits_ptr = NULL;

    if (base[0] == 'B' && base[1] == 'M') {
        uint32_t offBits = *(const uint32_t *)(base + 10);
        uint32_t hdr_size = *(const uint32_t *)(base + 2);
        /* On OS/2 BITMAPFILEHEADER (14 bytes),  DIB start with base + 14;
           in BITMAPFILEHEADER2 (40 bytes), since DIB begins with base + 14 (due to cbSize been inside!) */
        dib_ptr  = base + 14;
        bits_ptr = (offBits < rsrc_size) ? (base + offBits) : NULL;
        (void)hdr_size;
    }

    HDC hdc = hps ? (HDC)(uintptr_t)hps : GetDC(NULL);
    HBITMAP hbm = NULL;

    if (bits_ptr) {
        hbm = CreateDIBitmap(hdc,
                             (const BITMAPINFOHEADER *)dib_ptr,
                             CBM_INIT,
                             bits_ptr,
                             (const BITMAPINFO *)dib_ptr,
                             DIB_RGB_COLORS);
    }

    if (!hps && hdc) ReleaseDC(NULL, hdc);

    printf("[PMGPI] GpiLoadBitmap -> hbm=0x%08X\n", (ULONG)(uintptr_t)hbm);
    fflush(stdout);
    return (ULONG)(uintptr_t)hbm;
}

/* GpiDeleteBitmap (#377) */
BOOL32 CDECL os2_GpiDeleteBitmap(ULONG hbm) {
    if (!hbm) return FALSE;
    return DeleteObject((HGDIOBJ)(uintptr_t)hbm) ? TRUE : FALSE;
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Gpi32LoadBitmap(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiLoadBitmap(args[0], args[1], args[2], (LONG)args[3], (LONG)args[4]);
}

uint32_t CDECL os2_Gpi32DeleteBitmap(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_GpiDeleteBitmap(args[0]);
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Gpi16LoadBitmap (Ordinal 399 em OS/2 1.x PMGPI)
 * HBITMAP APIENTRY GpiLoadBitmap(HPS hps, HMODULE hmod, USHORT idBitmap, LONG lWidth, LONG lHeight)
 * Parameter total size: 4 + 2 + 2 + 4 + 4 = 16 bytes */
uint32_t CDECL os2_Gpi16LoadBitmap(CPU286_Context *ctx) {
    uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t hmod     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t idBitmap = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    int32_t  lWidth   = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lHeight  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);

    ULONG hbm = os2_GpiLoadBitmap(hps, (ULONG)hmod, (ULONG)idBitmap, (LONG)lWidth, (LONG)lHeight);
    return cpu286_ret32(ctx, (uint32_t)hbm);
}


/*
 * Gpi16DeleteBitmap (Ordinal 119 em OS/2 1.x PMGPI)
 * BOOL APIENTRY GpiDeleteBitmap(HBITMAP hbm)
 * Parameter total size: 4 bytes
 */
uint16_t CDECL os2_Gpi16DeleteBitmap(CPU286_Context *ctx) {
    uint32_t hbm = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);

    return os2_GpiDeleteBitmap(hbm) ? 1 : 0;
}
