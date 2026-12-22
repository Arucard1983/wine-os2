/*
 *  dive_main.c - OS/2 DIVE Subsystem over Direct3D 9 (Hardware Color & Upscaling)
 *  Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_386cpu.h"
#include "dive.h"

typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);
typedef IDirect3D9* (WINAPI *PFN_Direct3DCreate9)(UINT SDKVersion);

/* Mapa de conversão PM HWND -> Win32 HWND (exposto pelo pmwin.dll ou lookup direto) */
extern HWND CDECL os2_pm_get_win32_hwnd(ULONG pm_hwnd) __attribute__((weak));

#define MAX_DIVE_BUFFERS 16

typedef struct {
    BOOL     in_use;
    ULONG    fccFormat;
    ULONG    width;
    ULONG    height;
    ULONG    stride;
    uint8_t* pixels;
} DIVE_BUFFER;

typedef struct {
    BOOL               active;
    HWND               hwnd;
    IDirect3D9*        d3d;
    IDirect3DDevice9*  dev;
    IDirect3DTexture9* tex;
    ULONG              tex_w;
    ULONG              tex_h;
    uint32_t           palette[256]; /* Lookup Table BGRA8 para jogos 8-bit */
    SETUP_BLITTER      blitter;
    DIVE_BUFFER        buffers[MAX_DIVE_BUFFERS];
    BOOL               bilinear_upscale;
} DIVE_INSTANCE;

static DIVE_INSTANCE g_dive = { 0 };

/* Inicializa a paleta padrão VGA caso o jogo desenhe antes de chamar DiveSetSourcePalette */
static void init_default_palette(uint32_t* pal) {
    for (int i = 0; i < 256; i++) {
        pal[i] = 0xFF000000U | (i << 16) | (i << 8) | i;
    }
}

/* Inicializa/Recria a textura dinâmica D3D9 conforme a resolução do jogo */
static BOOL ensure_d3d_texture(DIVE_INSTANCE* inst, ULONG w, ULONG h) {
    if (!inst->dev || w == 0 || h == 0) return FALSE;
    if (inst->tex && inst->tex_w == w && inst->tex_h == h) return TRUE;

    if (inst->tex) {
        IDirect3DTexture9_Release(inst->tex);
        inst->tex = NULL;
    }

    HRESULT hr = IDirect3DDevice9_CreateTexture(
        inst->dev, w, h, 1, D3DUSAGE_DYNAMIC, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &inst->tex, NULL
    );
    if (FAILED(hr)) return FALSE;

    inst->tex_w = w;
    inst->tex_h = h;
    return TRUE;
}

/* =========================================================================
 * DIVE CORE APIs
 * ========================================================================= */

ULONG CDECL os2_DiveQueryCaps(PDIVE_CAPS pDiveCaps, ULONG ulPlane) {
    if (!pDiveCaps || pDiveCaps->ulStructLen < 32) {
        return DIVE_ERR_INVALID_PARAMETER;
    }

    int scr_w = GetSystemMetrics(SM_CXSCREEN);
    int scr_h = GetSystemMetrics(SM_CYSCREEN);
    if (scr_w <= 0) scr_w = 1024;
    if (scr_h <= 0) scr_h = 768;

    pDiveCaps->ulPlaneEncoding        = FOURCC_BGR4;
    pDiveCaps->fScreenDirect          = TRUE;
    pDiveCaps->fBankSwitched          = FALSE;
    pDiveCaps->ulDepth                = 32;
    pDiveCaps->ulHorizontalResolution = (ULONG)scr_w;
    pDiveCaps->ulVerticalResolution   = (ULONG)scr_h;
    pDiveCaps->ulScanLineBytes        = (ULONG)(scr_w * 4);
    pDiveCaps->fccColorEncoding       = FOURCC_LUT8; /* Anuncia suporte nativo a 256 cores */
    pDiveCaps->ulApertureSize         = 64 * 1024 * 1024; /* 64 MB VRAM */
    pDiveCaps->ulInputFormats         = 4;
    pDiveCaps->ulOutputFormats        = 1;

    if (pDiveCaps->pFormatData && pDiveCaps->ulInputFormats >= 4) {
        ULONG* fmts = (ULONG*)pDiveCaps->pFormatData;
        fmts[0] = FOURCC_LUT8;
        fmts[1] = FOURCC_R565;
        fmts[2] = FOURCC_BGR3;
        fmts[3] = FOURCC_BGR4;
    }

    printf("[DIVE] DiveQueryCaps -> %dx%d 32bpp (LUT8/R565/BGR4 Hardware Upscaling Ready)\n", scr_w, scr_h);
    fflush(stdout);
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveOpen(PULONG phDiveInst, BOOL32 fNonScreenInstance, PVOID pWindowObject) {
    if (!phDiveInst) return DIVE_ERR_INVALID_PARAMETER;

    memset(&g_dive, 0, sizeof(g_dive));
    init_default_palette(g_dive.palette);
    g_dive.bilinear_upscale = TRUE; /* Ativa upscaling suave por hardware */

    /* Obtém a janela ativa da thread (criada pelo WinCreateStdWindow do jogo) */
    HWND target_hwnd = GetActiveWindow();
    if (!target_hwnd) target_hwnd = GetForegroundWindow();
    if (!target_hwnd) target_hwnd = GetDesktopWindow();
    g_dive.hwnd = target_hwnd;

    HMODULE hD3D9 = LoadLibraryA("d3d9.dll");
    if (hD3D9) {
        PFN_Direct3DCreate9 pfnCreate9 = (PFN_Direct3DCreate9)GetProcAddress(hD3D9, "Direct3DCreate9");
        if (pfnCreate9) {
            g_dive.d3d = pfnCreate9(D3D_SDK_VERSION);
        }
    }

    if (g_dive.d3d) {
        D3DPRESENT_PARAMETERS pp = { 0 };
        pp.Windowed         = TRUE;
        pp.SwapEffect       = D3DSWAPEFFECT_DISCARD;
        pp.hDeviceWindow    = g_dive.hwnd;
        pp.BackBufferFormat = D3DFMT_UNKNOWN;
        pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

        HRESULT hr = IDirect3D9_CreateDevice(
            g_dive.d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, g_dive.hwnd,
            D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &pp, &g_dive.dev
        );
        if (FAILED(hr)) {
            printf("[DIVE] Warning: CreateDevice failed (0x%08lX), running in headless buffer mode.\n", (unsigned long)hr);
        } else {
            printf("[DIVE] Direct3D 9 Hardware Device created on HWND=%p!\n", g_dive.hwnd);
        }
    }

    g_dive.active = TRUE;
    *phDiveInst = 1;
    fflush(stdout);
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveClose(ULONG hDiveInst) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;

    for (int i = 0; i < MAX_DIVE_BUFFERS; i++) {
        if (g_dive.buffers[i].in_use && g_dive.buffers[i].pixels) {
            HeapFree(GetProcessHeap(), 0, g_dive.buffers[i].pixels);
        }
    }
    if (g_dive.tex) IDirect3DTexture9_Release(g_dive.tex);
    if (g_dive.dev) IDirect3DDevice9_Release(g_dive.dev);
    if (g_dive.d3d) IDirect3D9_Release(g_dive.d3d);

    memset(&g_dive, 0, sizeof(g_dive));
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveAllocImageBuffer(ULONG hDiveInst, PULONG pulBufferNumber, ULONG fccColorSpace,
                                     ULONG ulWidth, ULONG ulHeight, ULONG ulScanLineBytes, PBYTE pbImageBuffer) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (!pulBufferNumber || ulWidth == 0 || ulHeight == 0) return DIVE_ERR_INVALID_PARAMETER;

    int slot = -1;
    for (int i = 1; i < MAX_DIVE_BUFFERS; i++) {
        if (!g_dive.buffers[i].in_use) { slot = i; break; }
    }
    if (slot < 0) return DIVE_ERR_ALLOCATION_ERROR;

    ULONG bpp = 1;
    if (fccColorSpace == FOURCC_R565 || fccColorSpace == FOURCC_R555) bpp = 2;
    else if (fccColorSpace == FOURCC_BGR3) bpp = 3;
    else if (fccColorSpace == FOURCC_BGR4) bpp = 4;

    ULONG stride = (ulScanLineBytes > 0) ? ulScanLineBytes : ((ulWidth * bpp + 3) & ~3U);
    size_t total_bytes = (size_t)stride * ulHeight;

    uint8_t* mem = pbImageBuffer ? pbImageBuffer : (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total_bytes);
    if (!mem) return DIVE_ERR_ALLOCATION_ERROR;

    g_dive.buffers[slot].in_use    = TRUE;
    g_dive.buffers[slot].fccFormat = fccColorSpace;
    g_dive.buffers[slot].width     = ulWidth;
    g_dive.buffers[slot].height    = ulHeight;
    g_dive.buffers[slot].stride    = stride;
    g_dive.buffers[slot].pixels    = mem;

    *pulBufferNumber = (ULONG)slot;
    printf("[DIVE] AllocImageBuffer #%d: %lux%lu stride=%lu format=0x%08lX\n",
           slot, ulWidth, ulHeight, stride, fccColorSpace);
    fflush(stdout);
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveFreeImageBuffer(ULONG hDiveInst, ULONG ulBufferNumber) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (ulBufferNumber == 0 || ulBufferNumber >= MAX_DIVE_BUFFERS || !g_dive.buffers[ulBufferNumber].in_use)
        return DIVE_ERR_INVALID_BUFFER_NUMBER;

    if (g_dive.buffers[ulBufferNumber].pixels) {
        HeapFree(GetProcessHeap(), 0, g_dive.buffers[ulBufferNumber].pixels);
    }
    memset(&g_dive.buffers[ulBufferNumber], 0, sizeof(DIVE_BUFFER));
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveBeginImageBufferAccess(ULONG hDiveInst, ULONG ulBufferNumber,
                                           PBYTE* ppbImageBuffer, PULONG pulBufferScanLineBytes, PULONG pulBufferScanLines) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (ulBufferNumber == 0 || ulBufferNumber >= MAX_DIVE_BUFFERS || !g_dive.buffers[ulBufferNumber].in_use)
        return DIVE_ERR_INVALID_BUFFER_NUMBER;

    DIVE_BUFFER* buf = &g_dive.buffers[ulBufferNumber];
    if (ppbImageBuffer)          *ppbImageBuffer          = buf->pixels;
    if (pulBufferScanLineBytes)  *pulBufferScanLineBytes  = buf->stride;
    if (pulBufferScanLines)      *pulBufferScanLines      = buf->height;

    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveEndImageBufferAccess(ULONG hDiveInst, ULONG ulBufferNumber) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveSetSourcePalette(ULONG hDiveInst, ULONG ulStartIndex, ULONG ulNumEntries, PBYTE pbRGB2Palette) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (!pbRGB2Palette || ulStartIndex + ulNumEntries > 256) return DIVE_ERR_INVALID_PARAMETER;

    /* Formato RGB2 do OS/2: [bBlue, bGreen, bRed, fcOptions] (4 bytes por entrada) */
    for (ULONG i = 0; i < ulNumEntries; i++) {
        uint8_t b = pbRGB2Palette[i * 4 + 0];
        uint8_t g = pbRGB2Palette[i * 4 + 1];
        uint8_t r = pbRGB2Palette[i * 4 + 2];
        g_dive.palette[ulStartIndex + i] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
    return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveSetDestinationPalette(ULONG hDiveInst, ULONG ulStartIndex, ULONG ulNumEntries, PBYTE pbRGB2Palette) {
return DIVE_SUCCESS; /* With 32-bit TrueColor target do not need a palette */
}

ULONG CDECL os2_DiveSetupBlitter(ULONG hDiveInst, PSETUP_BLITTER pSetupBlitter) {
if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
if (!pSetupBlitter) return DIVE_ERR_INVALID_PARAMETER;
size_t copy_len = (pSetupBlitter->ulStructLen < sizeof(SETUP_BLITTER)) ? pSetupBlitter->ulStructLen : sizeof(SETUP_BLITTER);
memcpy(&g_dive.blitter, pSetupBlitter, copy_len);
return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveBlitImage(ULONG hDiveInst, ULONG ulSrcBufNumber, ULONG ulDstBufNumber) {
if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
if (ulSrcBufNumber == 0 || ulSrcBufNumber >= MAX_DIVE_BUFFERS || !g_dive.buffers[ulSrcBufNumber].in_use)
return DIVE_ERR_INVALID_BUFFER_NUMBER;
DIVE_BUFFER* src = &g_dive.buffers[ulSrcBufNumber];
if (!g_dive.dev || !ensure_d3d_texture(&g_dive, src->width, src->height)) {
return DIVE_SUCCESS;
}
D3DLOCKED_RECT locked;
if (SUCCEEDED(IDirect3DTexture9_LockRect(g_dive.tex, 0, &locked, NULL, D3DLOCK_DISCARD))) {
BOOL invert_y = (g_dive.blitter.fInvert & 1) ? TRUE : FALSE;
for (ULONG y = 0; y < src->height; y++) {
ULONG src_y = invert_y ? (src->height - 1 - y) : y;
const uint8_t* src_row = src->pixels + (src_y * src->stride);
uint32_t* dst_row = (uint32_t*)((uint8_t*)locked.pBits + (y * locked.Pitch));
if (src->fccFormat == FOURCC_LUT8) {
/* Fast Color lookup  8-bit -> 32-bit BGRA */
for (ULONG x = 0; x < src->width; x++) {
dst_row[x] = g_dive.palette[src_row[x]];
}
} else if (src->fccFormat == FOURCC_R565) {
const uint16_t *s16 = (const uint16_t*)src_row;
for (ULONG x = 0; x < src->width; x++) {
uint16_t p = s16[x];
uint32_t r = ((p >> 11) & 0x1F) * 255 / 31;
uint32_t g = ((p >> 5)  & 0x3F) * 255 / 63;
uint32_t b = (p & 0x1F)         * 255 / 31;
dst_row[x] = 0xFF000000U | (r << 16) | (g << 8) | b;
}
} else if (src->fccFormat == FOURCC_BGR4) {
memcpy(dst_row, src_row, src->width * 4);
}
}
IDirect3DTexture9_UnlockRect(g_dive.tex, 0);
}

/* Hardware Upscaling using StretchRect texture to BackBuffer window size */
IDirect3DSurface9 *tex_surf = NULL, *back_buf = NULL;
if (SUCCEEDED(IDirect3DTexture9_GetSurfaceLevel(g_dive.tex, 0, &tex_surf)) &&
SUCCEEDED(IDirect3DDevice9_GetBackBuffer(g_dive.dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &back_buf))) {
D3DTEXTUREFILTERTYPE filter = g_dive.bilinear_upscale ? D3DTEXF_LINEAR : D3DTEXF_POINT;
IDirect3DDevice9_StretchRect(g_dive.dev, tex_surf, NULL, back_buf, NULL, filter);
IDirect3DSurface9_Release(back_buf);
}
if (tex_surf) IDirect3DSurface9_Release(tex_surf);
IDirect3DDevice9_Present(g_dive.dev, NULL, NULL, NULL, NULL);
return DIVE_SUCCESS;
}

ULONG CDECL os2_DiveSetTransparentBlitMode(ULONG hDiveInst, ULONG ulMode, ULONG ulValue) { return DIVE_SUCCESS; }
ULONG CDECL os2_DiveCalcFrameRate(ULONG hDiveInst, PULONG pulFrameRate) { if (pulFrameRate) *pulFrameRate = 60000; return DIVE_SUCCESS; }
ULONG CDECL os2_DiveAcquireFrameBuffer(ULONG hDiveInst, PRECTL prclClip) { return DIVE_SUCCESS; }
ULONG CDECL os2_DiveDeacquireFrameBuffer(ULONG hDiveInst) { return DIVE_SUCCESS; }
ULONG CDECL os2_DiveSwitchBank(ULONG hDiveInst, ULONG ulBank) { return DIVE_SUCCESS; }
ULONG CDECL os2_DiveGetScanline(ULONG hDiveInst, PULONG pulScanLine) { if (pulScanLine) *pulScanLine = 0; return DIVE_SUCCESS; }

/* =========================================================================
• 32-BIT LX THUNKS (_System Calling Convention)
• ========================================================================= */

uint32_t os2_Dive32QueryCaps(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveQueryCaps((PDIVE_CAPS)(uintptr_t)args[0], args[1]);
}

uint32_t os2_Dive32Open(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveOpen((PULONG)(uintptr_t)args[0], args[1], (PVOID)(uintptr_t)args[2]);
}

uint32_t os2_Dive32Close(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveClose(args[0]);
}

uint32_t os2_Dive32BeginImageBufferAccess(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveBeginImageBufferAccess(
args[0],
args[1],
(PBYTE *)(uintptr_t)args[2],
(PULONG)(uintptr_t)args[3],
(PULONG)(uintptr_t)args[4]
);
}

uint32_t os2_Dive32EndImageBufferAccess(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveEndImageBufferAccess(args[0], args[1]);
}

uint32_t os2_Dive32BlitImage(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveBlitImage(args[0], args[1], args[2]);
}

uint32_t os2_Dive32AllocImageBuffer(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveAllocImageBuffer(
args[0],
(PULONG)(uintptr_t)args[1],
args[2],
args[3],
args[4],
args[5],
(PBYTE)(uintptr_t)args[6]
);
}

uint32_t os2_Dive32FreeImageBuffer(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveFreeImageBuffer(args[0], args[1]);
}

uint32_t os2_Dive32SetDestinationPalette(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetDestinationPalette(args[0], args[1], args[2], (PBYTE)(uintptr_t)args[3]);
}

uint32_t os2_Dive32SetSourcePalette(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetSourcePalette(args[0], args[1], args[2], (PBYTE)(uintptr_t)args[3]);
}

uint32_t os2_Dive32SetTransparentBlitMode(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetTransparentBlitMode(args[0], args[1], args[2]);
}

uint32_t os2_Dive32SetupBlitter(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetupBlitter(args[0], (PSETUP_BLITTER)(uintptr_t)args[1]);
}

uint32_t os2_Dive32CalcFrameRate(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveCalcFrameRate(args[0], (PULONG)(uintptr_t)args[1]);
}

/* =========================================================================
 DLL BOOTSTRAP
 ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
if (fdwReason == DLL_PROCESS_ATTACH) {
DisableThreadLibraryCalls(hinstDLL);
HMODULE hCore = GetModuleHandleA(NULL);
if (!hCore) return FALSE;
PFN_wineos2_register_syscall32 pfnRegister32 =
(PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
if (!pfnRegister32) return FALSE;
pfnRegister32("DIVE", 1,  "DIVEQUERYCAPS",              os2_Dive32QueryCaps);
pfnRegister32("DIVE", 2,  "DIVEOPEN",                   os2_Dive32Open);
pfnRegister32("DIVE", 3,  "DIVECLOSE",                  os2_Dive32Close);
pfnRegister32("DIVE", 4,  "DIVEBEGINIMAGEBUFFERACCESS", os2_Dive32BeginImageBufferAccess);
pfnRegister32("DIVE", 5,  "DIVEENDIMAGEBUFFERACCESS",   os2_Dive32EndImageBufferAccess);
pfnRegister32("DIVE", 6,  "DIVEBLITIMAGE",              os2_Dive32BlitImage);
pfnRegister32("DIVE", 7,  "DIVEALLOCIMAGEBUFFER",       os2_Dive32AllocImageBuffer);
pfnRegister32("DIVE", 8,  "DIVEFREEIMAGEBUFFER",        os2_Dive32FreeImageBuffer);
pfnRegister32("DIVE", 9,  "DIVESETDESTINATIONPALETTE",  os2_Dive32SetDestinationPalette);
pfnRegister32("DIVE", 10, "DIVESETSOURCEPALETTE",       os2_Dive32SetSourcePalette);
pfnRegister32("DIVE", 11, "DIVESETTRANSPARENTBLITMODE", os2_Dive32SetTransparentBlitMode);
pfnRegister32("DIVE", 12, "DIVESETUPBLITTER",           os2_Dive32SetupBlitter);
pfnRegister32("DIVE", 13, "DIVECALCFRAMERATE",          os2_Dive32CalcFrameRate);
printf("[DIVE] Direct3D 9 Hardware Accelerated Subsystem initialized.\n");
fflush(stdout);
}
return TRUE;
}