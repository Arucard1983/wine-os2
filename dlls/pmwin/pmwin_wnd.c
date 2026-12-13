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
#pragma pack(pop)

/* QWL_USER = 0, QWS_ID = -1 em OS/2 PM */
#define OS2_QWL_USER 0
#define OS2_QWS_ID   (-1)

/* Parent Window Helper */
static HWND map_os2_parent(ULONG hwndParent) {
    /* Em OS/2 PM: HWND_DESKTOP = 1, HWND_OBJECT = 2 */
    if (hwndParent == 0 || hwndParent == 1 || hwndParent == 2) {
        return NULL;
    }
    return (HWND)(uintptr_t)hwndParent;
}

extern void ensure_pm_frame_class(void);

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

    printf("[PMWIN] WinCreateStdWindow parent=0x%08X cls='%s' id=%u -> hwnd=0x%08X (err=%lu)\n",
           hwndParent, pszClientClass ? pszClientClass : "", idResources,
           (ULONG)(uintptr_t)hwnd, hwnd ? 0UL : GetLastError());
    fflush(stdout);

    if (phwndClient) {
        *phwndClient = (ULONG)(uintptr_t)hwnd;
    }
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

