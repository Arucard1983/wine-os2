/*
 *  pmwin_dlg.c - OS/2 32-bit PM Dialogs, Messaging, Subclassing & PresParams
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

#define OS2_RT_DIALOG  4
#define OS2_RT_STRING  5
#define OS2_RT_MESSAGE 6
#define OS2_WM_PAINT   0x0023
#define OS2_WM_COMMAND 0x0020
#define OS2_WM_INITDLG 0x003B
#define OS2_WM_CHAR    0x007A
#define OS2_WM_CLOSE   0x0029
#define OS2_WM_DESTROY 0x002B

typedef ULONG (CDECL *PFN_OS2_WP)(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
typedef const void* (CDECL *PFN_wineos2_find_lx_resource)(uint16_t type, uint16_t id, uint32_t *out_size);
extern void pmwin_bind_cpu286(CPU286_Context *ctx);
extern uint32_t pmwin_call_wndproc16(uint16_t sel, uint16_t off, ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
extern ULONG pmwin_handle_menu_message(HMENU hMenu, HWND hwndOwner, ULONG msg, ULONG mp1, ULONG mp2);

#pragma pack(push, 1)

typedef struct _OS2_RECTL {
    LONG xLeft;
    LONG yBottom;
    LONG xRight;
    LONG yTop;
} OS2_RECTL, *POS2_RECTL;

typedef struct {
    uint16_t cbTemplate;
    uint16_t type;
    uint16_t codepage;
    uint16_t offadlgti;
    uint16_t fsTemplateStatus;
    uint16_t iItemFocus;
    uint16_t coffPresParams;
} OS2_DLGTEMPLATE;

typedef struct {
    uint16_t fsItemStatus;
    uint16_t cChildren;
    uint16_t cchClassName;
    uint16_t offClassName;
    uint16_t cchText;
    uint16_t offText;
    uint32_t flStyle;
    int16_t  x;
    int16_t  y;
    int16_t  cx;
    int16_t  cy;
    uint16_t id;
    uint16_t offPresParams;
    uint16_t offCtlData;
} OS2_DLGTITEM;
#pragma pack(pop)

static const char *map_os2_atom_to_win32(uint16_t atom) {
    switch (atom & 0x00FF) {
        case 0x0002: return "COMBOBOX";          /* WC_COMBOBOX */
        case 0x0003: return "BUTTON";            /* WC_BUTTON */
        case 0x0005: return "STATIC";            /* WC_STATIC */
        case 0x0006: return "EDIT";              /* WC_ENTRYFIELD */
        case 0x0007: return "LISTBOX";           /* WC_LISTBOX */
        case 0x0008: return "SCROLLBAR";         /* WC_SCROLLBAR */
        case 0x000A: return "EDIT";              /* WC_MLE (Multi-Line Entry) */
        case 0x0020: return "EDIT";              /* WC_SPINBUTTON */
        case 0x0021: return "LISTBOX";           /* WC_CONTAINER */
        case 0x0022: return "msctls_trackbar32"; /* WC_SLIDER */
        case 0x0023: return "LISTBOX";           /* WC_VALUESET */
        case 0x0024: return "SysTabControl32";   /* WC_NOTEBOOK */
        default:     return "STATIC";
    }
}

static BOOL check_and_dispatch_help_msg(ULONG hwnd, ULONG msg, ULONG mp1) {
    if (hwnd == 0x00001001U && msg >= 0x0220 && msg <= 0x023F) {
        HMODULE hHelp = GetModuleHandleA("helpmgr.dll");
        if (hHelp) {
            typedef void (CDECL *PFN_launch)(ULONG);
            PFN_launch pfn = (PFN_launch)GetProcAddress(hHelp, "helpmgr_launch_viewer");
            if (pfn) pfn(mp1);
        }
        return TRUE;
    }
    return FALSE;
}

static const char *map_os2_ctrl_class(const uint8_t *base, const OS2_DLGTITEM *it) {
    if (it->cchClassName == 0) {
        /* On OS/2 LX DLGTITEM, cchClassName == 0 means offClassName contain the atom (ex: 0xFFFF0003 ou 0x0003) */
        return map_os2_atom_to_win32(it->offClassName);
    }
    if (it->cchClassName == 0xFFFF) {
        uint16_t atom = *(const uint16_t *)(base + it->offClassName);
        return map_os2_atom_to_win32(atom);
    }
    const char *cls_name = (const char *)(base + it->offClassName);
    if (!cls_name[0]) return "STATIC";
    return cls_name;
}



static ULONG dispatch_to_os2_proc(HWND hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    uint16_t wp16_sel = (uint16_t)(uintptr_t)GetPropA(hwnd, "WineOS2Wp16Sel");
    uint16_t wp16_off = (uint16_t)(uintptr_t)GetPropA(hwnd, "WineOS2Wp16Off");
    if (wp16_sel || wp16_off) {
        return pmwin_call_wndproc16(wp16_sel, wp16_off, (ULONG)(uintptr_t)hwnd, msg, mp1, mp2);
    }

    PFN_OS2_WP pfnSub = (PFN_OS2_WP)GetPropA(hwnd, "WineOS2SubProc");
    PFN_OS2_WP pfnDlg = (PFN_OS2_WP)GetPropA(hwnd, "WineOS2DlgProc");
    if (pfnSub) return (ULONG)os2_386_call_guest((void *)pfnSub, 4, (uint32_t)(uintptr_t)hwnd, msg, mp1, mp2);
    if (pfnDlg) return (ULONG)os2_386_call_guest((void *)pfnDlg, 4, (uint32_t)(uintptr_t)hwnd, msg, mp1, mp2);

    return (ULONG)DefWindowProcA(hwnd, (UINT)msg, (WPARAM)mp1, (LPARAM)mp2);
}


static LRESULT CALLBACK pm_bridge_wndproc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PFN_OS2_WP pfnSub   = (PFN_OS2_WP)GetPropA(hwnd, "WineOS2SubProc");
    PFN_OS2_WP pfnDlg   = (PFN_OS2_WP)GetPropA(hwnd, "WineOS2DlgProc");
    uint16_t   wp16_sel = (uint16_t)(uintptr_t)GetPropA(hwnd, "WineOS2Wp16Sel");
    uint16_t   wp16_off = (uint16_t)(uintptr_t)GetPropA(hwnd, "WineOS2Wp16Off");

    /* Se for uma janela Frame com filho FID_CLIENT (0x8008), mantém o filho ajustado à área cliente */
    if (msg == WM_SIZE) {
        HWND hClient = GetDlgItem(hwnd, 0x8008);
        if (hClient) {
            MoveWindow(hClient, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
        }
    }

    if (pfnSub || pfnDlg || wp16_sel || wp16_off) {
        switch (msg) {
            case WM_PAINT:
                return (LRESULT)dispatch_to_os2_proc(hwnd, OS2_WM_PAINT, 0, 0);

            case WM_SIZE: {
                ULONG new_size = ((ULONG)HIWORD(lParam) << 16) | LOWORD(lParam);
                return (LRESULT)dispatch_to_os2_proc(hwnd, 0x0007U, new_size, new_size);
            }

            case WM_TIMER:
                return (LRESULT)dispatch_to_os2_proc(hwnd, 0x0024U, (ULONG)wParam, 0);

            case WM_CHAR:
                return (LRESULT)dispatch_to_os2_proc(hwnd, OS2_WM_CHAR, 0x0001U, (ULONG)(wParam & 0xFFFFU));

            case WM_MOUSEMOVE:
            case WM_LBUTTONDOWN:
            case WM_LBUTTONUP:
            case WM_LBUTTONDBLCLK:
            case WM_RBUTTONDOWN:
            case WM_RBUTTONUP: {
                RECT rc;
                GetClientRect(hwnd, &rc);
                int16_t mx = (int16_t)LOWORD(lParam);
                int16_t my = (int16_t)((rc.bottom - rc.top) - HIWORD(lParam));
                ULONG mp1 = ((ULONG)(uint16_t)my << 16) | (uint16_t)mx;
                ULONG os2_msg = 0x0070U;
                if (msg == WM_LBUTTONDOWN)        os2_msg = 0x0071U;
                else if (msg == WM_LBUTTONUP)     os2_msg = 0x0072U;
                else if (msg == WM_LBUTTONDBLCLK) os2_msg = 0x0073U;
                else if (msg == WM_RBUTTONDOWN)   os2_msg = 0x0074U;
                else if (msg == WM_RBUTTONUP)     os2_msg = 0x0075U;
                return (LRESULT)dispatch_to_os2_proc(hwnd, os2_msg, mp1, 0);
            }

            case WM_COMMAND: {
                ULONG id = LOWORD(wParam);
                UINT code = HIWORD(wParam);
                if (code == 0x0300 || code == 0x0400) return 0;
                extern BOOL pmwin_is_help_menu_id(uint16_t id);
                if (pmwin_is_help_menu_id((uint16_t)id)) {
                    check_and_dispatch_help_msg(0x00001001U, 0x0222U, id);
                    return 0;
                }
                ULONG cmd_src = (lParam == 0) ? 0x00000002U : 0x00000001U;
                return (LRESULT)dispatch_to_os2_proc(hwnd, OS2_WM_COMMAND, id, cmd_src);
            }

            case WM_CLOSE:
                dispatch_to_os2_proc(hwnd, OS2_WM_CLOSE, 0, 0);
                PostQuitMessage(0);
                return 0;

            case WM_DESTROY:
                dispatch_to_os2_proc(hwnd, OS2_WM_DESTROY, 0, 0);
                RemovePropA(hwnd, "WineOS2SubProc");
                RemovePropA(hwnd, "WineOS2DlgProc");
                RemovePropA(hwnd, "WineOS2PrevProc");
                return 0;

            case 0x007E: /* WM_VRNENABLED */
            case 0x007F: /* WM_VRNDISABLED */
                return (LRESULT)dispatch_to_os2_proc(hwnd, (ULONG)msg, (ULONG)wParam, (ULONG)lParam);
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void ensure_pm_frame_class(void) {
    static BOOL registered = FALSE;
    WNDCLASSA wc;

    if (registered) return;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc   = pm_bridge_wndproc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hCursor       = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "WineOS2PMFrame";
    RegisterClassA(&wc);
    registered = TRUE;
}

static UINT translate_os2_msg_to_win32(ULONG msg) {
    if (msg == 0x0025) return WM_SETTEXT; /* OS2_WM_SETTEXT -> Win32 WM_SETTEXT */
        if (msg == 0x0026) return WM_GETTEXT; /* OS2_WM_GETTEXT -> Win32 WM_GETTEXT */
            return (UINT)msg;
}

static void create_os2_dialog_controls(HWND hwndDlg, const uint8_t *base, uint32_t rsrc_size) {
    const OS2_DLGTEMPLATE *tmpl = (const OS2_DLGTEMPLATE *)base;
    if (tmpl->offadlgti + sizeof(OS2_DLGTITEM) > rsrc_size) return;

    const OS2_DLGTITEM *items = (const OS2_DLGTITEM *)(base + tmpl->offadlgti);
    uint16_t count = items[0].cChildren;

    double scale_x = 2.0;
    double scale_y = 2.0;

    /* 2. Exact dimension of client area from Item 0 (Dialog Frame) */
    int client_w = (items[0].cx > 0) ? (int)(items[0].cx * scale_x + 0.5) : 300;
    int client_h = (items[0].cy > 0) ? (int)(items[0].cy * scale_y + 0.5) : 200;

    /* Adjust the external windows area so client area is exactly client_w x client_h */
    RECT rcWin = { 0, 0, client_w, client_h };
    DWORD style = (DWORD)GetWindowLongA(hwndDlg, GWL_STYLE);
    AdjustWindowRectEx(&rcWin, style, FALSE, 0);
    SetWindowPos(hwndDlg, NULL, 0, 0,
                 rcWin.right - rcWin.left,
                 rcWin.bottom - rcWin.top,
                 SWP_NOMOVE | SWP_NOZORDER);

    /* 3. Create each child control on correct Z-order and position */
    uint16_t sub_remaining = 0;
    int group_x = 0;
    int group_top_y = 0;
    int group_h = client_h;

    for (uint16_t i = 1; i <= count; i++) {
        size_t item_off = tmpl->offadlgti + (size_t)i * sizeof(OS2_DLGTITEM);
        if (item_off + sizeof(OS2_DLGTITEM) > rsrc_size) break;

        const OS2_DLGTITEM *it = &items[i];
        const char *cls = map_os2_ctrl_class(base, it);

        char txt_buf[256] = {0};
        if (it->cchText > 0 && it->offText < rsrc_size) {
            size_t max_copy = it->cchText;
            if (it->offText + max_copy > rsrc_size) max_copy = rsrc_size - it->offText;
            if (max_copy >= sizeof(txt_buf)) max_copy = sizeof(txt_buf) - 1;
            memcpy(txt_buf, base + it->offText, max_copy);
            txt_buf[max_copy] = '\0';
        }

        int wx  = (int)(it->x  * scale_x + 0.5);
        int wcx = (it->cx > 0) ? (int)(it->cx * scale_x + 0.5) : 24;
        int wcy = (it->cy > 0) ? (int)(it->cy * scale_y + 0.5) : 20;
        int wy;

        if (sub_remaining > 0) {
            /* Rlatie cordinates to parent are (ex: window style) */
            wx += group_x;
            wy  = group_top_y + (group_h - ((int)(it->y * scale_y + 0.5) + wcy));
            sub_remaining--;
        } else {
            /* Relative cordinates to client area */
            wy = client_h - ((int)(it->y * scale_y + 0.5) + wcy);

            /* If this container had children (cChildren > 0) */
            if (it->cChildren > 0) {
                sub_remaining = it->cChildren;
                group_x       = wx;
                group_top_y   = wy;
                group_h       = wcy;
            }
        }

        DWORD win_style = WS_CHILD | WS_CLIPSIBLINGS | WS_VISIBLE;
        DWORD ex_style  = 0;

        /* Style mapping by class */
        if (strcmp(cls, "STATIC") == 0) {
            uint32_t s_type = it->flStyle & 0x000F;
            if (s_type == 0x0003 || s_type == 0x0004) { /* SS_GROUPBOX / SS_FGNDFRAME */
                win_style |= SS_ETCHEDFRAME;
                ex_style  |= WS_EX_TRANSPARENT;
            } else if (it->flStyle & 0x0200) { /* DT_RIGHT no OS/2 */
                win_style |= SS_RIGHT;
            }
        } else if (strcmp(cls, "EDIT") == 0) {
            win_style |= WS_BORDER | ES_AUTOHSCROLL;
            if (it->flStyle & 0x0008) win_style |= ES_READONLY;
            if (it->flStyle & 0x0200) win_style |= ES_RIGHT;
        } else if (strcmp(cls, "BUTTON") == 0) {
            uint32_t b_type = it->flStyle & 0x000F;
            if (b_type == 0x0001 || b_type == 0x0002) {
                win_style |= BS_AUTOCHECKBOX;
            } else if (b_type == 0x0003 || b_type == 0x0004) {
               if(it->flStyle & 0x4000)
                win_style |= WS_GROUP;
               else
                win_style |= BS_AUTORADIOBUTTON;
            } else {
                win_style |= BS_PUSHBUTTON;
            }
        } else if (strcmp(cls, "COMBOBOX") == 0) {
            win_style |= CBS_DROPDOWNLIST | WS_VSCROLL;
            if (wcy < 80) wcy = 100; /* Dropdown list height in Win32 */
        } else if (strcmp(cls, "LISTBOX") == 0) {
            win_style |= WS_BORDER | WS_VSCROLL | LBS_NOTIFY;
        } else if (strcmp(cls, "SCROLLBAR") == 0) {
            win_style |= (wcx > wcy) ? SBS_HORZ : SBS_VERT;
        }

        CreateWindowExA(
            ex_style, cls, txt_buf, win_style,
            wx, wy, wcx, wcy,
            hwndDlg, (HMENU)(uintptr_t)it->id,
                        GetModuleHandleA(NULL), NULL
        );
    }
}



extern ULONG CDECL os2_WinDefWindowProc(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);

/* Win32CalcFrameRect (#704) */
BOOL32 CDECL os2_WinCalcFrameRect(ULONG hwndFrame, POS2_RECTL prcl, BOOL32 fClient) {
    RECT rc;
    if (!prcl) return FALSE;

    rc.left   = prcl->xLeft;
    rc.top    = prcl->yBottom;
    rc.right  = prcl->xRight;
    rc.bottom = prcl->yTop;

    if (fClient) {
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    }

    prcl->xLeft   = rc.left;
    prcl->yBottom = rc.top;
    prcl->xRight  = rc.right;
    prcl->yTop    = rc.bottom;
    return TRUE;
}

/* Win32LoadString (#781) */
LONG CDECL os2_WinLoadString(ULONG hab, ULONG hmod, ULONG idString, LONG cchMax, PSZ pszBuffer) {
    if (!pszBuffer || cchMax <= 0) return 0;
    pszBuffer[0] = '\0';

    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_find_lx_resource pfnFindRsrc = hCore
    ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
    : NULL;
    if (!pfnFindRsrc) return 0;

    uint16_t block_id = (uint16_t)((idString / 16) + 1);
    uint16_t index_in_block = (uint16_t)(idString % 16);
    uint32_t rsrc_size = 0;
    const uint8_t *p = (const uint8_t *)pfnFindRsrc(OS2_RT_STRING, block_id, &rsrc_size);
    if (!p || rsrc_size == 0) return 0;

    uint32_t off = 0;
    for (uint16_t i = 0; i <= index_in_block && off < rsrc_size; i++) {
        uint8_t slen = p[off++];
        if (i == index_in_block) {
            uint32_t avail = (off + slen <= rsrc_size) ? slen : (rsrc_size - off);
            uint32_t to_copy = (avail < (uint32_t)(cchMax - 1)) ? avail : (uint32_t)(cchMax - 1);
            memcpy(pszBuffer, p + off, to_copy);
            pszBuffer[to_copy] = '\0';
            while (to_copy > 0 && pszBuffer[to_copy - 1] == '\0') {
                to_copy--;
            }
            return (LONG)to_copy;
        }
        off += slen;
    }
    return 0;
}

/* Win32DismissDlg (#729) */
BOOL32 CDECL os2_WinDismissDlg(ULONG hwndDlg, ULONG usResult) {
    HWND hwnd = (HWND)(uintptr_t)hwndDlg;
    if (!hwnd) return FALSE;

    SetPropA(hwnd, "WineOS2DlgResult", (HANDLE)(uintptr_t)usResult);
    SetPropA(hwnd, "WineOS2DlgDone",   (HANDLE)(uintptr_t)1);
    ShowWindow(hwnd, SW_HIDE);
    /* Send WM_NULL to call GetMessageA if left out */
    PostMessageA(hwnd, WM_NULL, 0, 0);
    return TRUE;
}

/* Win32IsWindowVisible (#775) */
BOOL32 CDECL os2_WinIsWindowVisible(ULONG hwnd) {
    if (!hwnd) return FALSE;
    return IsWindowVisible((HWND)(uintptr_t)hwnd) ? TRUE : FALSE;
}

/* Win32LoadAccelTable (#776) */
ULONG CDECL os2_WinLoadAccelTable(ULONG hab, ULONG hmod, ULONG idAccelTable) {
    return (idAccelTable != 0) ? (0x00030000U | (idAccelTable & 0xFFFFU)) : 0;
}

/* Win32MessageBox (#789) */
ULONG CDECL os2_WinMessageBox(ULONG hwndParent, ULONG hwndOwner, const char *pszText,
                              const char *pszCaption, ULONG idWindow, ULONG flStyle) {
    return (ULONG)MessageBoxA((HWND)(uintptr_t)hwndOwner,
                              pszText ? pszText : "",
                              pszCaption ? pszCaption : "OS/2 PM",
                              (UINT)(flStyle & 0x000000FFU));
}

/* Win32QueryAnchorBlock (#800) */
ULONG CDECL os2_WinQueryAnchorBlock(ULONG hwnd) {
    return 0x00010001U;
}

/* Win32QuerySysValue (#829) */
LONG CDECL os2_WinQuerySysValue(ULONG hwndDesktop, LONG iSysValue) {
    switch (iSysValue) {
        case 20: /* SV_CXSCREEN */
            return (LONG)GetSystemMetrics(SM_CXSCREEN);
        case 21: /* SV_CYSCREEN */
            return (LONG)GetSystemMetrics(SM_CYSCREEN);
        case 22: /* SV_CXVSCROLL */
            return (LONG)GetSystemMetrics(SM_CXVSCROLL);
        case 23: /* SV_CYHSCROLL */
            return (LONG)GetSystemMetrics(SM_CYHSCROLL);
        case 35: /* SV_CYTITLEBAR */
            return (LONG)GetSystemMetrics(SM_CYCAPTION);
        case 39: /* SV_CYMENU */
            return (LONG)GetSystemMetrics(SM_CYMENU);
        default:
            return 0;
    }
}

/* Win32SetAccelTable (#850) */
BOOL32 CDECL os2_WinSetAccelTable(ULONG hab, ULONG haccel, ULONG hwndFrame) {
    return TRUE;
}

/* Win32SetFocus (#860) */
BOOL32 CDECL os2_WinSetFocus(ULONG hwndDesktop, ULONG hwndSetFocus) {
    if (!hwndSetFocus) return FALSE;
    SetFocus((HWND)(uintptr_t)hwndSetFocus);
    return TRUE;
}

/* Win32SendMsg (#920) */
ULONG CDECL os2_WinSendMsg(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    if (check_and_dispatch_help_msg(hwnd, msg, mp1)) return 0;
    if (!hwnd) return 0;
    if (msg >= 0x0180U && msg <= 0x019FU) {
        HMENU hMenu = (HMENU)(uintptr_t)hwnd;
        if (IsMenu(hMenu)) {
            return pmwin_handle_menu_message(hMenu, GetActiveWindow(), msg, mp1, mp2);
        }
    }
    return (ULONG)SendMessageA((HWND)(uintptr_t)hwnd, (UINT)translate_os2_msg_to_win32(msg),
                               (WPARAM)mp1, (LPARAM)mp2);
}

/* Win32PostMsg (#919) */
BOOL32 CDECL os2_WinPostMsg(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {
    printf("[PMWIN] WinPostMsg hwnd=0x%08X msg=0x%04X mp1=0x%08X mp2=0x%08X\n", hwnd, msg, mp1, mp2);
fflush(stdout);
    if (check_and_dispatch_help_msg(hwnd, msg, mp1)) return TRUE;
    if (!hwnd) return FALSE;
    return PostMessageA((HWND)(uintptr_t)hwnd, (UINT)msg,
                        (WPARAM)mp1, (LPARAM)mp2) ? TRUE : FALSE;
}

/* Win32SendDlgItemMsg (#903) */
ULONG CDECL os2_WinSendDlgItemMsg(ULONG hwndDlg, ULONG idItem, ULONG msg,
                                  ULONG mp1, ULONG mp2) {
    HWND item;
    if (!hwndDlg) return 0;
    item = GetDlgItem((HWND)(uintptr_t)hwndDlg, (int)idItem);
    if (!item) return 0;
    return (ULONG)SendMessageA(item, (UINT)translate_os2_msg_to_win32(msg), (WPARAM)mp1, (LPARAM)mp2);
}

/* Win32DefDlgProc (#910) */
ULONG CDECL os2_WinDefDlgProc(ULONG hwndDlg, ULONG msg, ULONG mp1, ULONG mp2) {
    /* Never recall pfnDlg to avoid infinite recursion! */
    if (msg == 0x0020) { /* OS2_WM_COMMAND: DID_OK (1) ou DID_CANCEL (2) */
        ULONG id = mp1 & 0xFFFFU;
        if (id == 1 || id == 2) {
            os2_WinDismissDlg(hwndDlg, id);
        }
        return 0;
    }
    return os2_WinDefWindowProc(hwndDlg, msg, mp1, mp2);
}


/* Win32LoadDlg (#924) */
ULONG CDECL os2_WinLoadDlg(ULONG hwndParent, ULONG hwndOwner, PVOID pfnDlgProc,
                           ULONG hmod, ULONG idDlg, PVOID pCreateParams) {
    HWND parent = (hwndParent <= 2) ? NULL : (HWND)(uintptr_t)hwndParent;
    HWND owner  = (hwndOwner  <= 2) ? NULL : (HWND)(uintptr_t)hwndOwner;
    HWND hwndDlg;
    HMODULE hCore;
    PFN_wineos2_find_lx_resource pfnFindRsrc;
    uint32_t rsrc_size = 0;
    const uint8_t *base;

    ensure_pm_frame_class();

    hwndDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, "WineOS2PMFrame", "OS/2 Dialog",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 320, 240,
        owner ? owner : parent, NULL, GetModuleHandleA(NULL), NULL
    );

    if (!hwndDlg) return 0;

    if (pfnDlgProc) {
        SetPropA(hwndDlg, "WineOS2DlgProc", (HANDLE)pfnDlgProc);
    }

    hCore = GetModuleHandleA(NULL);
    pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    base = pfnFindRsrc
        ? (const uint8_t *)pfnFindRsrc(OS2_RT_DIALOG, (uint16_t)idDlg, &rsrc_size)
        : NULL;

    printf("[PMWIN] WinLoadDlg id=%u pfnDlgProc=%p owner=0x%08X rsrc=%p size=%u\n",
           idDlg, pfnDlgProc, hwndOwner, base, rsrc_size);
    fflush(stdout);

    if (base && rsrc_size >= sizeof(OS2_DLGTEMPLATE)) {
        create_os2_dialog_controls(hwndDlg, base, rsrc_size);
    }

    if (pfnDlgProc) {
        os2_386_call_guest(pfnDlgProc, 4,
                           (uint32_t)(uintptr_t)hwndDlg,
                           OS2_WM_INITDLG,
                           (uint32_t)hwndOwner,
                           (uint32_t)(uintptr_t)pCreateParams);
    }

    InvalidateRect(hwndDlg, NULL, TRUE);
    return (ULONG)(uintptr_t)hwndDlg;
}

/* Win32DlgBox (#923) */
ULONG CDECL os2_WinDlgBox(ULONG hwndParent, ULONG hwndOwner, PVOID pfnDlgProc,
                          ULONG hmod, ULONG idDlg, PVOID pCreateParams) {
    HWND hOwner = (hwndOwner > 2) ? (HWND)(uintptr_t)hwndOwner : NULL;
    ULONG hwndDlg = os2_WinLoadDlg(hwndParent, hwndOwner, pfnDlgProc, hmod, idDlg, pCreateParams);
    if (!hwndDlg) return 0xFFFFFFFFU; /* DID_ERROR */

    HWND hDlg = (HWND)(uintptr_t)hwndDlg;
    SetPropA(hDlg, "WineOS2DlgDone",   (HANDLE)(uintptr_t)0);
    SetPropA(hDlg, "WineOS2DlgResult", (HANDLE)(uintptr_t)0);

    if (hOwner && IsWindow(hOwner)) {
        EnableWindow(hOwner, FALSE);
    }

    MSG msg;
    while (IsWindow(hDlg) && !GetPropA(hDlg, "WineOS2DlgDone")) {
        BOOL ret = GetMessageA(&msg, NULL, 0, 0);
        if (ret <= 0) {
            if (ret == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    ULONG result = (ULONG)(uintptr_t)GetPropA(hDlg, "WineOS2DlgResult");

    if (hOwner && IsWindow(hOwner)) {
        EnableWindow(hOwner, TRUE);
        SetActiveWindow(hOwner);
    }

    if (IsWindow(hDlg)) {
        RemovePropA(hDlg, "WineOS2DlgDone");
        RemovePropA(hDlg, "WineOS2DlgResult");
        DestroyWindow(hDlg);
    }

    return result;
}


/* Win32SubclassWindow (#929) */
PVOID CDECL os2_WinSubclassWindow(ULONG hwnd, PVOID pfnwp) {
    HWND target = (HWND)(uintptr_t)hwnd;
    PVOID prev;

    if (!target || !pfnwp) return NULL;

    /* Store previous procedure (If already existed on subclass or DlgProc) */
    prev = (PVOID)GetPropA(target, "WineOS2SubProc");
    if (!prev) {
        prev = (PVOID)GetPropA(target, "WineOS2DlgProc");
    }
    if (!prev) {
        prev = (PVOID)(uintptr_t)os2_WinDefWindowProc;
    }

    SetPropA(target, "WineOS2PrevProc", (HANDLE)prev);
    SetPropA(target, "WineOS2SubProc",  (HANDLE)pfnwp);

    printf("[PMWIN] WinSubclassWindow hwnd=0x%08X new=%p prev=%p\n", hwnd, pfnwp, prev);
    fflush(stdout);
    return prev;
}

/* Win32SetPresParam (#938) */
BOOL32 CDECL os2_WinSetPresParam(ULONG hwnd, ULONG id, ULONG cbParam, PVOID pbParam) {
    return (hwnd != 0) ? TRUE : FALSE;
}

/* Win32QueryPresParam (#939) */
ULONG CDECL os2_WinQueryPresParam(ULONG hwnd, ULONG id1, ULONG id2, PULONG pulId,
                                  ULONG cbBuf, PVOID pbBuf, ULONG fs) {
    if (pulId) *pulId = 0;
    return 0;
}

/* Win32ProcessDlg (#796) */
ULONG CDECL os2_WinProcessDlg(ULONG hwndDlg) {
    HWND hDlg = (HWND)(uintptr_t)hwndDlg;
    if (!hDlg || !IsWindow(hDlg)) return 0xFFFFFFFFU; /* DID_ERROR */

    SetPropA(hDlg, "WineOS2DlgDone",   (HANDLE)(uintptr_t)0);
    SetPropA(hDlg, "WineOS2DlgResult", (HANDLE)(uintptr_t)0);
    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);

    MSG msg;
    while (IsWindow(hDlg) && !GetPropA(hDlg, "WineOS2DlgDone")) {
        BOOL ret = GetMessageA(&msg, NULL, 0, 0);
        if (ret <= 0) {
            if (ret == 0) PostQuitMessage((int)msg.wParam);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    ULONG result = (ULONG)(uintptr_t)GetPropA(hDlg, "WineOS2DlgResult");
    RemovePropA(hDlg, "WineOS2DlgDone");
    RemovePropA(hDlg, "WineOS2DlgResult");
    return result;
}

/* Win32LoadMessage (#779) */
LONG CDECL os2_WinLoadMessage(ULONG hab, ULONG hmod, ULONG idMessage, LONG cchMax, PSZ pszBuffer) {
    (void)hab;
    (void)hmod;
    if (!pszBuffer || cchMax <= 0) return 0;
    pszBuffer[0] = '\0';

    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_find_lx_resource pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    if (!pfnFindRsrc) return 0;

    uint16_t block_id = (uint16_t)((idMessage / 16) + 1);
    uint16_t index_in_block = (uint16_t)(idMessage % 16);
    uint32_t rsrc_size = 0;
    const uint8_t *p = (const uint8_t *)pfnFindRsrc(OS2_RT_MESSAGE, block_id, &rsrc_size);
    if (!p || rsrc_size == 0) return 0;

    uint32_t off = 0;
    for (uint16_t i = 0; i <= index_in_block && off < rsrc_size; i++) {
        uint8_t slen = p[off++];
        if (i == index_in_block) {
            uint32_t avail = (off + slen <= rsrc_size) ? slen : (rsrc_size - off);
            uint32_t to_copy = (avail < (uint32_t)(cchMax - 1)) ? avail : (uint32_t)(cchMax - 1);
            memcpy(pszBuffer, p + off, to_copy);
            pszBuffer[to_copy] = '\0';
            while (to_copy > 0 && pszBuffer[to_copy - 1] == '\0') {
                to_copy--;
            }
            return (LONG)to_copy;
        }
        off += slen;
    }
    return 0;
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32CalcFrameRect(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCalcFrameRect(args[0], (POS2_RECTL)(uintptr_t)args[1], (BOOL32)args[2]);
}

uint32_t CDECL os2_Win32DismissDlg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDismissDlg(args[0], args[1]);
}

uint32_t CDECL os2_Win32IsWindowVisible(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinIsWindowVisible(args[0]);
}

uint32_t CDECL os2_Win32LoadAccelTable(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinLoadAccelTable(args[0], args[1], args[2]);
}

uint32_t CDECL os2_Win32MessageBox(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinMessageBox(
        args[0], args[1],
        (const char *)(uintptr_t)args[2],
        (const char *)(uintptr_t)args[3],
        args[4], args[5]
    );
}

uint32_t CDECL os2_Win32QueryAnchorBlock(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryAnchorBlock(args[0]);
}

uint32_t CDECL os2_Win32QuerySysValue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQuerySysValue(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32SetAccelTable(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetAccelTable(args[0], args[1], args[2]);
}

uint32_t CDECL os2_Win32SetFocus(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetFocus(args[0], args[1]);
}

uint32_t CDECL os2_Win32SendMsg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSendMsg(args[0], args[1], args[2], args[3]);
}

uint32_t CDECL os2_Win32PostMsg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinPostMsg(args[0], args[1], args[2], args[3]);
}

uint32_t CDECL os2_Win32SendDlgItemMsg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSendDlgItemMsg(args[0], args[1], args[2], args[3], args[4]);
}

uint32_t CDECL os2_Win32DefDlgProc(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDefDlgProc(args[0], args[1], args[2], args[3]);
}

uint32_t CDECL os2_Win32LoadDlg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinLoadDlg(
        args[0], args[1],
        (PVOID)(uintptr_t)args[2],
        args[3], args[4],
        (PVOID)(uintptr_t)args[5]
    );
}

uint32_t CDECL os2_Win32DlgBox(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDlgBox(
        args[0], args[1],
        (PVOID)(uintptr_t)args[2],
        args[3], args[4],
        (PVOID)(uintptr_t)args[5]
    );
}

uint32_t CDECL os2_Win32SubclassWindow(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)(uintptr_t)os2_WinSubclassWindow(args[0], (PVOID)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32SetPresParam(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetPresParam(args[0], args[1], args[2], (PVOID)(uintptr_t)args[3]);
}

uint32_t CDECL os2_Win32QueryPresParam(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryPresParam(
        args[0], args[1], args[2],
        (PULONG)(uintptr_t)args[3],
        args[4],
        (PVOID)(uintptr_t)args[5],
        args[6]
    );
}

uint32_t CDECL os2_Win32LoadString(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinLoadString(args[0], args[1], args[2], (LONG)args[3], (PSZ)(uintptr_t)args[4]);
}

uint32_t CDECL os2_Win32ProcessDlg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinProcessDlg(args[0]);
}

uint32_t CDECL os2_Win32LoadMessage(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinLoadMessage(args[0], args[1], args[2], (LONG)args[3], (PSZ)(uintptr_t)args[4]);
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Win16CalcFrameRect (Ord 31) -> 10 bytes */
uint16_t CDECL os2_Win16CalcFrameRect(CPU286_Context *ctx) {
    uint32_t hwndFrame = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t rc_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t rc_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fClient   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_RECTL prcl    = (rc_sel || rc_off) ? (POS2_RECTL)mode16to32(rc_sel, rc_off) : NULL;
    return os2_WinCalcFrameRect(hwndFrame, prcl, (BOOL32)fClient) ? 1 : 0;
}

/* Win16DismissDlg (Ord 95) -> 6 bytes */
uint16_t CDECL os2_Win16DismissDlg(CPU286_Context *ctx) {
    uint32_t hwndDlg  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t usResult = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinDismissDlg(hwndDlg, (ULONG)usResult) ? 1 : 0;
}

/* Win16IsWindowVisible (Ord 48) -> 4 bytes */
uint16_t CDECL os2_Win16IsWindowVisible(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinIsWindowVisible(hwnd) ? 1 : 0;
}

/* Win16LoadAccelTable (Ord 103) -> 8 bytes */
uint32_t CDECL os2_Win16LoadAccelTable(CPU286_Context *ctx) {
    uint32_t hab   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t hmod  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t idAcc = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinLoadAccelTable(hab, (ULONG)hmod, (ULONG)idAcc));
}

/* Win16MessageBox (Ord 139) -> 20 bytes */
uint16_t CDECL os2_Win16MessageBox(CPU286_Context *ctx) {
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t txt_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t txt_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t cap_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cap_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t idWindow   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t flStyle    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszText = (txt_sel || txt_off) ? (const char *)mode16to32(txt_sel, txt_off) : NULL;
    const char *pszCap  = (cap_sel || cap_off) ? (const char *)mode16to32(cap_sel, cap_off) : NULL;

    return (uint16_t)os2_WinMessageBox(hwndParent, hwndOwner, pszText, pszCap, (ULONG)idWindow, (ULONG)flStyle);
}

/* Win16QueryAnchorBlock (Ord 161) -> 4 bytes */
uint32_t CDECL os2_Win16QueryAnchorBlock(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinQueryAnchorBlock(hwnd);
}

/* Win16QuerySysValue (Ord 81) -> 6 bytes */
uint32_t CDECL os2_Win16QuerySysValue(CPU286_Context *ctx) {
    uint32_t hwndDesktop = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  iSysValue   = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQuerySysValue(hwndDesktop, (LONG)iSysValue));
}

/* Win16SetAccelTable (Ord 105) -> 12 bytes */
uint16_t CDECL os2_Win16SetAccelTable(CPU286_Context *ctx) {
    uint32_t hab       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t haccel    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hwndFrame = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetAccelTable(hab, haccel, hwndFrame) ? 1 : 0;
}

/* Win16SetFocus (Ord 73) -> 8 bytes */
uint16_t CDECL os2_Win16SetFocus(CPU286_Context *ctx) {
    uint32_t hwndDesktop  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t hwndSetFocus = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetFocus(hwndDesktop, hwndSetFocus) ? 1 : 0;
}

/* Win16SendMsg (Ord 64) -> 14 bytes */
uint32_t CDECL os2_Win16SendMsg(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t msg  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t mp1  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t mp2  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return  cpu286_ret32(ctx,(uint32_t)os2_WinSendMsg(hwnd, (ULONG)msg, mp1, mp2));
}

/* Win16PostMsg (Ord 63) -> 14 bytes */
uint16_t CDECL os2_Win16PostMsg(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t msg  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t mp1  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t mp2  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinPostMsg(hwnd, (ULONG)msg, mp1, mp2) ? 1 : 0;
}

/* Win16SendDlgItemMsg (Ord 96) -> 16 bytes */
uint32_t CDECL os2_Win16SendDlgItemMsg(CPU286_Context *ctx) {
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t idItem  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t msg     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t mp1     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t mp2     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return  cpu286_ret32(ctx,(uint32_t)os2_WinSendDlgItemMsg(hwndDlg, (ULONG)idItem, (ULONG)msg, mp1, mp2));
}

/* Win16DefDlgProc (Ord 91) -> 14 bytes */
uint32_t CDECL os2_Win16DefDlgProc(CPU286_Context *ctx) {
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t msg     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t mp1     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint32_t mp2     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return  cpu286_ret32(ctx,(uint32_t)os2_WinDefDlgProc(hwndDlg, (ULONG)msg, mp1, mp2));
}

/* Win16SetPresParam (Ord 203) -> 14 bytes */
uint16_t CDECL os2_Win16SetPresParam(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint32_t id      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cbParam = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pb_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pb_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PVOID pbParam    = (pb_sel || pb_off) ? mode16to32(pb_sel, pb_off) : NULL;
    return os2_WinSetPresParam(hwnd, id, (ULONG)cbParam, pbParam) ? 1 : 0;
}

/* Win16QueryPresParam (Ord 204) -> 24 bytes */
uint32_t CDECL os2_Win16QueryPresParam(CPU286_Context *ctx) {
    uint32_t hwnd    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 20);
    uint32_t id1     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t id2     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t id_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t id_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t cbBuf   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pb_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pb_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fs      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    PULONG pulId = (id_sel || id_off) ? (PULONG)mode16to32(id_sel, id_off) : NULL;
    PVOID  pbBuf = (pb_sel || pb_off) ? mode16to32(pb_sel, pb_off)         : NULL;

    return  cpu286_ret32(ctx,(uint32_t)os2_WinQueryPresParam(hwnd, id1, id2, pulId, (ULONG)cbBuf, pbBuf, (ULONG)fs));
}

/* Win16DlgBox (Ord 125) -> 20 bytes:
 * USHORT APIENTRY WinDlgBox(HWND hwndParent, HWND hwndOwner, PFNWP pfnDlgProc, HMODULE hmod, USHORT idDlg, PVOID pCreateParams) */
uint16_t CDECL os2_Win16DlgBox(CPU286_Context *ctx) {
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t wp_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t wp_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t hmod       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idDlg      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    (void)wp_sel; (void)wp_off; (void)prm_sel; (void)prm_off;
    return (uint16_t)os2_WinDlgBox(hwndParent, hwndOwner, NULL, (ULONG)hmod, (ULONG)idDlg, NULL);
}
