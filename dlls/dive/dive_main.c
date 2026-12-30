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

static void init_default_palette(uint32_t* pal) {
    for (int i = 0; i < 256; i++) {
        pal[i] = 0xFF000000U | (i << 16) | (i << 8) | i;
    }
}

/* Auxiliary callback to find the relevant windows under Wine-OS/2 */
static BOOL CALLBACK find_process_window_cb(HWND hwnd, LPARAM lParam) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
        RECT rc;
        GetClientRect(hwnd, &rc);
        /* Skip zero sized windows */
        if ((rc.right - rc.left) >= 320 && (rc.bottom - rc.top) >= 200) {
            *(HWND*)lParam = hwnd;
            return FALSE; /* Find game window, stop enunmeration */
        }
    }
    return TRUE;
}

static HWND resolve_game_hwnd(void) {
    HMODULE hPmWin = GetModuleHandleA("pmwin.dll");
    if (hPmWin) {
        typedef HWND (CDECL *PFN_get_client)(void);
        PFN_get_client pfnClient = (PFN_get_client)GetProcAddress(hPmWin, "os2_pm_get_active_client_hwnd");
        if (pfnClient) {
            HWND hClient = pfnClient();
            if (hClient && IsWindow(hClient)) {
                return hClient;
            }
        }
    }

    HWND hwnd = NULL;
    EnumWindows(find_process_window_cb, (LPARAM)&hwnd);
    if (!hwnd) hwnd = GetActiveWindow();
    if (!hwnd) hwnd = GetForegroundWindow();
    return hwnd;
}

static BOOL ensure_d3d_device(DIVE_INSTANCE* inst) {
    if (inst->dev) return TRUE;
    if (!inst->d3d) return FALSE;

    HWND target = resolve_game_hwnd();
    if (!target || target == GetDesktopWindow()) {
        return FALSE; /* Janela do PM ainda não foi criada; aguarda o próximo frame */
    }

    inst->hwnd = target;
    D3DPRESENT_PARAMETERS pp = { 0 };
    pp.Windowed             = TRUE;
    pp.SwapEffect           = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow        = inst->hwnd;
    pp.BackBufferFormat     = D3DFMT_UNKNOWN;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

    HRESULT hr = IDirect3D9_CreateDevice(
        inst->d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, inst->hwnd,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED, &pp, &inst->dev
    );
    if (FAILED(hr)) {
        printf("[DIVE] Warning: CreateDevice failed on HWND=%p (0x%08lX)\n", inst->hwnd, (unsigned long)hr);
        return FALSE;
    }

    printf("[DIVE] Direct3D 9 Hardware Device bound to PM HWND=%p!\n", inst->hwnd);
    fflush(stdout);
    return TRUE;
}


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
 * DIVE CORE APIs (Ordinais 1 .. 19)
 * ========================================================================= */

/* 1: DiveQueryCaps */
ULONG CDECL os2_DiveQueryCaps(PDIVE_CAPS pDiveCaps, ULONG ulPlane) {
    (void)ulPlane;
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
    pDiveCaps->fccColorEncoding       = FOURCC_LUT8;
    pDiveCaps->ulApertureSize         = 64 * 1024 * 1024;
    pDiveCaps->ulInputFormats         = 4;
    pDiveCaps->ulOutputFormats        = 1;

        if (pDiveCaps->pFormatData &&
        (uintptr_t)pDiveCaps->pFormatData > 0x10000 &&
        !IsBadWritePtr(pDiveCaps->pFormatData, 4 * sizeof(ULONG)) &&
        pDiveCaps->ulStructLen >= sizeof(DIVE_CAPS)) {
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

/* 2: DiveOpen */
ULONG CDECL os2_DiveOpen(PULONG phDiveInst, BOOL32 fNonScreenInstance, PVOID pWindowObject) {
    (void)fNonScreenInstance;
    (void)pWindowObject;
    if (!phDiveInst) return DIVE_ERR_INVALID_PARAMETER;

    memset(&g_dive, 0, sizeof(g_dive));
    init_default_palette(g_dive.palette);
    g_dive.bilinear_upscale = TRUE;

    HMODULE hD3D9 = LoadLibraryA("d3d9.dll");
    if (hD3D9) {
        PFN_Direct3DCreate9 pfnCreate9 = (PFN_Direct3DCreate9)GetProcAddress(hD3D9, "Direct3DCreate9");
        if (pfnCreate9) {
            g_dive.d3d = pfnCreate9(D3D_SDK_VERSION);
        }
    }

    if (g_dive.d3d) {
        printf("[DIVE] Direct3D 9 interface initialized (deferring device bind to first blit).\n");
    } else {
        printf("[DIVE] Warning: Direct3D 9 unavailable, running in headless buffer mode.\n");
    }

    g_dive.active = TRUE;
    *phDiveInst = 1;
    fflush(stdout);
    return DIVE_SUCCESS;
}


/* 3: DiveClose */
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

/* 4: DiveSetupBlitter */
ULONG CDECL os2_DiveSetupBlitter(ULONG hDiveInst, PSETUP_BLITTER pSetupBlitter) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (!pSetupBlitter) return DIVE_ERR_INVALID_PARAMETER;

    size_t copy_len = (pSetupBlitter->ulStructLen < sizeof(SETUP_BLITTER))
                        ? pSetupBlitter->ulStructLen
                        : sizeof(SETUP_BLITTER);
    memcpy(&g_dive.blitter, pSetupBlitter, copy_len);
    return DIVE_SUCCESS;
}

/* 5: DiveBlitImage */
ULONG CDECL os2_DiveBlitImage(ULONG hDiveInst, ULONG ulSrcBufNumber, ULONG ulDstBufNumber) {
    (void)ulDstBufNumber;
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (ulSrcBufNumber == 0 || ulSrcBufNumber >= MAX_DIVE_BUFFERS || !g_dive.buffers[ulSrcBufNumber].in_use)
        return DIVE_ERR_INVALID_BUFFER_NUMBER;

    DIVE_BUFFER* src = &g_dive.buffers[ulSrcBufNumber];
    if (!ensure_d3d_device(&g_dive) || !ensure_d3d_texture(&g_dive, src->width, src->height)) {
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
            } else if (src->fccFormat == FOURCC_R555) {
             const uint16_t *s16 = (const uint16_t*)src_row;
             for (ULONG x = 0; x < src->width; x++) {
                 uint16_t p = s16[x];
                 uint32_t r = ((p >> 10) & 0x1F) * 255 / 31;
                 uint32_t g = ((p >> 5)  & 0x1F) * 255 / 31;
                 uint32_t b = (p & 0x1F)         * 255 / 31;
                 dst_row[x] = 0xFF000000U | (r << 16) | (g << 8) | b;
             }
          } else if (src->fccFormat == FOURCC_BGR3) {
             for (ULONG x = 0; x < src->width; x++) {
                 uint32_t b = src_row[x * 3 + 0];
                 uint32_t g = src_row[x * 3 + 1];
                 uint32_t r = src_row[x * 3 + 2];
                 dst_row[x] = 0xFF000000U | (r << 16) | (g << 8) | b;
             }
         }
        }
        IDirect3DTexture9_UnlockRect(g_dive.tex, 0);
    }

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

/* 6: DiveAcquireFrameBuffer */
ULONG CDECL os2_DiveAcquireFrameBuffer(ULONG hDiveInst, PRECTL prclClip) {
    (void)hDiveInst;
    (void)prclClip;
    return DIVE_SUCCESS;
}

/* 7: DiveSwitchBank */
ULONG CDECL os2_DiveSwitchBank(ULONG hDiveInst, ULONG ulBank) {
    (void)hDiveInst;
    (void)ulBank;
    return DIVE_SUCCESS;
}

/* 8: DiveDeacquireFrameBuffer */
ULONG CDECL os2_DiveDeacquireFrameBuffer(ULONG hDiveInst) {
    (void)hDiveInst;
    return DIVE_SUCCESS;
}

/* 9: DiveSetDestinationPalette */
ULONG CDECL os2_DiveSetDestinationPalette(ULONG hDiveInst, ULONG ulStartIndex, ULONG ulNumEntries, PBYTE pbRGB2Palette) {
    (void)hDiveInst;
    (void)ulStartIndex;
    (void)ulNumEntries;
    (void)pbRGB2Palette;
    return DIVE_SUCCESS;
}

/* 10: DiveSetSourcePalette */
ULONG CDECL os2_DiveSetSourcePalette(ULONG hDiveInst, ULONG ulStartIndex, ULONG ulNumEntries, PBYTE pbRGB2Palette) {
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (!pbRGB2Palette || ulStartIndex + ulNumEntries > 256) return DIVE_ERR_INVALID_PARAMETER;
    for (ULONG i = 0; i < ulNumEntries; i++) {
uint8_t b = pbRGB2Palette[i * 4 + 0];
uint8_t g = pbRGB2Palette[i * 4 + 1];
uint8_t r = pbRGB2Palette[i * 4 + 2];
g_dive.palette[ulStartIndex + i] = 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
return DIVE_SUCCESS;
}

/* 11: DiveCalcFrameBufferAddress */
ULONG CDECL os2_DiveCalcFrameBufferAddress(ULONG hDiveInst, PRECTL prclWindow, void **ppbFrameBuffer, PULONG pulScanLineBytes) {
    (void)prclWindow;
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (ppbFrameBuffer)   *ppbFrameBuffer   = NULL;
    if (pulScanLineBytes) *pulScanLineBytes = 0;
    return DIVE_ERR_NO_DIRECT_ACCESS;
}

/* 12: DiveAllocImageBuffer */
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

/* 13: DiveFreeImageBuffer */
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

/* 14: DiveBeginImageBufferAccess */
ULONG CDECL os2_DiveBeginImageBufferAccess(ULONG hDiveInst, ULONG ulBufferNumber, void **ppbImageBuffer, PULONG pulBufferScanLineBytes, PULONG pulBufferScanLines) {
    DIVE_BUFFER *buf;
    if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
    if (ulBufferNumber == 0 || ulBufferNumber >= MAX_DIVE_BUFFERS || !g_dive.buffers[ulBufferNumber].in_use)
        return DIVE_ERR_INVALID_BUFFER_NUMBER;

    buf = &g_dive.buffers[ulBufferNumber];
    if (ppbImageBuffer)         *ppbImageBuffer         = buf->pixels;
    if (pulBufferScanLineBytes) *pulBufferScanLineBytes = buf->stride;
    if (pulBufferScanLines)     *pulBufferScanLines     = buf->height;

    return DIVE_SUCCESS;
}

/* 15: DiveEndImageBufferAccess */
ULONG CDECL os2_DiveEndImageBufferAccess(ULONG hDiveInst, ULONG ulBufferNumber) {
(void)ulBufferNumber;
if (hDiveInst != 1 || !g_dive.active) return DIVE_ERR_INVALID_INSTANCE;
return DIVE_SUCCESS;
}

/* 16: DiveFullScreenInit */
ULONG CDECL os2_DiveFullScreenInit(ULONG hDiveInst, ULONG ulMode) {
(void)hDiveInst;
(void)ulMode;
return DIVE_SUCCESS;
}

/* 17: DiveFullScreenTerm */
ULONG CDECL os2_DiveFullScreenTerm(ULONG hDiveInst) {
(void)hDiveInst;
return DIVE_SUCCESS;
}

/* 18: DiveSetTransparentBlitMode */
ULONG CDECL os2_DiveSetTransparentBlitMode(ULONG hDiveInst, ULONG ulMode, ULONG ulValue) {
(void)hDiveInst;
(void)ulMode;
(void)ulValue;
return DIVE_SUCCESS;
}

/* 19: DiveBlitImageLines */
ULONG CDECL os2_DiveBlitImageLines(ULONG hDiveInst, ULONG ulSrcBufNumber, ULONG ulDstBufNumber,
ULONG ulStartLine, ULONG ulNumLines) {
(void)ulStartLine;
(void)ulNumLines;
return os2_DiveBlitImage(hDiveInst, ulSrcBufNumber, ulDstBufNumber);
}

/* =========================================================================
32-BIT LX THUNKS (_System Calling Convention - args[0] Base)
 ========================================================================= */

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

uint32_t os2_Dive32SetupBlitter(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetupBlitter(args[0], (PSETUP_BLITTER)(uintptr_t)args[1]);
}

uint32_t os2_Dive32BlitImage(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveBlitImage(args[0], args[1], args[2]);
}

uint32_t os2_Dive32AcquireFrameBuffer(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveAcquireFrameBuffer(args[0], (PRECTL)(uintptr_t)args[1]);
}

uint32_t os2_Dive32SwitchBank(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSwitchBank(args[0], args[1]);
}

uint32_t os2_Dive32DeacquireFrameBuffer(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveDeacquireFrameBuffer(args[0]);
}

uint32_t os2_Dive32SetDestinationPalette(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetDestinationPalette(args[0], args[1], args[2], (PBYTE)(uintptr_t)args[3]);
}

uint32_t os2_Dive32SetSourcePalette(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetSourcePalette(args[0], args[1], args[2], (PBYTE)(uintptr_t)args[3]);
}

uint32_t os2_Dive32CalcFrameBufferAddress(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveCalcFrameBufferAddress(
args[0],
(PRECTL)(uintptr_t)args[1],
(void **)(uintptr_t)args[2],
(PULONG)(uintptr_t)args[3]
);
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
uint32_t os2_Dive32BeginImageBufferAccess(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveBeginImageBufferAccess(
args[0],
args[1],
(void **)(uintptr_t)args[2],
(PULONG)(uintptr_t)args[3],
(PULONG)(uintptr_t)args[4]
);
}

uint32_t os2_Dive32EndImageBufferAccess(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveEndImageBufferAccess(args[0], args[1]);
}

uint32_t os2_Dive32FullScreenInit(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveFullScreenInit(args[0], args[1]);
}

uint32_t os2_Dive32FullScreenTerm(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveFullScreenTerm(args[0]);
}

uint32_t os2_Dive32SetTransparentBlitMode(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveSetTransparentBlitMode(args[0], args[1], args[2]);
}

uint32_t os2_Dive32BlitImageLines(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DiveBlitImageLines(args[0], args[1], args[2], args[3], args[4]);
}

/* =========================================================================
 DLL BOOTSTRAP
 ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
(void)lpvReserved;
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
pfnRegister32("DIVE", 4,  "DIVESETUPBLITTER",           os2_Dive32SetupBlitter);
pfnRegister32("DIVE", 5,  "DIVEBLITIMAGE",              os2_Dive32BlitImage);
pfnRegister32("DIVE", 6,  "DIVEACQUIREFRAMEBUFFER",     os2_Dive32AcquireFrameBuffer);
pfnRegister32("DIVE", 7,  "DIVESWITCHBANK",             os2_Dive32SwitchBank);
pfnRegister32("DIVE", 8,  "DIVEDEACQUIREFRAMEBUFFER",   os2_Dive32DeacquireFrameBuffer);
pfnRegister32("DIVE", 9,  "DIVESETDESTINATIONPALETTE",  os2_Dive32SetDestinationPalette);
pfnRegister32("DIVE", 10, "DIVESETSOURCEPALETTE",       os2_Dive32SetSourcePalette);
pfnRegister32("DIVE", 11, "DIVECALCFRAMEBUFFERADDRESS", os2_Dive32CalcFrameBufferAddress);
pfnRegister32("DIVE", 12, "DIVEALLOCIMAGEBUFFER",       os2_Dive32AllocImageBuffer);
pfnRegister32("DIVE", 13, "DIVEFREEIMAGEBUFFER",        os2_Dive32FreeImageBuffer);
pfnRegister32("DIVE", 14, "DIVEBEGINIMAGEBUFFERACCESS", os2_Dive32BeginImageBufferAccess);
pfnRegister32("DIVE", 15, "DIVEENDIMAGEBUFFERACCESS",   os2_Dive32EndImageBufferAccess);
pfnRegister32("DIVE", 16, "DIVEFULLSCREENINIT",         os2_Dive32FullScreenInit);
pfnRegister32("DIVE", 17, "DIVEFULLSCREENTERM",         os2_Dive32FullScreenTerm);
pfnRegister32("DIVE", 18, "DIVESETTRANSPARENTBLITMODE", os2_Dive32SetTransparentBlitMode);
pfnRegister32("DIVE", 19, "DIVEBLITIMAGELINES",         os2_Dive32BlitImageLines);
printf("[DIVE] Direct3D 9 Hardware Accelerated Subsystem initialized (Ordinals 1..19).\n");
fflush(stdout);
}
return TRUE;
}

