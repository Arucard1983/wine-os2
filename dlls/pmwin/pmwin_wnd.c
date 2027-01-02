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

typedef struct _OS2_CREATESTRUCT {
    PVOID pPresParams;
    PVOID pCtlData;
    ULONG id;
    ULONG hwndInsertBehind;
    ULONG hwndOwner;
    LONG  cy;
    LONG  cx;
    LONG  y;
    LONG  x;
    ULONG flStyle;
    PSZ   pszText;
    PSZ   pszClass;
    ULONG hwndParent;
} OS2_CREATESTRUCT;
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
extern void pmwin_bind_cpu286(CPU286_Context *ctx);
extern uint32_t pmwin_call_wndproc16(uint16_t sel, uint16_t off, ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
extern HWND pmwin_find_dlg_item_recursive(HWND hwndParent, int id, int depth);

static HWND g_active_pm_client_hwnd = NULL;

__declspec(dllexport) HWND CDECL os2_pm_get_active_client_hwnd(void) {
    if (g_active_pm_client_hwnd && IsWindow(g_active_pm_client_hwnd)) {
        return g_active_pm_client_hwnd;
    }
    return NULL;
}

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
    /* At OS/2 PM: HWND_DESKTOP = 1, HWND_OBJECT = 2 */
    if (hwndParent == 0 || hwndParent == 1 || hwndParent == 2) {
        return NULL;
    }
    return (HWND)(uintptr_t)hwndParent;
}

/* Helper to convert CLR_* of OS/2 to COLORREF of Win32 */
static COLORREF map_os2_color_to_win32(LONG lColor) {
    switch (lColor) {
        case -2: /* CLR_BACKGROUND */
        case  0: /* CLR_FALSE */
        case  7: /* CLR_WHITE */      return RGB(255, 255, 255);
        case -1: /* CLR_DEFAULT */
        case  1: /* CLR_BLACK */      return RGB(0, 0, 0);
        case  2: /* CLR_BLUE */       return RGB(0, 0, 128);
        case  3: /* CLR_RED */        return RGB(128, 0, 0);
        case  4: /* CLR_PINK */       return RGB(255, 0, 255);
        case  5: /* CLR_GREEN */      return RGB(0, 128, 0);
        case  6: /* CLR_CYAN */       return RGB(0, 128, 128);
        case  8: /* CLR_DARKGRAY */   return RGB(128, 128, 128);
        case  9: /* CLR_DARKBLUE */   return RGB(0, 0, 255);
        case 10: /* CLR_DARKRED */    return RGB(255, 0, 0);
        case 11: /* CLR_DARKPINK */   return RGB(128, 0, 128);
        case 12: /* CLR_DARKGREEN */  return RGB(0, 255, 0);
        case 13: /* CLR_DARKCYAN */   return RGB(0, 255, 255);
        case 14: /* CLR_BROWN */      return RGB(128, 128, 0);
        case 15: /* CLR_PALEGRAY */   return RGB(192, 192, 192);
        default:
            /* If get a direct RGB code (0x00RRGGBB on OS/2 -> 0x00BBGGRR means on GDI) */
            return RGB((lColor >> 16) & 0xFF, (lColor >> 8) & 0xFF, lColor & 0xFF);
    }
}

ULONG pmwin_dispatch_to_first_class32(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    if (g_pm_class_count > 0 && g_pm_classes[0].pfnWndProc32) {
        return (ULONG)os2_386_call_guest((void *)(uintptr_t)g_pm_classes[0].pfnWndProc32, 4,
                                          (uint32_t)hwnd, msg, mp1, mp2);
    }
    return 0;
}


typedef ULONG (CDECL *PFN_OS2_WP)(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
extern void ensure_pm_frame_class(void);
extern HMENU pmwin_build_hmenu_from_resource(ULONG hmod, ULONG idMenu);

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
    printf("[PMWIN] WinRegisterClass #%d '%s' proc32=%p style=0x%08X cbWnd=%lu\n",
           g_pm_class_count, cls->szClassName, pfnWndProc, flStyle, cbWindowData);
    fflush(stdout);
    return TRUE;
}

/* Helper: Map Common OS/2 PM class or registed classes  */
static const char* map_os2_wnd_class(const char *pszClass, OS2_PM_CLASS **out_pm_cls) {
    *out_pm_cls = NULL;
    if (!pszClass) return "WineOS2PMFrame";

    /* Atoms numéricos de 16/32 bits (ex: 0xFFFF0003) */
    if (((uintptr_t)pszClass & 0xFFFF0000U) == 0xFFFF0000U) {
        uint16_t atom = (uint16_t)((uintptr_t)pszClass & 0xFFFFU);
        switch (atom) {
            case 0x0002: return "COMBOBOX";
            case 0x0003: return "BUTTON";
            case 0x0004: return "WineOS2PMFrame"; /* WC_MENU */
            case 0x0005: return "STATIC";
            case 0x0006: return "EDIT";
            case 0x0007: return "LISTBOX";
            case 0x0008: return "SCROLLBAR";
            default:     return "WineOS2PMFrame";
        }
    }

    OS2_PM_CLASS *cls = find_pm_class(pszClass);
    if (cls) {
        *out_pm_cls = cls;
        return "WineOS2PMFrame";
    }
    return pszClass;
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
    HWND hwndClient = NULL;

    ensure_pm_frame_class();

    DWORD win_frame_style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    if (flStyle & 0x80000000U) { /* WS_VISIBLE at OS/2 PM */
        win_frame_style |= WS_VISIBLE;
    }

    hwnd = CreateWindowExA(
        0,
        "WineOS2PMFrame",
        (pszTitle && pszTitle[0]) ? pszTitle : "Wine OS/2 Presentation Manager",
        win_frame_style,
        CW_USEDEFAULT, CW_USEDEFAULT, 640, 480,
        parent,
        NULL,
        GetModuleHandleA(NULL),
        NULL
    );

    if (!hwnd) return 0;

    /* Associate resource menu if FCF_MENU (0x0004) is active */
    if (idResources != 0) {
        ULONG fcf = pflCreateFlags ? *pflCreateFlags : 0x0004U;
        if (fcf & 0x0004U) {
            HMENU hMenu = pmwin_build_hmenu_from_resource(hmod, idResources);
            if (hMenu) {
                SetMenu(hwnd, hMenu);
                SetPropA(hwnd, "WineOS2HMenu", (HANDLE)hMenu);
                DrawMenuBar(hwnd);
            }
        }
    }

    /* No OS/2 PM, só cria janela cliente se pszClientClass for explicitamente fornecida */
    if (pszClientClass && pszClientClass[0]) {
        hwndClient = CreateWindowExA(
            0,
            "WineOS2PMFrame",
            "",
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
            0, 0, 640, 480,
            hwnd,
            (HMENU)0x8008U,
            GetModuleHandleA(NULL),
            NULL
        );

        if (hwndClient) {
            g_active_pm_client_hwnd = hwndClient;
            OS2_PM_CLASS *cls = find_pm_class(pszClientClass);

            OS2_CREATESTRUCT *pcs = (OS2_CREATESTRUCT *)HeapAlloc(
                GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(OS2_CREATESTRUCT)
            );
            if (pcs) {
                pcs->id         = 0x8008U; /* FID_CLIENT */
                pcs->cx         = 640;
                pcs->cy         = 480;
                pcs->flStyle    = styleClient;
                pcs->pszText    = (PSZ)(pszTitle ? pszTitle : "");
                pcs->pszClass   = (PSZ)(cls ? cls->szClassName : pszClientClass);
                pcs->hwndParent = (ULONG)(uintptr_t)hwnd;
            }

            if (cls && (cls->wp16_sel || cls->wp16_off)) {
                SetPropA(hwndClient, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)cls->wp16_sel);
                SetPropA(hwndClient, "WineOS2Wp16Off", (HANDLE)(uintptr_t)cls->wp16_off);
                pmwin_call_wndproc16(cls->wp16_sel, cls->wp16_off,
                                     (ULONG)(uintptr_t)hwndClient, OS2_WM_CREATE, 0, (ULONG)(uintptr_t)pcs);
                InvalidateRect(hwndClient, NULL, TRUE);
            } else if (cls && cls->pfnWndProc32) {
                SetPropA(hwndClient, "WineOS2SubProc", (HANDLE)(uintptr_t)cls->pfnWndProc32);
                os2_386_call_guest((void *)(uintptr_t)cls->pfnWndProc32, 4,
                                   (uint32_t)(uintptr_t)hwndClient, OS2_WM_CREATE, 0, (uint32_t)(uintptr_t)pcs);
                InvalidateRect(hwndClient, NULL, TRUE);
            }
        }
    }

    if (phwndClient) {
        *phwndClient = (ULONG)(uintptr_t)hwndClient;
    }

    printf("[PMWIN] WinCreateStdWindow parent=0x%08X cls='%s' id=%u -> frame=0x%08X client=0x%08X (err=%lu)\n",
           hwndParent, pszClientClass ? pszClientClass : "", idResources,
           (ULONG)(uintptr_t)hwnd, (ULONG)(uintptr_t)hwndClient, hwnd ? 0UL : GetLastError());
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
    HWND target = (HWND)(uintptr_t)hwnd;
    ShowWindow(target, fNewVisibility ? SW_SHOW : SW_HIDE);

    /* Se houver janela cliente com WM_CREATE pendente, dispara agora que o frame já existe */
    HWND hClient = GetDlgItem(target, 0x8008U);
    if (hClient && RemovePropA(hClient, "WineOS2PendingCreate")) {
        RECT rcC = {0};
        GetClientRect(hClient, &rcC);

        OS2_CREATESTRUCT cs;
        memset(&cs, 0, sizeof(cs));
        cs.id         = 0x8008U;
        cs.cx         = rcC.right - rcC.left;
        cs.cy         = rcC.bottom - rcC.top;
        cs.pszClass   = (PSZ)"WC_CLIENT";
        cs.hwndParent = hwnd;

        uint16_t sel = (uint16_t)(uintptr_t)GetPropA(hClient, "WineOS2Wp16Sel");
        uint16_t off = (uint16_t)(uintptr_t)GetPropA(hClient, "WineOS2Wp16Off");
        PFN_OS2_WP pfn32 = (PFN_OS2_WP)GetPropA(hClient, "WineOS2SubProc");

        if (sel || off) {
            pmwin_call_wndproc16(sel, off, (ULONG)(uintptr_t)hClient, OS2_WM_CREATE, 0, (ULONG)(uintptr_t)&cs);
        } else if (pfn32) {
            os2_386_call_guest((void *)pfn32, 4,
                               (uint32_t)(uintptr_t)hClient, OS2_WM_CREATE, 0, (uint32_t)(uintptr_t)&cs);
        }
        InvalidateRect(hClient, NULL, TRUE);
        UpdateWindow(hClient);
    }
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
        win_y = screen_h - win_y - win_cy;
        if (win_y < 0) win_y = 40;
        if (win_x < 0) win_x = 40;
    }

    if (fl & 0x0008) uFlags |= SWP_SHOWWINDOW; /* SWP_SHOW */
    if (fl & 0x0010) uFlags |= SWP_HIDEWINDOW; /* SWP_HIDE */

    HWND target = (HWND)(uintptr_t)hwnd;
    SetWindowPos(target, (HWND)(uintptr_t)hwndInsertBehind,
                 win_x, win_y, win_cx, win_cy, uFlags);

    /* Sync child window size (FID_CLIENT) */
    HWND hClient = GetDlgItem(target, 0x8008);
    if (hClient) {
        RECT rcClient;
        if (GetClientRect(target, &rcClient)) {
            MoveWindow(hClient, 0, 0, rcClient.right - rcClient.left, rcClient.bottom - rcClient.top, TRUE);
        }
    }

    if (fl & 0x0008) {
        ShowWindow(target, SW_SHOW);
        UpdateWindow(target);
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

ULONG CDECL os2_WinWindowFromID(ULONG hwndParent, ULONG id) {
    HWND child;
    if (!hwndParent) return 0;
    if (id == 0x8005U) { /* FID_MENU */
        HMENU hMenu = (HMENU)GetPropA((HWND)(uintptr_t)hwndParent, "WineOS2HMenu");
        if (!hMenu) hMenu = GetMenu((HWND)(uintptr_t)hwndParent);
        return hMenu ? (ULONG)(uintptr_t)hMenu : 0;
    }
    child = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndParent, (int)id, 0);
    return (ULONG)(uintptr_t)child;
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
    HWND target = (HWND)(uintptr_t)hwnd;
    BOOL ok = SetWindowTextA(target, pszText ? pszText : "");

    /* No OS/2 PM, WinSetWindowText num WC_ENTRYFIELD (EDIT) dispara WM_CONTROL (EN_CHANGE) para o pai */
    char cls[32] = {0};
    GetClassNameA(target, cls, sizeof(cls));
    if (_stricmp(cls, "EDIT") == 0) {
        HWND parent = GetParent(target);
        int id = GetDlgCtrlID(target);
        if (parent && id > 0) {
            SendMessageA(parent, WM_COMMAND, MAKEWPARAM((WORD)id, EN_CHANGE), (LPARAM)target);
        }
    }
    return ok ? TRUE : FALSE;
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

ULONG CDECL os2_WinDefWindowProc(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    HWND target = (HWND)(uintptr_t)hwnd;
    switch (msg) {
        case 0x0020: /* OS2_WM_COMMAND */
        case 0x0021: /* OS2_WM_SYSCOMMAND */ {
         if (target && IsWindow(target)) {
         HWND hClient = GetDlgItem(target, 0x8008U);
          if (!hClient && g_active_pm_client_hwnd && IsWindow(g_active_pm_client_hwnd)) {
            hClient = g_active_pm_client_hwnd;
          }
          if (hClient && hClient != target) {
            return (ULONG)SendMessageA(hClient,
                (msg == 0x0020) ? WM_COMMAND : WM_SYSCOMMAND,
                MAKEWPARAM((uint16_t)(mp1 & 0xFFFFU), 0),
                (mp2 == 0x0001U) ? (LPARAM)target : 0);
         }
        }
         return 0;
        }

        case 0x0023: /* OS2_WM_PAINT */
        case 0x003B: /* OS2_WM_INITDLG */
        case 0x007A: /* OS2_WM_CHAR */
        case 0x007E: /* OS2_WM_VRNENABLED */
        case 0x007F: /* OS2_WM_VRNDISABLED */
            return 0;
        case 0x0029: /* OS2_WM_CLOSE */
            PostMessageA(target, WM_CLOSE, 0, 0);
            return 0;
        default:
            break;
    }
    return (ULONG)DefWindowProcA(target, (UINT)msg,
                                 (WPARAM)mp1, (LPARAM)mp2);
}


/* Win32CreateWindow (#909) */
ULONG CDECL os2_WinCreateWindow(ULONG hwndParent, const char *pszClass, const char *pszName,
                                ULONG flStyle, LONG x, LONG y, LONG cx, LONG cy,
                                ULONG hwndOwner, ULONG hwndInsertBehind, ULONG id,
                                PVOID pCtlData, PVOID pPresParams) {
    ensure_pm_frame_class();

    HWND parent = map_os2_parent(hwndParent);
    OS2_PM_CLASS *pm_cls = NULL;
    const char *win_cls = map_os2_wnd_class(pszClass, &pm_cls);

    DWORD win_style = (parent != NULL) ? (WS_CHILD | WS_CLIPSIBLINGS) : WS_OVERLAPPEDWINDOW;
    if (flStyle & 0x80000000U) win_style |= WS_VISIBLE;  /* WS_VISIBLE no OS/2 */
    if (flStyle & 0x40000000U) win_style |= WS_DISABLED; /* WS_DISABLED no OS/2 */
    if (flStyle & 0x04000000U) win_style |= WS_CLIPCHILDREN;

    int win_x  = (cx <= 0 && cy <= 0 && parent == NULL) ? CW_USEDEFAULT : (int)x;
    int win_y  = (cx <= 0 && cy <= 0 && parent == NULL) ? CW_USEDEFAULT : (int)y;
    int win_cx = (cx > 0) ? (int)cx : ((parent == NULL) ? 640 : 0);
    int win_cy = (cy > 0) ? (int)cy : ((parent == NULL) ? 480 : 0);

    /* Convert Y coordinate of OS/2 (bottom->top) to Win32 (top->bottom) */
    if (win_y != CW_USEDEFAULT) {
        int ref_h = GetSystemMetrics(SM_CYSCREEN);
        if (parent) {
            RECT rcP;
            if (GetClientRect(parent, &rcP)) ref_h = rcP.bottom - rcP.top;
        }
        win_y = ref_h - (int)y - win_cy;
        if (win_y < 0 && parent == NULL) win_y = 40;
    }

    HWND hwnd = CreateWindowExA(
        0,
        win_cls,
        pszName ? pszName : "",
        win_style,
        win_x, win_y, win_cx, win_cy,
        parent,
        (HMENU)(uintptr_t)id,
        GetModuleHandleA(NULL),
        NULL
    );

    if (!hwnd) return 0;

    if (id == 0x8008U) { /* FID_CLIENT */
        g_active_pm_client_hwnd = hwnd;
    }

    if (hwndInsertBehind > 2) {
        SetWindowPos(hwnd, (HWND)(uintptr_t)hwndInsertBehind, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    }

    OS2_CREATESTRUCT cs;
    memset(&cs, 0, sizeof(cs));
    cs.pPresParams      = pPresParams;
    cs.pCtlData         = pCtlData;
    cs.id               = id;
    cs.hwndInsertBehind = hwndInsertBehind;
    cs.hwndOwner        = hwndOwner;
    cs.cy               = win_cy;
    cs.cx               = win_cx;
    cs.y                = (LONG)y;
    cs.x                = (LONG)x;
    cs.flStyle          = flStyle;
    cs.pszText          = (PSZ)(pszName ? pszName : "");
    cs.pszClass         = (PSZ)(pm_cls ? pm_cls->szClassName : "");
    cs.hwndParent       = hwndParent;

    if (pm_cls) {
        g_active_pm_client_hwnd = hwnd;
        if (pm_cls->wp16_sel || pm_cls->wp16_off) {
            SetPropA(hwnd, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)pm_cls->wp16_sel);
            SetPropA(hwnd, "WineOS2Wp16Off", (HANDLE)(uintptr_t)pm_cls->wp16_off);
            pmwin_call_wndproc16(pm_cls->wp16_sel, pm_cls->wp16_off,
                                 (ULONG)(uintptr_t)hwnd, OS2_WM_CREATE,
                                 (ULONG)(uintptr_t)pCtlData, (ULONG)(uintptr_t)&cs);
        } else if (pm_cls->pfnWndProc32) {
            SetPropA(hwnd, "WineOS2SubProc", (HANDLE)(uintptr_t)pm_cls->pfnWndProc32);
            os2_386_call_guest((void*)(uintptr_t)pm_cls->pfnWndProc32, 4,
                               (uint32_t)(uintptr_t)hwnd, OS2_WM_CREATE,
                               (uint32_t)(uintptr_t)pCtlData, (uint32_t)(uintptr_t)&cs);
        }
    }

    printf("[PMWIN] WinCreateWindow parent=0x%08X cls='%s' id=%u -> hwnd=0x%08X\n",
           hwndParent, (((uintptr_t)pszClass & 0xFFFF0000U) == 0xFFFF0000U) ? "#ATOM" : (pszClass ? pszClass : ""),
           id, (ULONG)(uintptr_t)hwnd);
    fflush(stdout);
    return (ULONG)(uintptr_t)hwnd;
}


/* WinFillRect (#743 / 16-bit #173) */
BOOL32 CDECL os2_WinFillRect(ULONG hps, POS2_RECTL prcl, LONG lColor) {
    HDC hdc = (HDC)(uintptr_t)hps;
    HWND hwnd = WindowFromDC(hdc);
    RECT rcWin, rcClient;
    HBRUSH hBrush;

    if (!hdc || !prcl) return FALSE;

    rcWin.left   = prcl->xLeft;
    rcWin.right  = prcl->xRight;

    /* Invert Y axis of OS/2 (down->up) to Win32 (up->down) if had  HWND */
    if (hwnd && GetClientRect(hwnd, &rcClient)) {
        int h = rcClient.bottom - rcClient.top;
        rcWin.top    = h - prcl->yTop;
        rcWin.bottom = h - prcl->yBottom;
    } else {
        rcWin.top    = prcl->yBottom;
        rcWin.bottom = prcl->yTop;
    }

    hBrush = CreateSolidBrush(map_os2_color_to_win32(lColor));
    FillRect(hdc, &rcWin, hBrush);
    DeleteObject(hBrush);
    return TRUE;
}

/* WinInvalidateRect (#765 / 16-bit #47) */
BOOL32 CDECL os2_WinInvalidateRect(ULONG hwnd, POS2_RECTL prcl, BOOL32 fIncludeChildren) {
    HWND target = (HWND)(uintptr_t)hwnd;
    RECT rcWin, rcClient;

    if (!target) return FALSE;
    if (!prcl) {
        return InvalidateRect(target, NULL, TRUE) ? TRUE : FALSE;
    }

    GetClientRect(target, &rcClient);
    int h = rcClient.bottom - rcClient.top;
    rcWin.left   = prcl->xLeft;
    rcWin.right  = prcl->xRight;
    rcWin.top    = h - prcl->yTop;
    rcWin.bottom = h - prcl->yBottom;

    return InvalidateRect(target, &rcWin, TRUE) ? TRUE : FALSE;
}

/* WinQueryWindowProcess (#838 / 16-bit #27) */
BOOL32 CDECL os2_WinQueryWindowProcess(ULONG hwnd, PULONG ppid, PULONG ptid) {
    DWORD pid = 0, tid = 0;
    if (!hwnd) return FALSE;
    tid = GetWindowThreadProcessId((HWND)(uintptr_t)hwnd, &pid);
    if (ppid) *ppid = (ULONG)pid;
    if (ptid) *ptid = (ULONG)tid;
    return (tid != 0) ? TRUE : FALSE;
}

/* WinSetCapture (#853 / 16-bit #75) */
BOOL32 CDECL os2_WinSetCapture(ULONG hwndDesktop, ULONG hwnd) {
    if (hwnd == 0) {
        return ReleaseCapture() ? TRUE : FALSE;
    }
    SetCapture((HWND)(uintptr_t)hwnd);
    return TRUE;
}

/* WinStartTimer (#885 / 16-bit #84) */
ULONG CDECL os2_WinStartTimer(ULONG hab, ULONG hwnd, ULONG idTimer, ULONG dtTimeout) {
    if (!hwnd) return 0;
    return (ULONG)SetTimer((HWND)(uintptr_t)hwnd, (UINT_PTR)idTimer, (UINT)dtTimeout, NULL);
}

/* WinStopTimer (#886 / 16-bit #85) */
BOOL32 CDECL os2_WinStopTimer(ULONG hab, ULONG hwnd, ULONG idTimer) {
    if (!hwnd) return FALSE;
    return KillTimer((HWND)(uintptr_t)hwnd, (UINT_PTR)idTimer) ? TRUE : FALSE;
}

/* WinLoadPointer (#780 / 16-bit #87) */
ULONG CDECL os2_WinLoadPointer(ULONG hwndDesktop, ULONG hmod, ULONG idres) {
    return (ULONG)(uintptr_t)LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
}

/* WinDestroyPointer (#727 / 16-bit #89) */
BOOL32 CDECL os2_WinDestroyPointer(ULONG hptr) {
    return TRUE;
}

/* WinSetPointer (#867 / 16-bit #92) */
BOOL32 CDECL os2_WinSetPointer(ULONG hwndDesktop, ULONG hptrNew) {
    if (hptrNew) {
        SetCursor((HCURSOR)(uintptr_t)hptrNew);
    }
    return TRUE;
}

/* WinDrawPointer (#734 / 16-bit #177) */
BOOL32 CDECL os2_WinDrawPointer(ULONG hps, LONG x, LONG y, ULONG hptr, ULONG fs) {
    return TRUE;
}

/* WinSetPointerPos (#868 / 16-bit #95) */
BOOL32 CDECL os2_WinSetPointerPos(ULONG hwndDesktop, LONG x, LONG y) {
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    /* Convert Y from OS/2 (0 bottom) para Win32 (0 up) */
    int win_y = screen_h - (int)y - 1;
    return SetCursorPos((int)x, win_y) ? TRUE : FALSE;
}

/* WinQueryPointerPos (#819 / 16-bit #96) */
BOOL32 CDECL os2_WinQueryPointerPos(ULONG hwndDesktop, POS2_POINTL pptl) {
    POINT pt;
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    if (!pptl) return FALSE;
    if (!GetCursorPos(&pt)) return FALSE;

    pptl->x = pt.x;
    pptl->y = screen_h - pt.y - 1;
    return TRUE;
}

/* Win32QueryVisibleRegion (#1000) */
ULONG CDECL os2_WinQueryVisibleRegion(ULONG hwnd, ULONG hrgn) {
    (void)hwnd;
    (void)hrgn;
    /* RGN_RECT (1) means that the client window is filled with a single rectangle */
    return 1;
}

/* WinSetVisibleRegionNotify (#1001) */
BOOL32 CDECL os2_WinSetVisibleRegionNotify(ULONG hwnd, BOOL32 fEnable) {
    if (!hwnd) return FALSE;
    HWND target = (HWND)(uintptr_t)hwnd;
    if (fEnable) {
        /* Mandatory sync eveny: any game should initialize video buffer pointer, before creating the render thread */
        PostMessageA(target, 0x007E, (WPARAM)TRUE, 0);
    } else {
        PostMessageA(target, 0x007F, (WPARAM)FALSE, 0);
    }
    return TRUE;
}

ULONG CDECL os2_WinGetPS(ULONG hwnd) {
    return (ULONG)(uintptr_t)GetDC((HWND)(uintptr_t)hwnd);
}

BOOL32 CDECL os2_WinReleasePS(ULONG hps) {
    HDC hdc = (HDC)(uintptr_t)hps;
    return ReleaseDC(WindowFromDC(hdc), hdc) ? 1 : 0;
}

ULONG CDECL os2_WinOpenWindowDC(ULONG hwnd) {
    return (ULONG)(uintptr_t)GetDC((HWND)(uintptr_t)hwnd);
}

ULONG CDECL os2_WinQueryWindowDC(ULONG hwnd) {
    return (ULONG)(uintptr_t)GetDC((HWND)(uintptr_t)hwnd);
}

ULONG CDECL os2_WinQueryDesktopWindow(ULONG hab) {
    (void)hab;
    return (ULONG)(uintptr_t)GetDesktopWindow();
}

BOOL32 CDECL os2_WinMapWindowPoints(ULONG hwndFrom, ULONG hwndTo, PVOID prgptl, LONG cwpt) {
    POINT *pts = (POINT *)prgptl;
    HWND hFrom = (hwndFrom == 1) ? GetDesktopWindow() : (HWND)(uintptr_t)hwndFrom;
    HWND hTo   = (hwndTo == 1)   ? GetDesktopWindow() : (HWND)(uintptr_t)hwndTo;

    if (!pts || cwpt <= 0) return 0;

    RECT rcFrom = {0}, rcTo = {0};
    GetClientRect(hFrom, &rcFrom);
    GetClientRect(hTo, &rcTo);

    for (LONG i = 0; i < cwpt; i++) pts[i].y = rcFrom.bottom - pts[i].y;
    MapWindowPoints(hFrom, hTo, pts, (UINT)cwpt);
    for (LONG i = 0; i < cwpt; i++) pts[i].y = rcTo.bottom - pts[i].y;
    return 1;
}

ULONG CDECL os2_WinQuerySysPointer(ULONG hwndDesktop, LONG iptr, BOOL32 fLoad) {
    LPCSTR id = (LPCSTR)IDC_ARROW;
    (void)hwndDesktop; (void)fLoad;

    if (iptr == 2) id = (LPCSTR)IDC_WAIT;
    else if (iptr == 3) id = (LPCSTR)IDC_IBEAM;
    return (ULONG)(uintptr_t)LoadCursorA(NULL, id);
}


BOOL32 CDECL os2_WinShowCursor(ULONG hwnd, BOOL32 fShow) {
    HWND h = (HWND)(uintptr_t)hwnd;
    return (fShow ? ShowCaret(h) : HideCaret(h)) ? 1 : 0;
}

BOOL32 CDECL os2_WinShowPointer(ULONG hwndDesktop, BOOL32 fShow) {
    (void)hwndDesktop;
    ShowCursor(fShow ? TRUE : FALSE);
    return 1;
}

/* Win32QueryWindowText (#841) */
LONG CDECL os2_WinQueryWindowText(ULONG hwnd, LONG cchBufferMax, PSZ pszBuffer) {
    if (!pszBuffer || cchBufferMax <= 0) return 0;
    pszBuffer[0] = '\0';
    if (!hwnd) return 0;
    return (LONG)GetWindowTextA((HWND)(uintptr_t)hwnd, (LPSTR)pszBuffer, (int)cchBufferMax);
}

/* Win32QueryCapture (#804) */
ULONG CDECL os2_WinQueryCapture(ULONG hwndDesktop) {
    (void)hwndDesktop;
    HWND hCap = GetCapture();
    return hCap ? (ULONG)(uintptr_t)hCap : 0;
}

/* Win32GetKeyState (#752) */
LONG CDECL os2_WinGetKeyState(ULONG hwndDesktop, LONG vkey) {
    (void)hwndDesktop;
    int win_vk = (int)vkey;
    /* Mapeia Virtual Keys comuns do OS/2 PM (VK_*) para Win32 */
    switch (vkey) {
        case 0x05: win_vk = VK_SHIFT;   break; /* VK_SHIFT */
        case 0x06: win_vk = VK_CONTROL; break; /* VK_CTRL */
        case 0x07: win_vk = VK_MENU;    break; /* VK_ALT */
        case 0x08: win_vk = VK_PAUSE;   break; /* VK_PAUSE */
        case 0x09: win_vk = VK_CAPITAL; break; /* VK_CAPSLOCK */
        case 0x0A: win_vk = VK_NUMLOCK; break; /* VK_NUMLOCK */
        case 0x0B: win_vk = VK_SCROLL;  break; /* VK_SCRLLOCK */
        case 0x0E: win_vk = VK_BACK;    break; /* VK_BACKSPACE */
        case 0x0F: win_vk = VK_TAB;     break; /* VK_TAB */
        case 0x11: win_vk = VK_RETURN;  break; /* VK_NEWLINE */
        case 0x12: win_vk = VK_RETURN;  break; /* VK_ENTER */
        case 0x13: win_vk = VK_ESCAPE;  break; /* VK_ESC */
        case 0x14: win_vk = VK_SPACE;   break; /* VK_SPACE */
        case 0x15: win_vk = VK_PRIOR;   break; /* VK_PAGEUP */
        case 0x16: win_vk = VK_NEXT;    break; /* VK_PAGEDOWN */
        case 0x17: win_vk = VK_END;     break; /* VK_END */
        case 0x18: win_vk = VK_HOME;    break; /* VK_HOME */
        case 0x19: win_vk = VK_LEFT;    break; /* VK_LEFT */
        case 0x1A: win_vk = VK_UP;      break; /* VK_UP */
        case 0x1B: win_vk = VK_RIGHT;   break; /* VK_RIGHT */
        case 0x1C: win_vk = VK_DOWN;    break; /* VK_DOWN */
        case 0x1E: win_vk = VK_INSERT;  break; /* VK_INSERT */
        case 0x1F: win_vk = VK_DELETE;  break; /* VK_DELETE */
        default:
            /* VK_F1..VK_F12 no OS/2 sao 0x20..0x2B */
            if (vkey >= 0x20 && vkey <= 0x2B) {
                win_vk = VK_F1 + (int)(vkey - 0x20);
            }
            break;
    }
    return (LONG)GetKeyState(win_vk);
}

/* Win32Alarm (#701) */
BOOL32 CDECL os2_WinAlarm(ULONG hwndDesktop, ULONG rgfType) {
    (void)hwndDesktop; (void)rgfType;
    MessageBeep(MB_OK);
    return TRUE;
}

/* WinEnableWindow (#735 / 16-bit #11) */
BOOL32 CDECL os2_WinEnableWindow(ULONG hwnd, BOOL32 fEnable) {
    if (!hwnd) return FALSE;
    EnableWindow((HWND)(uintptr_t)hwnd, fEnable ? TRUE : FALSE);
    return TRUE;
}

/* WinEnableWindowUpdate (#736 / 16-bit #13) */
BOOL32 CDECL os2_WinEnableWindowUpdate(ULONG hwnd, BOOL32 fEnable, BOOL32 fVisible) {
    if (!hwnd) return FALSE;
    HWND target = (HWND)(uintptr_t)hwnd;
    EnableWindow(target, fEnable ? TRUE : FALSE);
    ShowWindow(target, fVisible ? SW_SHOW : SW_HIDE);
    if (fVisible) InvalidateRect(target, NULL, TRUE);
    return TRUE;
}

/* WinDrawText (#913 / 16-bit #267) */
LONG CDECL os2_WinDrawText(ULONG hps, LONG cchText, const char *lpchText,
                           POS2_RECTL prcl, LONG clrFore, LONG clrBack, ULONG rgfCmd) {
    HDC hdc = (HDC)(uintptr_t)hps;
    HWND hwnd = WindowFromDC(hdc);
    RECT rcWin, rcClient;
    char text_buf[1024];
    int len = 0;

    if (!hdc || !lpchText || !prcl) return 0;

    if (cchText < 0) {
        len = (int)strlen(lpchText);
    } else {
        len = (int)cchText;
    }
    if (len <= 0) return 0;
    if (len >= (int)sizeof(text_buf)) len = (int)sizeof(text_buf) - 1;

    /* Converte CP850/OEM do OS/2 para ANSI Win32 e '~' para '&' se DT_MNEMONIC */
    char oem_tmp[1024];
    int j = 0;
    for (int i = 0; i < len && j < (int)sizeof(oem_tmp) - 1; i++) {
        if ((rgfCmd & 0x2000U) && lpchText[i] == '~') { /* DT_MNEMONIC */
            oem_tmp[j++] = '&';
        } else {
            oem_tmp[j++] = lpchText[i];
        }
    }
    oem_tmp[j] = '\0';
    OemToCharBuffA(oem_tmp, text_buf, (DWORD)j);
    text_buf[j] = '\0';

    /* Inverte eixo Y do OS/2 (bottom->top) para Win32 (top->bottom) */
    rcWin.left  = prcl->xLeft;
    rcWin.right = prcl->xRight;
    if (hwnd && GetClientRect(hwnd, &rcClient)) {
        int h = rcClient.bottom - rcClient.top;
        rcWin.top    = h - prcl->yTop;
        rcWin.bottom = h - prcl->yBottom;
    } else {
        rcWin.top    = prcl->yBottom;
        rcWin.bottom = prcl->yTop;
    }

    /* Mapeia flags DT_* do OS/2 PM para Win32 DrawTextA */
    UINT dt_flags = 0;
    if (rgfCmd & 0x0100U) dt_flags |= DT_CENTER;
    else if (rgfCmd & 0x0200U) dt_flags |= DT_RIGHT;
    else dt_flags |= DT_LEFT;

    if (rgfCmd & 0x0400U) dt_flags |= DT_VCENTER | DT_SINGLELINE;
    else if (rgfCmd & 0x0800U) dt_flags |= DT_BOTTOM | DT_SINGLELINE;
    else dt_flags |= DT_TOP;

    if (rgfCmd & 0x4000U) dt_flags |= DT_WORDBREAK;
    else if (!(dt_flags & DT_SINGLELINE)) dt_flags |= DT_SINGLELINE;

    if (!(rgfCmd & 0x2000U)) dt_flags |= DT_NOPREFIX;
    if (rgfCmd & 0x0010U)    dt_flags |= DT_CALCRECT; /* DT_QUERYEXTENT */

    if (rgfCmd & 0x0040U) { /* DT_ERASERECT */
        HBRUSH hBr = CreateSolidBrush(map_os2_color_to_win32(clrBack));
        FillRect(hdc, &rcWin, hBr);
        DeleteObject(hBr);
    }

    int old_bk = SetBkMode(hdc, (rgfCmd & 0x0080U) ? OPAQUE : TRANSPARENT); /* DT_TEXTATTRS */
    COLORREF old_fg = SetTextColor(hdc, map_os2_color_to_win32(clrFore));
    COLORREF old_bg = SetBkColor(hdc, map_os2_color_to_win32(clrBack));

    int height = DrawTextA(hdc, text_buf, j, &rcWin, dt_flags);

    SetTextColor(hdc, old_fg);
    SetBkColor(hdc, old_bg);
    SetBkMode(hdc, old_bk);

    if (rgfCmd & 0x0010U) { /* Devolve retângulo calculado se DT_QUERYEXTENT */
        prcl->xRight = rcWin.right;
        if (hwnd && GetClientRect(hwnd, &rcClient)) {
            int h = rcClient.bottom - rcClient.top;
            prcl->yBottom = h - rcWin.bottom;
        } else {
            prcl->yTop = rcWin.bottom;
        }
    }

    return (height > 0) ? (LONG)j : 0;
}

/* WinQueryWindowPtr (#839 / 16-bit #269) */
PVOID CDECL os2_WinQueryWindowPtr(ULONG hwnd, LONG index) {
    HWND target = (HWND)(uintptr_t)hwnd;
    if (!target) return NULL;

    if (index == OS2_QWL_USER) { /* 0 */
        return (PVOID)GetWindowLongPtrA(target, GWLP_USERDATA);
    }
    if (index == -2) { /* QWP_PFNWP */
        uint16_t sel = (uint16_t)(uintptr_t)GetPropA(target, "WineOS2Wp16Sel");
        uint16_t off = (uint16_t)(uintptr_t)GetPropA(target, "WineOS2Wp16Off");
        if (sel || off) {
            return (PVOID)(uintptr_t)(((uint32_t)sel << 16) | off);
        }
        PVOID sub = (PVOID)GetPropA(target, "WineOS2SubProc");
        if (sub) return sub;
        return (PVOID)GetPropA(target, "WineOS2DlgProc");
    }
    return (PVOID)GetWindowLongPtrA(target, (int)index);
}

/* WinSetWindowPtr (#876 / 16-bit #270) */
BOOL32 CDECL os2_WinSetWindowPtr(ULONG hwnd, LONG index, PVOID p) {
    HWND target = (HWND)(uintptr_t)hwnd;
    if (!target) return FALSE;

    if (index == OS2_QWL_USER) { /* 0 */
        SetWindowLongPtrA(target, GWLP_USERDATA, (LONG_PTR)p);
        return TRUE;
    }
    if (index == -2) { /* QWP_PFNWP */
        uint32_t val = (uint32_t)(uintptr_t)p;
        /* Se vier de código 16-bit, atualiza os seletores 16-bit se já estiver em modo 16-bit */
        if (GetPropA(target, "WineOS2Wp16Sel") || GetPropA(target, "WineOS2Wp16Off")) {
            SetPropA(target, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)((val >> 16) & 0xFFFFU));
            SetPropA(target, "WineOS2Wp16Off", (HANDLE)(uintptr_t)(val & 0xFFFFU));
        } else {
            SetPropA(target, "WineOS2SubProc", (HANDLE)p);
        }
        return TRUE;
    }
    SetWindowLongPtrA(target, (int)index, (LONG_PTR)p);
    return TRUE;
}

/* WinInvalidateRegion (#766 / 16-bit #48) */
BOOL32 CDECL os2_WinInvalidateRegion(ULONG hwnd, ULONG hrgn, BOOL32 fIncludeChildren) {
    HWND target = (HWND)(uintptr_t)hwnd;
    (void)fIncludeChildren;
    if (!target) return FALSE;

    if (!hrgn || hrgn == 1) { /* HRGN_NULL / NULLREGION -> invalida toda a área cliente */
        return InvalidateRect(target, NULL, TRUE) ? TRUE : FALSE;
    }
    return InvalidateRgn(target, (HRGN)(uintptr_t)hrgn, TRUE) ? TRUE : FALSE;
}

/* WinSetActiveWindow (#851 / 16-bit #79) */
BOOL32 CDECL os2_WinSetActiveWindow(ULONG hwndDesktop, ULONG hwnd) {
    (void)hwndDesktop;
    if (!hwnd) return FALSE;
    HWND target = (HWND)(uintptr_t)hwnd;
    SetActiveWindow(target);
    BringWindowToTop(target);
    return TRUE;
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

uint32_t CDECL os2_Win32FillRect(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinFillRect(args[0], (POS2_RECTL)(uintptr_t)args[1], (LONG)args[2]);
}

uint32_t CDECL os2_Win32InvalidateRect(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinInvalidateRect(args[0], (POS2_RECTL)(uintptr_t)args[1], (BOOL32)args[2]);
}

uint32_t CDECL os2_Win32QueryWindowProcess(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowProcess(args[0], (PULONG)(uintptr_t)args[1], (PULONG)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Win32SetCapture(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetCapture(args[0], args[1]);
}

uint32_t CDECL os2_Win32StartTimer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinStartTimer(args[0], args[1], args[2], args[3]);
}

uint32_t CDECL os2_Win32StopTimer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinStopTimer(args[0], args[1], args[2]);
}

uint32_t CDECL os2_Win32LoadPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinLoadPointer(args[0], args[1], args[2]);
}

uint32_t CDECL os2_Win32DestroyPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDestroyPointer(args[0]);
}

uint32_t CDECL os2_Win32SetPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetPointer(args[0], args[1]);
}

uint32_t CDECL os2_Win32DrawPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDrawPointer(args[0], (LONG)args[1], (LONG)args[2], args[3], args[4]);
}

uint32_t CDECL os2_Win32SetPointerPos(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetPointerPos(args[0], (LONG)args[1], (LONG)args[2]);
}

uint32_t CDECL os2_Win32QueryPointerPos(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryPointerPos(args[0], (POS2_POINTL)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32QueryVisibleRegion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryVisibleRegion(args[0], args[1]);
}

uint32_t CDECL os2_Win32SetVisibleRegionNotify(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetVisibleRegionNotify(args[0], (BOOL32)args[1]);
}

/* #757: Win32GetPS(HWND hwnd) -> HPS */
uint32_t os2_Win32GetPS(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    HWND hwnd = (HWND)(uintptr_t)args[0];
    return (uint32_t)(uintptr_t)GetDC(hwnd);
}

/* #848: Win32ReleasePS(HPS hps) -> BOOL32 */
uint32_t os2_Win32ReleasePS(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    HDC hdc = (HDC)(uintptr_t)args[0];
    HWND hwnd = WindowFromDC(hdc);
    return ReleaseDC(hwnd, hdc) ? 1 : 0;
}

/* #794: Win32OpenWindowDC(HWND hwnd) -> HDC */
uint32_t os2_Win32OpenWindowDC(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    HWND hwnd = (HWND)(uintptr_t)args[0];
    return (uint32_t)(uintptr_t)GetDC(hwnd);
}

/* #835: Win32QueryWindowDC(HWND hwnd) -> HDC */
uint32_t os2_Win32QueryWindowDC(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    HWND hwnd = (HWND)(uintptr_t)args[0];
    return (uint32_t)(uintptr_t)GetDC(hwnd);
}

/* #813: Win32QueryDesktopWindow(HAB hab) -> HWND */
uint32_t os2_Win32QueryDesktopWindow(CPU386_STATE *cpu) {
    return (uint32_t)(uintptr_t)GetDesktopWindow();
}

/* #788: Win32MapWindowPoints(HWND hwndFrom, HWND hwndTo, PPOINTL prgptl, LONG cwpt) -> BOOL32 */
uint32_t CDECL os2_Win32MapWindowPoints(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinMapWindowPoints(args[0], args[1], (PVOID)(uintptr_t)args[2], (LONG)args[3]);
}

/* #828: Win32QuerySysPointer(HWND hwndDesktop, LONG iptr, BOOL32 fLoad) -> HPOINTER */
uint32_t CDECL os2_Win32QuerySysPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQuerySysPointer(args[0], (LONG)args[1], (BOOL32)args[2]);
}

/* #880: Win32ShowCursor(HWND hwnd, BOOL32 fShow) -> BOOL32 */
uint32_t CDECL os2_Win32ShowCursor(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinShowCursor(args[0], (BOOL32)args[1]);
}

/* #881: Win32ShowPointer(HWND hwndDesktop, BOOL32 fShow) -> BOOL32 */
uint32_t CDECL os2_Win32ShowPointer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinShowPointer(args[0], (BOOL32)args[1]);
}

uint32_t CDECL os2_Win32QueryWindowText(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryWindowText(args[0], (LONG)args[1], (PSZ)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Win32QueryCapture(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryCapture(args[0]);
}

uint32_t CDECL os2_Win32GetKeyState(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinGetKeyState(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32Alarm(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinAlarm(args[0], args[1]);
}

uint32_t CDECL os2_Win32CreateWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateWindow(
        args[0],
        (const char *)(uintptr_t)args[1],
        (const char *)(uintptr_t)args[2],
        args[3],
        (LONG)args[4], (LONG)args[5], (LONG)args[6], (LONG)args[7],
        args[8], args[9], args[10],
        (PVOID)(uintptr_t)args[11],
        (PVOID)(uintptr_t)args[12]
    );
}

uint32_t CDECL os2_Win32EnableWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinEnableWindow(args[0], (BOOL32)args[1]);
}

uint32_t CDECL os2_Win32EnableWindowUpdate(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinEnableWindowUpdate(args[0], (BOOL32)args[1], (BOOL32)args[2]);
}

uint32_t CDECL os2_Win32DrawText(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDrawText(
        args[0],
        (LONG)args[1],
        (const char *)(uintptr_t)args[2],
        (POS2_RECTL)(uintptr_t)args[3],
        (LONG)args[4],
        (LONG)args[5],
        args[6]
    );
}

uint32_t CDECL os2_Win32QueryWindowPtr(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)(uintptr_t)os2_WinQueryWindowPtr(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32SetWindowPtr(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetWindowPtr(args[0], (LONG)args[1], (PVOID)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Win32InvalidateRegion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinInvalidateRegion(args[0], args[1], (BOOL32)args[2]);
}

uint32_t CDECL os2_Win32SetActiveWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetActiveWindow(args[0], args[1]);
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Win16CreateStdWindow (Ord 140) -> 32 bytes only!
 * HWND APIENTRY WinCreateStdWindow(HWND hwndParent, ULONG flStyle, PULONG pflCreateFlags,
 *                                  PSZ pszClientClass, PSZ pszTitle, ULONG styleClient,
 *                                  HMODULE hmod, USHORT idResources, PHWND phwndClient) */
uint32_t CDECL os2_Win16CreateStdWindow(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 28);
    uint32_t flStyle     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 24);
    uint16_t fl_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 22);
    uint16_t fl_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 20);
    uint16_t cls_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t cls_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t tit_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t tit_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint32_t styleClient = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t hmod        = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idResources = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cli_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cli_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    uint32_t *pflCreate  = (fl_sel  || fl_off)  ? (uint32_t *)mode16to32(fl_sel, fl_off)   : NULL;
    const char *pszClass = (cls_sel || cls_off) ? (const char *)mode16to32(cls_sel, cls_off) : NULL;
    const char *pszTitle = (tit_sel || tit_off) ? (const char *)mode16to32(tit_sel, tit_off) : NULL;
    ULONG *phwndClient   = (cli_sel || cli_off) ? (ULONG *)mode16to32(cli_sel, cli_off)     : NULL;

    return cpu286_ret32(ctx, (uint32_t)os2_WinCreateStdWindow(
        hwndParent, flStyle, (PULONG)pflCreate,
        pszClass, pszTitle, styleClient,
        (ULONG)hmod, (ULONG)idResources, phwndClient
    ));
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

/* Win16FillRect (Ord 173) -> 12 bytes: (HPS hps, PRECTL prcl, LONG lColor) */
uint16_t CDECL os2_Win16FillRect(CPU286_Context *ctx) {
    uint32_t hps    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t rc_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t rc_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int32_t  lColor = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_RECTL prcl = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;
    return os2_WinFillRect(hps, prcl, (LONG)lColor) ? 1 : 0;
}

/* Win16InvalidateRect (Ord 47) -> 10 bytes: (HWND hwnd, PRECTL prcl, BOOL fIncludeChildren) */
uint16_t CDECL os2_Win16InvalidateRect(CPU286_Context *ctx) {
    uint32_t hwnd   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t rc_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rc_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fChild = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_RECTL prcl = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;
    return os2_WinInvalidateRect(hwnd, prcl, (BOOL32)fChild) ? 1 : 0;
}

/* Win16QueryWindowProcess (Ord 27) -> 12 bytes: (HWND hwnd, PPID ppid, PTID ptid) */
uint16_t CDECL os2_Win16QueryWindowProcess(CPU286_Context *ctx) {
    uint32_t hwnd     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t pid_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pid_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t tid_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t tid_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    ULONG pid = 0, tid = 0;
    BOOL32 rc = os2_WinQueryWindowProcess(hwnd, &pid, &tid);

    if (pid_sel || pid_off) {
        uint16_t *p16 = (uint16_t *)mode16to32(pid_sel, pid_off);
        if (p16) *p16 = (uint16_t)pid;
    }
    if (tid_sel || tid_off) {
        uint16_t *t16 = (uint16_t *)mode16to32(tid_sel, tid_off);
        if (t16) *t16 = (uint16_t)tid;
    }
    return rc ? 1 : 0;
}

/* Win16SetCapture (Ord 75) -> 8 bytes: (HWND hwndDesktop, HWND hwnd) */
uint16_t CDECL os2_Win16SetCapture(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hwnd        = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetCapture(hwndDesktop, hwnd) ? 1 : 0;
}

/* Win16StartTimer (Ord 84) -> 12 bytes: (HAB hab, HWND hwnd, USHORT idTimer, USHORT dtTimeout) */
uint16_t CDECL os2_Win16StartTimer(CPU286_Context *ctx) {
    uint32_t hab       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t hwnd      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t idTimer   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t dtTimeout = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_WinStartTimer(hab, hwnd, (ULONG)idTimer, (ULONG)dtTimeout);
}

/* Win16StopTimer (Ord 85) -> 10 bytes: (HAB hab, HWND hwnd, USHORT idTimer) */
uint16_t CDECL os2_Win16StopTimer(CPU286_Context *ctx) {
    uint32_t hab     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t idTimer = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinStopTimer(hab, hwnd, (ULONG)idTimer) ? 1 : 0;
}

/* Win16LoadPointer (Ord 87) -> 8 bytes: (HWND hwndDesktop, HMODULE hmod, USHORT idres) */
uint16_t CDECL os2_Win16LoadPointer(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t hmod        = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t idres       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG hptr = os2_WinLoadPointer(hwndDesktop, (ULONG)hmod, (ULONG)idres);
    return cpu286_ret32(ctx, (uint32_t)hptr);
}

/* Win16DestroyPointer (Ord 89) -> 4 bytes: (HPOINTER hptr) */
uint16_t CDECL os2_Win16DestroyPointer(CPU286_Context *ctx) {
    uint32_t hptr = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinDestroyPointer(hptr) ? 1 : 0;
}

/* Win16SetPointer (Ord 92) -> 8 bytes: (HWND hwndDesktop, HPOINTER hptrNew) */
uint16_t CDECL os2_Win16SetPointer(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hptrNew     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetPointer(hwndDesktop, hptrNew) ? 1 : 0;
}

/* Win16DrawPointer (Ord 177) -> 14 bytes: (HPS hps, SHORT x, SHORT y, HPOINTER hptr, USHORT fs) */
uint16_t CDECL os2_Win16DrawPointer(CPU286_Context *ctx) {
    uint32_t hps  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    int16_t  x    = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 8);
    int16_t  y    = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 6);
    uint32_t hptr = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fs   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinDrawPointer(hps, (LONG)x, (LONG)y, hptr, (ULONG)fs) ? 1 : 0;
}

/* Win16SetPointerPos (Ord 95) -> 8 bytes: (HWND hwndDesktop, SHORT x, SHORT y) */
uint16_t CDECL os2_Win16SetPointerPos(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int16_t  x           = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  y           = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetPointerPos(hwndDesktop, (LONG)x, (LONG)y) ? 1 : 0;
}

/* Win16QueryPointerPos (Ord 96) -> 8 bytes: (HWND hwndDesktop, PPOINTL pptl) */
uint16_t CDECL os2_Win16QueryPointerPos(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pt_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pt_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_POINTL pptl     = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return os2_WinQueryPointerPos(hwndDesktop, pptl) ? 1 : 0;
}

/* Win16CreateWindow (Ord 6) -> 38 bytes:
 * HWND APIENTRY WinCreateWindow(HWND hwndParent, PSZ pszClass, PSZ pszName, ULONG flStyle,
 *                               SHORT x, SHORT y, SHORT cx, SHORT cy,
 *                               HWND hwndOwner, HWND hwndInsertBehind, USHORT id,
 *                               PVOID pCtlData, PVOID pPresParams) */
uint32_t CDECL os2_Win16CreateWindow(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 34);
    uint16_t cls_sel          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 32);
    uint16_t cls_off          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 30);
    uint16_t nam_sel          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 28);
    uint16_t nam_off          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 26);
    uint32_t flStyle          = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 22);
    int16_t  x                = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 20);
    int16_t  y                = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 18);
    int16_t  cx               = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 16);
    int16_t  cy               = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 14);
    uint32_t hwndOwner        = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint32_t hwndInsertBehind = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t id               = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t ctl_sel          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t ctl_off          = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    /* Nota: pPresParams (4B) foi introduzido no OS/2 1.2/1.3 (42 bytes total).
       Se o programa passar 42 bytes, ajusta param_bytes no pmwin_main.c */

    const char *pszClass = (cls_sel == 0xFFFF)
        ? (const char *)(uintptr_t)(0xFFFF0000U | cls_off)
        : ((cls_sel || cls_off) ? (const char *)mode16to32(cls_sel, cls_off) : NULL);
    const char *pszName  = (nam_sel || nam_off) ? (const char *)mode16to32(nam_sel, nam_off) : NULL;
    PVOID pCtlData       = (ctl_sel || ctl_off) ? mode16to32(ctl_sel, ctl_off) : NULL;

    ULONG hwnd = os2_WinCreateWindow(hwndParent, pszClass, pszName, flStyle,
                                     (LONG)x, (LONG)y, (LONG)cx, (LONG)cy,
                                     hwndOwner, hwndInsertBehind, (ULONG)id, pCtlData, NULL);
    return cpu286_ret32(ctx, (uint32_t)hwnd);
}

/* Win16EnableWindow (Ord 11) -> 6 bytes */
uint16_t CDECL os2_Win16EnableWindow(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fEnable = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinEnableWindow(hwnd, (BOOL32)fEnable) ? 1 : 0;
}

/* Win16EnableWindowUpdate (Ord 14) -> 8 bytes */
uint16_t CDECL os2_Win16EnableWindowUpdate(CPU286_Context *ctx) {
    uint32_t hwnd     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t fEnable  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fVisible = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinEnableWindowUpdate(hwnd, (BOOL32)fEnable, (BOOL32)fVisible) ? 1 : 0;
}

/* Win16QueryDesktopWindow (Ord 1) -> 4 bytes */
uint32_t CDECL os2_Win16QueryDesktopWindow(CPU286_Context *ctx) {
    uint32_t hab = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQueryDesktopWindow(hab));
}

/* Win16QueryWindowDC (Ord 265) -> 4 bytes */
uint32_t CDECL os2_Win16QueryWindowDC(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQueryWindowDC(hwnd));
}

/* Win16GetPS (Ord 43) -> 4 bytes */
uint32_t CDECL os2_Win16GetPS(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinGetPS(hwnd));
}

/* Win16ReleasePS (Ord 44) -> 4 bytes */
uint16_t CDECL os2_Win16ReleasePS(CPU286_Context *ctx) {
    uint32_t hps = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinReleasePS(hps) ? 1 : 0;
}

/* Win16QueryWindowText (Ord 17) -> 10 bytes */
uint16_t CDECL os2_Win16QueryWindowText(CPU286_Context *ctx) {
    uint32_t hwnd         = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cchBufferMax = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PSZ pszBuffer         = (buf_sel || buf_off) ? (PSZ)mode16to32(buf_sel, buf_off) : NULL;
    return (uint16_t)os2_WinQueryWindowText(hwnd, (LONG)cchBufferMax, pszBuffer);
}

/* Win16ShowCursor (Ord 100) -> 6 bytes */
uint16_t CDECL os2_Win16ShowCursor(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fShow = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinShowCursor(hwnd, (BOOL32)fShow) ? 1 : 0;
}

/* Win16QueryCapture (Ord 76) -> 4 bytes */
uint32_t CDECL os2_Win16QueryCapture(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQueryCapture(hwndDesktop));
}

/* Win16GetKeyState (Ord 211) -> 6 bytes */
uint16_t CDECL os2_Win16GetKeyState(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  vkey        = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_WinGetKeyState(hwndDesktop, (LONG)vkey);
}

/* Win16QuerySysPointer (Ord 91) -> 8 bytes */
uint32_t CDECL os2_Win16QuerySysPointer(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    int16_t  iptr        = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fLoad       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQuerySysPointer(hwndDesktop, (LONG)iptr, (BOOL32)fLoad));
}

/* Win16ShowPointer (Ord 94) -> 6 bytes */
uint16_t CDECL os2_Win16ShowPointer(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fShow       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinShowPointer(hwndDesktop, (BOOL32)fShow) ? 1 : 0;
}

/* Win16MapWindowPoints (Ord 36) -> 14 bytes */
uint16_t CDECL os2_Win16MapWindowPoints(CPU286_Context *ctx) {
    uint32_t hwndFrom = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint32_t hwndTo   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pt_sel   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pt_off   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  cwpt     = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    PVOID prgptl      = (pt_sel || pt_off) ? mode16to32(pt_sel, pt_off) : NULL;
    return os2_WinMapWindowPoints(hwndFrom, hwndTo, prgptl, (LONG)cwpt) ? 1 : 0;
}

/* Win16Alarm (Ord 138) -> 6 bytes */
uint16_t CDECL os2_Win16Alarm(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rgfType     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinAlarm(hwndDesktop, (ULONG)rgfType) ? 1 : 0;
}

/* Win16OpenWindowDC (Ord 41) -> 4 bytes */
uint32_t CDECL os2_Win16OpenWindowDC(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinOpenWindowDC(hwnd));
}

/* Win16DrawText (Ord 267) -> 24 bytes:
 * SHORT APIENTRY WinDrawText(HPS hps, SHORT cchText, PCH lpchText, PRECTL prcl,
 *                            LONG clrFore, LONG clrBack, USHORT rgfCmd) */
uint16_t CDECL os2_Win16DrawText(CPU286_Context *ctx) {
    uint32_t hps      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 20);
    int16_t  cchText  = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t txt_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t txt_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t rc_sel   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t rc_off   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    int32_t  clrFore  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 6);
    int32_t  clrBack  = *(int32_t  *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t rgfCmd   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *lpchText = (txt_sel || txt_off) ? (const char *)mode16to32(txt_sel, txt_off) : NULL;
    POS2_RECTL prcl      = (rc_sel || rc_off)   ? (POS2_RECTL)mode16to32(rc_sel, rc_off)     : NULL;

    return (uint16_t)os2_WinDrawText(hps, (LONG)cchText, lpchText, prcl, (LONG)clrFore, (LONG)clrBack, (ULONG)rgfCmd);
}

/* Win16QueryWindowPtr (Ord 269) -> 6 bytes:
 * PVOID APIENTRY WinQueryWindowPtr(HWND hwnd, SHORT index) */
uint32_t CDECL os2_Win16QueryWindowPtr(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    PVOID ptr = os2_WinQueryWindowPtr(hwnd, (LONG)index);
    return cpu286_ret32(ctx, (uint32_t)(uintptr_t)ptr);
}

/* Win16SetWindowPtr (Ord 270) -> 10 bytes:
 * BOOL APIENTRY WinSetWindowPtr(HWND hwnd, SHORT index, PVOID p) */
uint16_t CDECL os2_Win16SetWindowPtr(CPU286_Context *ctx) {
    uint32_t hwnd  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  index = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t p_far = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);

    HWND target = (HWND)(uintptr_t)hwnd;
    if (!target) return 0;

    if (index == -2) { /* QWP_PFNWP em 16-bit guarda SEL:OFF */
        SetPropA(target, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)((p_far >> 16) & 0xFFFFU));
        SetPropA(target, "WineOS2Wp16Off", (HANDLE)(uintptr_t)(p_far & 0xFFFFU));
        return 1;
    }
    return os2_WinSetWindowPtr(hwnd, (LONG)index, (PVOID)(uintptr_t)p_far) ? 1 : 0;
}

/* Win16InvalidateRegion (Ord 48) -> 10 bytes:
 * BOOL APIENTRY WinInvalidateRegion(HWND hwnd, HRGN hrgn, BOOL fIncludeChildren) */
uint16_t CDECL os2_Win16InvalidateRegion(CPU286_Context *ctx) {
    uint32_t hwnd   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint32_t hrgn   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fChild = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinInvalidateRegion(hwnd, hrgn, (BOOL32)fChild) ? 1 : 0;
}

/* Win16SetActiveWindow (Ord 79) -> 8 bytes: (HWND hwndDesktop, HWND hwnd) */
uint16_t CDECL os2_Win16SetActiveWindow(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hwnd        = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetActiveWindow(hwndDesktop, hwnd) ? 1 : 0;
}