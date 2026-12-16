/*
 *  pmwin_wnd.c - OS/2 32-bit PM Window Management, Geometry & Window Words
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

#pragma pack(push, 1)
typedef struct _OS2_RECTL {
    LONG xLeft;
    LONG yBottom;
    LONG xRight;
    LONG yTop;
} OS2_RECTL, *POS2_RECTL;

typedef struct _OS2_SWP {
    ULONG fl;
    LONG  cy;
    LONG  cx;
    LONG  y;
    LONG  x;
    ULONG hwndInsertBehind;
    ULONG hwnd;
    ULONG ulReserved1;
    ULONG ulReserved2;
} OS2_SWP, *POS2_SWP;

typedef struct _OS2_SWP16 {
    uint16_t fs;
    int16_t  cy;
    int16_t  cx;
    int16_t  y;
    int16_t  x;
    ULONG    hwndInsertBehind;
    ULONG    hwnd;
} OS2_SWP16, *POS2_SWP16;
#pragma pack(pop)

/* QWL_USER = 0, QWS_ID = -1 em OS/2 PM */
#define OS2_QWL_USER 0
#define OS2_QWS_ID   (-1)

#define OS2_WM_CREATE 0x0001
#define OS2_WM_PAINT  0x0023

typedef struct {
    char     szClassName[64];
    ULONG    pfnWndProc32;
    uint16_t wp16_sel;
    uint16_t wp16_off;
    ULONG    flStyle;
    ULONG    cbWindowData;
} OS2_PM_CLASS;

#define MAX_OS2_PM_CLASSES 64
static OS2_PM_CLASS g_pm_classes[MAX_OS2_PM_CLASSES];
static int g_pm_class_count = 0;

static OS2_PM_CLASS *find_pm_class(const char *pszClassName) {
    if (!pszClassName) return NULL;
    for (int i = 0; i < g_pm_class_count; i++) {
        if (_stricmp(g_pm_classes[i].szClassName, pszClassName) == 0) {
            return &g_pm_classes[i];
        }
    }
    return NULL;
}

/* Parent Window Helper */
static HWND map_os2_parent(ULONG hwndParent) {
    /* Em OS/2 PM: HWND_DESKTOP = 1, HWND_OBJECT = 2 */
    if (hwndParent == 0 || hwndParent == 1 || hwndParent == 2) {
        return NULL;
    }
    return (HWND)(uintptr_t)hwndParent;
}


typedef ULONG (CDECL *PFN_OS2_WP)(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
extern void ensure_pm_frame_class(void);

/* Core: WinRegisterClass (32-bit & 16-bit internal) */
BOOL32 CDECL os2_WinRegisterClass(ULONG hab, const char *pszClassName, PVOID pfnWndProc,
                                  ULONG flStyle, ULONG cbWindowData) {
    if (!pszClassName || !pszClassName[0]) return FALSE;
    OS2_PM_CLASS *cls = find_pm_class(pszClassName);
    if (!cls) {
        if (g_pm_class_count >= MAX_OS2_PM_CLASSES) return FALSE;
        cls = &g_pm_classes[g_pm_class_count++];
    }
    memset(cls, 0, sizeof(*cls));
    lstrcpynA(cls->szClassName, pszClassName, sizeof(cls->szClassName));
    cls->pfnWndProc32 = (ULONG)(uintptr_t)pfnWndProc;
    cls->flStyle      = flStyle;
    cls->cbWindowData = cbWindowData;
    return TRUE;
}

/* WinBeginPaint (32-bit Core & #703) */
ULONG CDECL os2_WinBeginPaint(ULONG hwnd, ULONG hps, POS2_RECTL prclPaint) {
    PAINTSTRUCT ps;
    HDC hdc;
    RECT rcClient;

    if (!hwnd) return 0;
    hdc = BeginPaint((HWND)(uintptr_t)hwnd, &ps);
    if (!hdc) return 0;

    /* Store PAINTSTRUCT into a window propriety using WinEndPaint */
    PAINTSTRUCT *pSaved = (PAINTSTRUCT *)HeapAlloc(GetProcessHeap(), 0, sizeof(PAINTSTRUCT));
    if (pSaved) {
        *pSaved = ps;
        SetPropA((HWND)(uintptr_t)hwnd, "WineOS2PaintStruct", (HANDLE)pSaved);
    }

    /* Invert Y axis (OS/2: bottom->top) to GDI of Wine if necessary */
    if (prclPaint && GetClientRect((HWND)(uintptr_t)hwnd, &rcClient)) {
        int h = rcClient.bottom - rcClient.top;
        prclPaint->xLeft   = ps.rcPaint.left;
        prclPaint->xRight  = ps.rcPaint.right;
        prclPaint->yBottom = h - ps.rcPaint.bottom;
        prclPaint->yTop    = h - ps.rcPaint.top;
    }

    return (ULONG)(uintptr_t)hdc;
}

/* WinEndPaint (32-bit Core & #738) */
BOOL32 CDECL os2_WinEndPaint(ULONG hps) {
    HWND hwnd = WindowFromDC((HDC)(uintptr_t)hps);
    if (!hwnd) return FALSE;

    PAINTSTRUCT *pSaved = (PAINTSTRUCT *)RemovePropA(hwnd, "WineOS2PaintStruct");
    if (pSaved) {
        EndPaint(hwnd, pSaved);
        HeapFree(GetProcessHeap(), 0, pSaved);
        return TRUE;
    }
    return FALSE;
}

/* Win32CreateStdWindow (#908) */
ULONG CDECL os2_WinCreateStdWindow(ULONG hwndParent, ULONG flStyle, PULONG pflCreateFlags,
                                   const char *pszClientClass, const char *pszTitle,
                                   ULONG styleClient, ULONG hmod, ULONG idResources,
                                   PULONG phwndClient) {
    HWND parent = map_os2_parent(hwndParent);
    HWND hwnd;

    ensure_pm_frame_class();

    hwnd = CreateWindowExA(
        0,
        "WineOS2PMFrame",
        (pszTitle && pszTitle[0]) ? pszTitle : "Wine OS/2 Presentation Manager",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, 320, 240,
                           parent,
                           NULL,
                           GetModuleHandleA(NULL),
                           NULL
    );

    if (!hwnd) return 0;

    if (phwndClient) {
        *phwndClient = (ULONG)(uintptr_t)hwnd;
    }

    /* 16-bit special handle */
    OS2_PM_CLASS *cls = find_pm_class(pszClientClass);
    if (cls && (cls->wp16_sel || cls->wp16_off)) {
        SetPropA(hwnd, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)cls->wp16_sel);
        SetPropA(hwnd, "WineOS2Wp16Off", (HANDLE)(uintptr_t)cls->wp16_off);
        pmwin_call_wndproc16(cls->wp16_sel, cls->wp16_off, (ULONG)(uintptr_t)hwnd, OS2_WM_CREATE, 0, 0);
        InvalidateRect(hwnd, NULL, TRUE);
    }

    printf("[PMWIN] WinCreateStdWindow parent=0x%08X cls='%s' id=%u -> hwnd=0x%08X (err=%lu)\n",
           hwndParent, pszClientClass ? pszClientClass : "", idResources,
           (ULONG)(uintptr_t)hwnd, hwnd ? 0UL : GetLastError());
    fflush(stdout);

    return (ULONG)(uintptr_t)hwnd;
                                   }



/* Win32DestroyWindow (#728) */
BOOL32 CDECL os2_WinDestroyWindow(ULONG hwnd) {
    if (!hwnd) return FALSE;
    return DestroyWindow((HWND)(uintptr_t)hwnd) ? TRUE : FALSE;
}

/* Win32ShowWindow (#883) */
BOOL32 CDECL os2_WinShowWindow(ULONG hwnd, BOOL32 fNewVisibility) {
    if (!hwnd) return FALSE;
    ShowWindow((HWND)(uintptr_t)hwnd, fNewVisibility ? SW_SHOW : SW_HIDE);
    return TRUE;
}

/* Win32SetWindowPos (#875) */
BOOL32 CDECL os2_WinSetWindowPos(ULONG hwnd, ULONG hwndInsertBehind, LONG x, LONG y,
                                 LONG cx, LONG cy, ULONG fl) {
    UINT uFlags = SWP_NOZORDER;
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    int win_x = (int)x;
    int win_y = (int)y;
    int win_cx = (int)cx;
    int win_cy = (int)cy;

    printf("[PMWIN] WinSetWindowPos hwnd=0x%08X x=%ld y=%ld cx=%ld cy=%ld fl=0x%08X\n",
           hwnd, x, y, cx, cy, fl);
    fflush(stdout);

    if (!hwnd) return FALSE;

    if (!(fl & 0x0001) || win_cx <= 0 || win_cy <= 0) { /* SWP_SIZE (0x0001) */
        uFlags |= SWP_NOSIZE;
    }
    if (!(fl & 0x0002)) { /* SWP_MOVE (0x0002) */
        uFlags |= SWP_NOMOVE;
    } else if (win_cy > 0) {
        /* Converte Y de OS/2 (baixo->cima) para Win32 (cima->baixo) */
        win_y = screen_h - win_y - win_cy;
        if (win_y < 0) win_y = 40;
        if (win_x < 0) win_x = 40;
    }

    if (fl & 0x0008) uFlags |= SWP_SHOWWINDOW; /* SWP_SHOW */
        if (fl & 0x0010) uFlags |= SWP_HIDEWINDOW; /* SWP_HIDE */

            SetWindowPos((HWND)(uintptr_t)hwnd, (HWND)(uintptr_t)hwndInsertBehind,
                         win_x, win_y, win_cx, win_cy, uFlags);

            if (fl & 0x0008) {
                ShowWindow((HWND)(uintptr_t)hwnd, SW_SHOW);
                UpdateWindow((HWND)(uintptr_t)hwnd);
            }
            return TRUE;
}


/* Win32QueryWindowPos (#837) */
BOOL32 CDECL os2_WinQueryWindowPos(ULONG hwnd, POS2_SWP pswp) {
    RECT rc;
    if (!hwnd || !pswp) return FALSE;
    memset(pswp, 0, sizeof(*pswp));

    if (!GetWindowRect((HWND)(uintptr_t)hwnd, &rc)) return FALSE;
    pswp->hwnd = hwnd;
    pswp->x    = rc.left;
    pswp->y    = rc.top;
    pswp->cx   = rc.right - rc.left;
    pswp->cy   = rc.bottom - rc.top;
    return TRUE;
}

/* Win32QueryWindowRect (#840) */
BOOL32 CDECL os2_WinQueryWindowRect(ULONG hwnd, POS2_RECTL prclDest) {
    RECT rc;
    if (!hwnd || !prclDest) return FALSE;
    if (!GetClientRect((HWND)(uintptr_t)hwnd, &rc)) return FALSE;

    prclDest->xLeft   = rc.left;
    prclDest->yBottom = rc.top;
    prclDest->xRight  = rc.right;
    prclDest->yTop    = rc.bottom;
    return TRUE;
}

/* Win32WindowFromID (#899) */
ULONG CDECL os2_WinWindowFromID(ULONG hwndParent, ULONG id) {
    HWND child;
    if (!hwndParent) return 0;
    child = GetDlgItem((HWND)(uintptr_t)hwndParent, (int)id);
    return child ? (ULONG)(uintptr_t)child : hwndParent;
}

/* Win32QueryWindow (#834) */
ULONG CDECL os2_WinQueryWindow(ULONG hwnd, LONG cmd) {
    HWND target = (HWND)(uintptr_t)hwnd;
    if (!target) return 0;

    switch (cmd) {
        case 4: { /* QW_OWNER */
            HWND owner = GetWindow(target, GW_OWNER);
            return owner ? (ULONG)(uintptr_t)owner : 0;
        }
        case 5: { /* QW_PARENT */
            HWND parent = GetParent(target);
            return parent ? (ULONG)(uintptr_t)parent : 1; /* 1 = HWND_DESKTOP */
        }
        case 1: /* QW_NEXT */
            return (ULONG)(uintptr_t)GetWindow(target, GW_HWNDNEXT);
        case 2: /* QW_PREV */
            return (ULONG)(uintptr_t)GetWindow(target, GW_HWNDPREV);
        default:
            return hwnd;
    }
}


/* Win32SetWindowText (#877) */
BOOL32 CDECL os2_WinSetWindowText(ULONG hwnd, const char *pszText) {
    if (!hwnd) return FALSE;
    return SetWindowTextA((HWND)(uintptr_t)hwnd, pszText ? pszText : "") ? TRUE : FALSE;
}

/* Win32IsWindowEnabled (#773) */
BOOL32 CDECL os2_WinIsWindowEnabled(ULONG hwnd) {
    if (!hwnd) return FALSE;
    return IsWindowEnabled((HWND)(uintptr_t)hwnd) ? TRUE : FALSE;
}

/* Win32QueryWindowULong (#843) */
ULONG CDECL os2_WinQueryWindowULong(ULONG hwnd, LONG index) {
    if (!hwnd) return 0;
    if (index == OS2_QWL_USER) {
        return (ULONG)GetWindowLongPtrA((HWND)(uintptr_t)hwnd, GWLP_USERDATA);
    }
    return (ULONG)GetWindowLongA((HWND)(uintptr_t)hwnd, (int)index);
}

/* Win32SetWindowULong (#878) */
BOOL32 CDECL os2_WinSetWindowULong(ULONG hwnd, LONG index, ULONG ul) {
    if (!hwnd) return FALSE;
    if (index == OS2_QWL_USER) {
        SetWindowLongPtrA((HWND)(uintptr_t)hwnd, GWLP_USERDATA, (LONG_PTR)ul);
        return TRUE;
    }
    SetWindowLongA((HWND)(uintptr_t)hwnd, (int)index, (LONG)ul);
    return TRUE;
}

/* Win32QueryWindowUShort (#844) */
USHORT CDECL os2_WinQueryWindowUShort(ULONG hwnd, LONG index) {
    if (!hwnd) return 0;
    if (index == OS2_QWS_ID) {
        return (USHORT)GetDlgCtrlID((HWND)(uintptr_t)hwnd);
    }
    return (USHORT)GetWindowWord((HWND)(uintptr_t)hwnd, (int)index);
}

/* Win32SetWindowUShort (#879) */
BOOL32 CDECL os2_WinSetWindowUShort(ULONG hwnd, LONG index, USHORT us) {
    if (!hwnd) return FALSE;
    if (index == OS2_QWS_ID) {
        SetWindowLongPtrA((HWND)(uintptr_t)hwnd, GWLP_ID, (LONG_PTR)us);
        return TRUE;
    }
    SetWindowWord((HWND)(uintptr_t)hwnd, (int)index, (WORD)us);
    return TRUE;
}

/* Win32DefWindowProc (#911) */
ULONG CDECL os2_WinDefWindowProc(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    return (ULONG)DefWindowProcA((HWND)(uintptr_t)hwnd, (UINT)msg,
                                 (WPARAM)mp1, (LPARAM)mp2);
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32CreateStdWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateStdWindow(
        args[0],
        args[1],
        (PULONG)(uintptr_t)args[2],
        (const char *)(uintptr_t)args[3],
        (const char *)(uintptr_t)args[4],
        args[5],
        args[6],
        args[7],
        (PULONG)(uintptr_t)args[8]
    );
}

uint32_t CDECL os2_Win32DestroyWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDestroyWindow(args[0]);
}

uint32_t CDECL os2_Win32ShowWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinShowWindow(args[0], (BOOL32)args[1]);
}

uint32_t CDECL os2_Win32SetWindowPos(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetWindowPos(
        args[0], args[1], (LONG)args[2], (LONG)args[3],
        (LONG)args[4], (LONG)args[5], args[6]
    );
}

uint32_t CDECL os2_Win32QueryWindowPos(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowPos(args[0], (POS2_SWP)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32QueryWindowRect(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowRect(args[0], (POS2_RECTL)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32WindowFromID(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinWindowFromID(args[0], args[1]);
}

uint32_t CDECL os2_Win32QueryWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindow(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32SetWindowText(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetWindowText(args[0], (const char *)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32IsWindowEnabled(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinIsWindowEnabled(args[0]);
}

uint32_t CDECL os2_Win32QueryWindowULong(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowULong(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32SetWindowULong(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetWindowULong(args[0], (LONG)args[1], args[2]);
}

uint32_t CDECL os2_Win32QueryWindowUShort(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowUShort(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32SetWindowUShort(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetWindowUShort(args[0], (LONG)args[1], (USHORT)args[2]);
}

uint32_t CDECL os2_Win32DefWindowProc(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDefWindowProc(args[0], args[1], args[2], args[3]);
}

uint32_t CDECL os2_Win32BeginPaint(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinBeginPaint(args[0], args[1], (POS2_RECTL)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Win32EndPaint(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinEndPaint(args[0]);
}

uint32_t CDECL os2_Win32RegisterClass(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinRegisterClass(
        args[0],
        (const char *)(uintptr_t)args[1],
                                          (PVOID)(uintptr_t)args[2],
                                          args[3],
                                          args[4]
    );
}


/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Win16CreateStdWindow (Ord 9) -> 34 bytes */
uint32_t CDECL os2_Win16CreateStdWindow(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 30);
    uint32_t flStyle     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 26);
    uint16_t fl_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 24);
    uint16_t fl_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 22);
    uint16_t cls_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 20);
    uint16_t cls_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t tit_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t tit_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint32_t styleClient = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t hmod        = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t idResources = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cli_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cli_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    /* Note: At OS/2 1.x phwndClient is the last parameter (sp + 0), then the offset self-adjust: */

    uint32_t *pflCreate  = (fl_sel  || fl_off)  ? (uint32_t *)mode16to32(fl_sel, fl_off)   : NULL;
    const char *pszClass = (cls_sel || cls_off) ? (const char *)mode16to32(cls_sel, cls_off) : NULL;
    const char *pszTitle = (tit_sel || tit_off) ? (const char *)mode16to32(tit_sel, tit_off) : NULL;

    /* reload of final offsets (hmod=2B, idResources=2B, phwndClient=4B) */
    hmod        = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    idResources = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    cli_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    cli_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    ULONG *phwndClient = (cli_sel || cli_off) ? (ULONG *)mode16to32(cli_sel, cli_off) : NULL;

    return (uint32_t)os2_WinCreateStdWindow(
        hwndParent, flStyle, (PULONG)pflCreate,
                                            pszClass, pszTitle, styleClient,
                                            (ULONG)hmod, (ULONG)idResources, phwndClient
    );
}

/* Win16DestroyWindow (Ord 10) -> 4 bytes */
uint16_t CDECL os2_Win16DestroyWindow(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinDestroyWindow(hwnd) ? 1 : 0;
}

/* Win16ShowWindow (Ord 12) -> 6 bytes */
uint16_t CDECL os2_Win16ShowWindow(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fVis = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinShowWindow(hwnd, (BOOL32)fVis) ? 1 : 0;
}

/* Win16SetWindowPos (Ord 14) -> 18 bytes */
uint16_t CDECL os2_Win16SetWindowPos(CPU286_Context *ctx) {
    uint32_t hwnd       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint32_t hwndBehind = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    int16_t  x          = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 8);
    int16_t  y          = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cx         = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    int16_t  cy         = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fs         = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    return os2_WinSetWindowPos(hwnd, hwndBehind, (LONG)x, (LONG)y, (LONG)cx, (LONG)cy, (ULONG)fs) ? 1 : 0;
}

/* Win16QueryWindowPos (Ord 15) -> 8 bytes */
uint16_t CDECL os2_Win16QueryWindowPos(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t swp_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t swp_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_SWP16 pswp16 = (swp_sel || swp_off) ? (POS2_SWP16)mode16to32(swp_sel, swp_off) : NULL;
    OS2_SWP swp32;

    if (!pswp16) return 0;
    if (!os2_WinQueryWindowPos(hwnd, &swp32)) return 0;

    pswp16->fs               = (uint16_t)swp32.fl;
    pswp16->cy               = (int16_t)swp32.cy;
    pswp16->cx               = (int16_t)swp32.cx;
    pswp16->y                = (int16_t)swp32.y;
    pswp16->x                = (int16_t)swp32.x;
    pswp16->hwndInsertBehind = swp32.hwndInsertBehind;
    pswp16->hwnd             = swp32.hwnd;
    return 1;
}

/* Win16QueryWindowRect (Ord 32) -> 8 bytes */
uint16_t CDECL os2_Win16QueryWindowRect(CPU286_Context *ctx) {
    uint32_t hwnd   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rc_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rc_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_RECTL prcl = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;
    return os2_WinQueryWindowRect(hwnd, prcl) ? 1 : 0;
}

/* Win16WindowFromID (Ord 36) -> 6 bytes */
uint32_t CDECL os2_Win16WindowFromID(CPU286_Context *ctx) {
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t id         = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinWindowFromID(hwndParent, (ULONG)id);
}

/* Win16QueryWindow (Ord 41) -> 8 bytes */
uint32_t CDECL os2_Win16QueryWindow(CPU286_Context *ctx) {
    uint32_t hwnd     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int16_t  cmd      = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fLock    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    (void)fLock; /* Em OS/2 1.x havia um 3º param BOOL fLock; 32-bit removeu-o */
    return (uint32_t)os2_WinQueryWindow(hwnd, (LONG)cmd);
}

/* Win16SetWindowText (Ord 45) -> 8 bytes */
uint16_t CDECL os2_Win16SetWindowText(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t txt_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t txt_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    const char *psz  = (txt_sel || txt_off) ? (const char *)mode16to32(txt_sel, txt_off) : NULL;
    return os2_WinSetWindowText(hwnd, psz) ? 1 : 0;
}

/* Win16IsWindowEnabled (Ord 50) -> 4 bytes */
uint16_t CDECL os2_Win16IsWindowEnabled(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinIsWindowEnabled(hwnd) ? 1 : 0;
}

/* Win16QueryWindowULong (Ord 56) -> 6 bytes */
uint32_t CDECL os2_Win16QueryWindowULong(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinQueryWindowULong(hwnd, (LONG)index);
}

/* Win16SetWindowULong (Ord 57) -> 10 bytes */
uint16_t CDECL os2_Win16SetWindowULong(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t ul    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetWindowULong(hwnd, (LONG)index, ul) ? 1 : 0;
}

/* Win16QueryWindowUShort (Ord 54) -> 6 bytes */
uint16_t CDECL os2_Win16QueryWindowUShort(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_WinQueryWindowUShort(hwnd, (LONG)index);
}

/* Win16SetWindowUShort (Ord 55) -> 8 bytes */
uint16_t CDECL os2_Win16SetWindowUShort(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t us    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetWindowUShort(hwnd, (LONG)index, us) ? 1 : 0;
}

/* Win16DefWindowProc (Ord 72) -> 14 bytes */
uint32_t CDECL os2_Win16DefWindowProc(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t msg  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t mp1  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t mp2  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinDefWindowProc(hwnd, (ULONG)msg, mp1, mp2);
}

/* Win16RegisterClass (Ord 6) - 18 bytes:
 * BOOL APIENTRY WinRegisterClass(HAB hab, PSZ pszClassName, PFNWP pfnWndProc, ULONG flStyle, USHORT cbWindowData) */
uint16_t CDECL os2_Win16RegisterClass(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hab          = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t cls_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t cls_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t wp_sel       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t wp_off       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint32_t flStyle      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cbWindowData = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszClass = (cls_sel || cls_off) ? (const char *)mode16to32(cls_sel, cls_off) : NULL;
    if (!os2_WinRegisterClass(hab, pszClass, NULL, flStyle, (ULONG)cbWindowData)) {
        return 0;
    }

    OS2_PM_CLASS *cls = find_pm_class(pszClass);
    if (cls) {
        cls->wp16_sel = wp_sel;
        cls->wp16_off = wp_off;
    }
    printf("[PMWIN] Win16RegisterClass '%s' -> WndProc16=%04X:%04X\n",
           pszClass ? pszClass : "", wp_sel, wp_off);
    fflush(stdout);
    return 1;
}

/* Win16BeginPaint (Ord 7) -> 12 bytes */
uint16_t CDECL os2_Win16BeginPaint(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t hps     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rc_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rc_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_RECTL prcl  = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;

    ULONG ret_hps = os2_WinBeginPaint(hwnd, hps, prcl);
    return cpu286_ret32(ctx, (uint32_t)ret_hps);
}

/* Win16EndPaint (Ord 8) -> 4 bytes */
uint16_t CDECL os2_Win16EndPaint(CPU286_Context *ctx) {
    uint32_t hps = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinEndPaint(hps) ? 1 : 0;
}
