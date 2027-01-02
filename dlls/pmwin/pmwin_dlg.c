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

typedef struct {
    ULONG fsStatus;
    ULONG cchText;
    PSZ   pszText;
    ULONG cbPresParams;
    PVOID pPresParams;
    ULONG cbCtlData;
    PVOID pCtlData;
} OS2_WNDPARAMS;

typedef struct _OS2_POINTL {
    LONG x;
    LONG y;
} OS2_POINTL, *POS2_POINTL;

extern ULONG pmwin_dispatch_to_first_class32(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);

#pragma pack(pop)

/* Search a control by ID from parent window */
HWND pmwin_find_dlg_item_recursive(HWND hwndParent, int id, int depth) {
    if (!hwndParent || !IsWindow(hwndParent) || hwndParent == GetDesktopWindow() || depth > 4) {
        return NULL;
    }
    HWND direct = GetDlgItem(hwndParent, id);
    if (direct) return direct;

    HWND child = GetWindow(hwndParent, GW_CHILD);
    while (child) {
        if (GetParent(child) == hwndParent) {
            HWND found = pmwin_find_dlg_item_recursive(child, id, depth + 1);
            if (found) return found;
        }
        child = GetWindow(child, GW_HWNDNEXT);
    }
    return NULL;
}



static ULONG handle_os2_wndparams(HWND hwnd, ULONG msg, ULONG mp1) {
    OS2_WNDPARAMS *pwp = (OS2_WNDPARAMS *)(uintptr_t)mp1;
    if (!pwp) return 0;

    if (msg == 0x0027U) { /* WM_SETWINDOWPARAMS */
        if (pwp->fsStatus & 0x0001U) { /* WPM_TEXT */
            SetWindowTextA(hwnd, pwp->pszText ? (LPCSTR)pwp->pszText : "");
        }
        return 1;
    }

    if (msg == 0x0028U) { /* WM_QUERYWINDOWPARAMS */
        BOOL handled = FALSE;
        if (pwp->fsStatus & 0x0002U) { /* WPM_CCHTEXT */
            pwp->cchText = (ULONG)GetWindowTextLengthA(hwnd);
            handled = TRUE;
        }
        if (pwp->fsStatus & 0x0001U) { /* WPM_TEXT */
            if (pwp->pszText && pwp->cchText > 0) {
                int copied = GetWindowTextA(hwnd, (LPSTR)pwp->pszText, (int)pwp->cchText);
                pwp->cchText = (ULONG)copied;
            } else if (pwp->pszText) {
                pwp->pszText[0] = '\0';
            }
            handled = TRUE;
        }
        if (pwp->fsStatus & 0x0004U) { /* WPM_CBCTLDATA */
            pwp->cbCtlData = 0;
            handled = TRUE;
        }
        if (pwp->fsStatus & 0x0010U) { /* WPM_CBPRESPARAMS */
            pwp->cbPresParams = 0;
            handled = TRUE;
        }
        printf("[PMWIN WNDPARAMS] hwnd=%p fs=0x%lX cch=%lu txt='%s'\n",
               hwnd, pwp->fsStatus, pwp->cchText,
               ((pwp->fsStatus & 0x0001U) && pwp->pszText) ? (char*)pwp->pszText : "(null)");
        fflush(stdout);
        return handled ? 1 : 0;
    }
    return 0;
}


/* Translator from OS/2 LM_* (0x0160..0x016E) to Win32 LISTBOX and COMBOBOX */
static ULONG handle_os2_listbox_msg(HWND hwnd, ULONG msg, ULONG mp1, ULONG mp2, BOOL *handled) {
    char cls[32] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));
    BOOL is_combo = (_stricmp(cls, "COMBOBOX") == 0);
    BOOL is_list  = (_stricmp(cls, "LISTBOX") == 0);

    if ((!is_combo && !is_list) || msg < 0x0160U || msg > 0x016EU) {
        *handled = FALSE;
        return 0;
    }

    *handled = TRUE;

    switch (msg) {
        case 0x0160U: /* LM_QUERYITEMCOUNT */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_GETCOUNT : LB_GETCOUNT, 0, 0);

        case 0x0161U: { /* LM_INSERTITEM: mp1 = iIndex (LIT_END=-1, LIT_SORTASCENDING=-2), mp2 = PSZ */
            int idx = (int)(int16_t)(mp1 & 0xFFFFU);
            const char *txt = (const char *)(uintptr_t)mp2;
            if (!txt) txt = "";
            if (idx == -2 || idx == -3) { /* LIT_SORTASCENDING / DESCENDING -> fallback append */
                idx = -1;
            }
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_INSERTSTRING : LB_INSERTSTRING, (WPARAM)idx, (LPARAM)txt);
        }

        case 0x0162U: /* LM_SETTOPINDEX */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_SETTOPINDEX : LB_SETTOPINDEX, (WPARAM)(int16_t)(mp1 & 0xFFFFU), 0);

        case 0x0163U: /* LM_DELETEITEM */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_DELETESTRING : LB_DELETESTRING, (WPARAM)(int16_t)(mp1 & 0xFFFFU), 0);

        case 0x0164U: { /* LM_SELECTITEM: mp1 = iIndex, mp2 = fSelect */
            int idx = (int)(int16_t)(mp1 & 0xFFFFU);
            if (!mp2) idx = -1;
            LRESULT res = SendMessageA(hwnd, is_combo ? CB_SETCURSEL : LB_SETCURSEL, (WPARAM)idx, 0);
            return (res != LB_ERR) ? 1U : 0U;
        }

        case 0x0165U: { /* LM_QUERYSELECTION: mp1 = iIndexStart (LIT_FIRST = -1) */
            LRESULT cur = SendMessageA(hwnd, is_combo ? CB_GETCURSEL : LB_GETCURSEL, 0, 0);
            return (cur == LB_ERR) ? 0xFFFFFFFFU : (ULONG)cur; /* LIT_NONE = -1 */
        }

        case 0x0166U: { /* LM_SETITEMTEXT: mp1 = iIndex, mp2 = PSZ */
            int idx = (int)(int16_t)(mp1 & 0xFFFFU);
            const char *txt = (const char *)(uintptr_t)mp2;
            if (!txt) txt = "";
            SendMessageA(hwnd, is_combo ? CB_DELETESTRING : LB_DELETESTRING, (WPARAM)idx, 0);
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_INSERTSTRING : LB_INSERTSTRING, (WPARAM)idx, (LPARAM)txt);
        }

        case 0x0167U: { /* LM_QUERYITEMTEXTLENGTH: mp1 = iIndex */
            int idx = (int)(int16_t)(mp1 & 0xFFFFU);
            LRESULT len = SendMessageA(hwnd, is_combo ? CB_GETLBTEXTLEN : LB_GETTEXTLEN, (WPARAM)idx, 0);
            return (len == LB_ERR) ? 0U : (ULONG)len;
        }

        case 0x0168U: { /* LM_QUERYITEMTEXT: mp1 = MAKELONG(iIndex, cchMax), mp2 = PSZ buffer */
            int idx    = (int)(int16_t)(mp1 & 0xFFFFU);
            int max_ch = (int)((mp1 >> 16) & 0xFFFFU);
            char *buf  = (char *)(uintptr_t)mp2;
            if (!buf || max_ch <= 0) return 0;
            buf[0] = '\0';

            LRESULT len = SendMessageA(hwnd, is_combo ? CB_GETLBTEXTLEN : LB_GETTEXTLEN, (WPARAM)idx, 0);
            if (len == LB_ERR || len <= 0) return 0;

            if (len < max_ch) {
                LRESULT copied = SendMessageA(hwnd, is_combo ? CB_GETLBTEXT : LB_GETTEXT, (WPARAM)idx, (LPARAM)buf);
                return (copied == LB_ERR) ? 0U : (ULONG)copied;
            } else {
                /* Evita buffer overflow no Win32 caso o buffer OS/2 seja menor que o texto */
                char *tmp = (char *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (size_t)len + 2);
                if (!tmp) return 0;
                SendMessageA(hwnd, is_combo ? CB_GETLBTEXT : LB_GETTEXT, (WPARAM)idx, (LPARAM)tmp);
                lstrcpynA(buf, tmp, max_ch);
                HeapFree(GetProcessHeap(), 0, tmp);
                return (ULONG)strlen(buf);
            }
        }

        case 0x0169U: /* LM_SETITEMHANDLE */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_SETITEMDATA : LB_SETITEMDATA,
                                       (WPARAM)(int16_t)(mp1 & 0xFFFFU), (LPARAM)mp2);

        case 0x016AU: /* LM_QUERYITEMHANDLE */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_GETITEMDATA : LB_GETITEMDATA,
                                       (WPARAM)(int16_t)(mp1 & 0xFFFFU), 0);

        case 0x016BU: { /* LM_SEARCHSTRING: mp1 = MAKELONG(usCmd, iIndexStart), mp2 = PSZ */
            uint16_t cmd   = (uint16_t)(mp1 & 0xFFFFU);
            int idx_start  = (int)(int16_t)((mp1 >> 16) & 0xFFFFU);
            const char *s  = (const char *)(uintptr_t)mp2;
            UINT wmsg = (cmd & 0x0001U) /* LSS_PREFIX */
                        ? (is_combo ? CB_FINDSTRING : LB_FINDSTRING)
                        : (is_combo ? CB_FINDSTRINGEXACT : LB_FINDSTRINGEXACT);
            LRESULT res = SendMessageA(hwnd, wmsg, (WPARAM)idx_start, (LPARAM)(s ? s : ""));
            return (res == LB_ERR) ? 0xFFFFFFFFU : (ULONG)res;
        }

        case 0x016CU: /* LM_SETITEMHEIGHT */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_SETITEMHEIGHT : LB_SETITEMHEIGHT, 0, (LPARAM)mp1);

        case 0x016DU: /* LM_QUERYTOPINDEX */
            return (ULONG)SendMessageA(hwnd, is_combo ? CB_GETTOPINDEX : LB_GETTOPINDEX, 0, 0);

        case 0x016EU: /* LM_DELETEALL */
            SendMessageA(hwnd, is_combo ? CB_RESETCONTENT : LB_RESETCONTENT, 0, 0);
            return 1U;
    }

    *handled = FALSE;
    return 0;
}

/* Translator from OS/2 BM_* (0x0120..0x0126) to Win32 BUTTON */
static ULONG handle_os2_button_msg(HWND hwnd, ULONG msg, ULONG mp1, ULONG mp2, BOOL *handled) {
    char cls[32] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));

    if (_stricmp(cls, "BUTTON") != 0 || msg < 0x0120U || msg > 0x0126U) {
        *handled = FALSE;
        return 0;
    }

    *handled = TRUE;

    switch (msg) {
        case 0x0120U: /* BM_CLICK */
            SendMessageA(hwnd, BM_CLICK, 0, 0);
            return 1U;

        case 0x0121U: { /* BM_QUERYCHECKINDEX: retorna índice 0-based do radio selecionado no grupo */
            HWND hParent = GetParent(hwnd);
            if (!hParent) return 0xFFFFFFFFU;
            HWND hFirst = GetNextDlgGroupItem(hParent, hwnd, TRUE);
            if (!hFirst) hFirst = hwnd;

            HWND hCur = hFirst;
            int idx = 0;
            do {
                if (SendMessageA(hCur, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                    return (ULONG)idx;
                }
                idx++;
                hCur = GetNextDlgGroupItem(hParent, hCur, FALSE);
            } while (hCur && hCur != hFirst);
            return 0xFFFFFFFFU;
        }

        case 0x0122U: { /* BM_QUERYHILITE */
            LRESULT st = SendMessageA(hwnd, BM_GETSTATE, 0, 0);
            return (st & BST_PUSHED) ? 1U : 0U;
        }

        case 0x0123U: /* BM_SETHILITE */
            SendMessageA(hwnd, BM_SETSTATE, (WPARAM)(mp1 ? TRUE : FALSE), 0);
            return 1U;

        case 0x0124U: /* BM_QUERYCHECK */
            return (ULONG)SendMessageA(hwnd, BM_GETCHECK, 0, 0);

        case 0x0125U: { /* BM_SETCHECK: mp1 = 0 (UNCHECKED), 1 (CHECKED), 2 (INDETERMINATE) */
            LRESULT prev = SendMessageA(hwnd, BM_GETCHECK, 0, 0);
            SendMessageA(hwnd, BM_SETCHECK, (WPARAM)(mp1 & 0x0003U), 0);
            return (ULONG)prev;
        }

        case 0x0126U: { /* BM_SETDEFAULT: mp1 = fDefault */
            LONG style = GetWindowLongA(hwnd, GWL_STYLE);
            LONG type  = style & BS_TYPEMASK;
            if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON) {
                LONG new_style = (style & ~BS_TYPEMASK) | (mp1 ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON);
                SendMessageA(hwnd, BM_SETSTYLE, (WPARAM)new_style, MAKELPARAM(TRUE, 0));
                return 1U;
            }
            return 0U;
        }
    }

    *handled = FALSE;
    return 0;
}

/* Translator from OS/2 EM_* (0x0140..0x014B) to Win32 EDIT */
static ULONG handle_os2_edit_msg(HWND hwnd, ULONG msg, ULONG mp1, ULONG mp2, BOOL *handled) {
    char cls[32] = {0};
    GetClassNameA(hwnd, cls, sizeof(cls));

    if (_stricmp(cls, "EDIT") != 0 || msg < 0x0140U || msg > 0x014BU) {
        *handled = FALSE;
        return 0;
    }

    *handled = TRUE;

    switch (msg) {
        case 0x0140U: /* EM_QUERYCHANGED */
            return SendMessageA(hwnd, EM_GETMODIFY, 0, 0) ? 1U : 0U;

        case 0x0141U: { /* EM_QUERYSEL -> MRFROMSHORT2(ichMinSel, ichMaxSel) */
            DWORD start = 0, end = 0;
            SendMessageA(hwnd, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
            return ((end & 0xFFFFU) << 16) | (start & 0xFFFFU);
        }

        case 0x0142U: { /* EM_SETSEL -> mp1 = MPFROMSHORT2(ichMinSel, ichMaxSel) */
            int start = (int)(int16_t)(mp1 & 0xFFFFU);
            int end   = (int)(int16_t)((mp1 >> 16) & 0xFFFFU);
            SendMessageA(hwnd, EM_SETSEL, (WPARAM)start, (LPARAM)end);
            return 1U;
        }

        case 0x0143U: /* EM_SETTEXTLIMIT */
            SendMessageA(hwnd, EM_SETLIMITTEXT, (WPARAM)(mp1 & 0xFFFFU), 0);
            return 1U;

        case 0x0144U: /* EM_CUT */
            SendMessageA(hwnd, WM_CUT, 0, 0);
            return 1U;

        case 0x0145U: /* EM_COPY */
            SendMessageA(hwnd, WM_COPY, 0, 0);
            return 1U;

        case 0x0146U: /* EM_CLEAR */
            SendMessageA(hwnd, WM_CLEAR, 0, 0);
            return 1U;

        case 0x0147U: /* EM_PASTE */
            SendMessageA(hwnd, WM_PASTE, 0, 0);
            return 1U;

        case 0x0148U: /* EM_QUERYFIRSTCHAR */
            return (ULONG)SendMessageA(hwnd, EM_GETFIRSTVISIBLELINE, 0, 0);

        case 0x0149U: /* EM_SETFIRSTCHAR */
            return 1U;

        case 0x014AU: /* EM_QUERYREADONLY */
            return (GetWindowLongA(hwnd, GWL_STYLE) & ES_READONLY) ? 1U : 0U;

        case 0x014BU: /* EM_SETREADONLY */
            return SendMessageA(hwnd, EM_SETREADONLY, (WPARAM)(mp1 ? TRUE : FALSE), 0) ? 1U : 0U;
    }

    *handled = FALSE;
    return 0;
}

static ULONG dispatch_os2_ctrl_msg(HWND hwnd, ULONG msg, ULONG mp1, ULONG mp2, BOOL *handled) {
    ULONG res;
    if (msg >= 0x0120U && msg <= 0x0126U) {
        res = handle_os2_button_msg(hwnd, msg, mp1, mp2, handled);
        if (*handled) return res;
    }
    if (msg >= 0x0140U && msg <= 0x014BU) {
        res = handle_os2_edit_msg(hwnd, msg, mp1, mp2, handled);
        if (*handled) return res;
    }
    if (msg >= 0x0160U && msg <= 0x016EU) {
        res = handle_os2_listbox_msg(hwnd, msg, mp1, mp2, handled);
        if (*handled) return res;
    }
    *handled = FALSE;
    return 0;
}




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

static const char *map_os2_ctrl_class(const uint8_t *base, uint32_t rsrc_size, const OS2_DLGTITEM *it) {
    /* Case 1: cchClassName == 0 -> offClassName is directly the atom */
    if (it->cchClassName == 0) {
        return map_os2_atom_to_win32(it->offClassName);
    }

    /* Case 2: cchClassName == 0xFFFF ->can be a direct atom or offset to uint16_t */
    if (it->cchClassName == 0xFFFF) {
        if (it->offClassName < 0x0100) {
            return map_os2_atom_to_win32(it->offClassName);
        }
        if (it->offClassName + sizeof(uint16_t) <= rsrc_size) {
            uint16_t atom = *(const uint16_t *)(base + it->offClassName);
            return map_os2_atom_to_win32(atom);
        }
        return "STATIC";
    }

    /* Case 3: String with class name or "#<atom>" */
    if (it->offClassName < rsrc_size) {
        const char *cls_name = (const char *)(base + it->offClassName);
        if (cls_name[0] == '#' && cls_name[1] >= '0' && cls_name[1] <= '9') {
            uint16_t atom = (uint16_t)atoi(cls_name + 1);
            return map_os2_atom_to_win32(atom);
        }
        if (_stricmp(cls_name, "WC_ENTRYFIELD") == 0) return "EDIT";
        if (_stricmp(cls_name, "WC_BUTTON") == 0)     return "BUTTON";
        if (_stricmp(cls_name, "WC_STATIC") == 0)     return "STATIC";
        if (_stricmp(cls_name, "WC_LISTBOX") == 0)    return "LISTBOX";
        if (_stricmp(cls_name, "WC_COMBOBOX") == 0)   return "COMBOBOX";
        if (cls_name[0] != '\0') return cls_name;
    }

    return "STATIC";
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
        if (msg == WM_COMMAND) {
            printf("[PMWIN] Frame WM_COMMAND id=%u hClient=%p\n", LOWORD(wParam), hClient);
            fflush(stdout);
            if (!hClient) {
                extern ULONG pmwin_dispatch_to_first_class32(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
                return (LRESULT)pmwin_dispatch_to_first_class32((ULONG)(uintptr_t)hwnd, OS2_WM_COMMAND, LOWORD(wParam), 0x00000002U);
            }
        }
        if (hClient) {
            MoveWindow(hClient, 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
        }
    }

    if (!pfnSub && !pfnDlg && !wp16_sel && !wp16_off) {
    HWND hClient = GetDlgItem(hwnd, 0x8008);
    if (msg == WM_COMMAND) {
            printf("[PMWIN] Frame WM_COMMAND id=%u hClient=%p\n", LOWORD(wParam), hClient);
            fflush(stdout);
            if (!hClient) {
                extern ULONG pmwin_dispatch_to_first_class32(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
                return (LRESULT)pmwin_dispatch_to_first_class32(
                    (ULONG)(uintptr_t)hwnd, OS2_WM_COMMAND, LOWORD(wParam), 0x00000002U
                );
            }
        }
    if (hClient && (msg == WM_COMMAND || msg == WM_CLOSE || msg == WM_CHAR)) {
        return SendMessageA(hClient, msg, wParam, lParam);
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
                HWND hCtrl = (HWND)lParam;

                if (hCtrl && GetPropA(hCtrl, "WineOS2HelpBtn")) {
                    check_and_dispatch_help_msg(0x00001001U, 0x0222U, id);
                    return 0;
                }

                extern BOOL pmwin_is_help_menu_id(uint16_t id);
                if (pmwin_is_help_menu_id((uint16_t)id)) {
                    check_and_dispatch_help_msg(0x00001001U, 0x0222U, id);
                    return 0;
                }

                /* Notificações de controlos Win32 -> OS2_WM_CONTROL (0x0030) */
                if (hCtrl != NULL) {
                    char cls[32] = {0};
                    GetClassNameA(hCtrl, cls, sizeof(cls));

                    if (_stricmp(cls, "EDIT") == 0) {
                        uint16_t os2_code = 0;
                        if (code == EN_CHANGE)         os2_code = 0x0004U; /* EN_CHANGE no OS/2 PM = 0x0004 */
                        else if (code == EN_SETFOCUS)  os2_code = 0x0001U; /* EN_SETFOCUS = 0x0001 */
                        else if (code == EN_KILLFOCUS) os2_code = 0x0002U; /* EN_KILLFOCUS = 0x0002 */
                        if (os2_code != 0) {
                            ULONG mp1_ctrl = ((ULONG)os2_code << 16) | (id & 0xFFFFU);
                            return (LRESULT)dispatch_to_os2_proc(hwnd, 0x0030U, mp1_ctrl, (ULONG)(uintptr_t)hCtrl);
                        }
                        return 0;
                    }

                    if (_stricmp(cls, "COMBOBOX") == 0 || _stricmp(cls, "LISTBOX") == 0) {
                        uint16_t os2_code = 0;
                        if (code == CBN_SELCHANGE)     os2_code = 0x0001U; /* LN_SELECT / CBN_EFCHANGE */
                        else if (code == CBN_DBLCLK)   os2_code = 0x0003U; /* LN_ENTER / CBN_ENTER */
                        else if (code == CBN_SETFOCUS) os2_code = 0x0004U;
                        else if (code == CBN_KILLFOCUS)os2_code = 0x0005U;
                        if (os2_code != 0) {
                            ULONG mp1_ctrl = ((ULONG)os2_code << 16) | (id & 0xFFFFU);
                            return (LRESULT)dispatch_to_os2_proc(hwnd, 0x0030U, mp1_ctrl, (ULONG)(uintptr_t)hCtrl);
                        }
                        return 0;
                    }
                }

                /* MPFROM2SHORT(usCmdSrc, fPointer): CMDSRC_MENU = 2, CMDSRC_PUSHBUTTON = 1 */
                ULONG cmd_src = (lParam == 0) ? 0x00010002U : 0x00010001U;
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
            
            case WM_INITMENU: {
                HMENU hMenu = (HMENU)wParam;
                ULONG mp1_menu = 0x8005U; /* FID_MENU */
                return (LRESULT)dispatch_to_os2_proc(hwnd, 0x0033U, mp1_menu, (ULONG)(uintptr_t)hMenu);
            }


            case 0x007E: /* WM_VRNENABLED */
            case 0x007F: /* WM_VRNDISABLED */
                return (LRESULT)dispatch_to_os2_proc(hwnd, (ULONG)msg, (ULONG)wParam, (ULONG)lParam);
        }

        /* Reencaminha mensagens privadas da aplicação (WM_USER .. 0xBFFF, ex: 0x1002) */
        if (msg >= 0x0400U && msg < 0xC000U) {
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

/* Helper recursivo para criar controlos do diálogo respeitando a hierarquia cChildren */
static uint16_t create_os2_dialog_items_recursive(
    HWND hwndParent, int parent_client_h,
    const uint8_t *base, uint32_t rsrc_size,
    const OS2_DLGTITEM *items, uint16_t total_items,
    uint16_t start_idx, uint16_t count_to_create,
    double scale_x, double scale_y)
{
    uint16_t idx = start_idx;

    for (uint16_t n = 0; n < count_to_create && idx <= total_items; n++) {
        size_t item_off = (size_t)((const uint8_t *)&items[idx] - base);
        if (item_off + sizeof(OS2_DLGTITEM) > rsrc_size) break;

        const OS2_DLGTITEM *it = &items[idx];
        uint16_t cur_idx = idx;
        idx++; /* Avança para o próximo item (ou primeiro filho deste item) */

        const char *cls = map_os2_ctrl_class(base, rsrc_size, it);

        char txt_buf[256] = {0};
        if (it->cchText > 0 && it->offText < rsrc_size) {
            size_t max_copy = it->cchText;
            if (it->offText + max_copy > rsrc_size) max_copy = rsrc_size - it->offText;
            if (max_copy >= sizeof(txt_buf)) max_copy = sizeof(txt_buf) - 1;
            memcpy(txt_buf, base + it->offText, max_copy);
            txt_buf[max_copy] = '\0';
            /* Converte texto OEM/CP850 do recurso OS/2 para ANSI Win32 (ex: ÷, ·) */
            OemToCharA(txt_buf, txt_buf);
        }

        int wx  = (int)(it->x  * scale_x + 0.5);
        int wcx = (it->cx > 0) ? (int)(it->cx * scale_x + 0.5) : 24;
        int wcy = (it->cy > 0) ? (int)(it->cy * scale_y + 0.5) : 20;
        int wy  = parent_client_h - ((int)(it->y * scale_y + 0.5) + wcy);

        /* Respeita WS_VISIBLE (0x80000000) e WS_DISABLED (0x40000000) do OS/2 */
        DWORD win_style = WS_CHILD | WS_CLIPSIBLINGS;
        if (it->flStyle & 0x80000000U) win_style |= WS_VISIBLE;
        if (it->flStyle & 0x40000000U) win_style |= WS_DISABLED;
        if (it->cChildren > 0)         win_style |= WS_CLIPCHILDREN;

        DWORD ex_style  = 0;
        BOOL is_groupbox = FALSE;

        /* Style mapping by class */
        if (strcmp(cls, "STATIC") == 0) {
            uint32_t s_type = it->flStyle & 0x000F;
            if (s_type == 0x0002) { /* SS_GROUPBOX no OS/2 PM */
                cls = "BUTTON";
                win_style |= BS_GROUPBOX;
                is_groupbox = TRUE;
            } else if (s_type == 0x0003 || s_type == 0x0004) { /* SS_ICON / SS_BITMAP */
                win_style |= SS_ICON | SS_CENTERIMAGE;
            } else if (it->flStyle & 0x0200) { /* DT_RIGHT no OS/2 */
                win_style |= SS_RIGHT;
            }
        } else if (strcmp(cls, "EDIT") == 0) {
            /* Se este EDIT tiver filhos (ex: visor da Pocket Calculator), funciona como moldura */
            if (it->cChildren > 0) {
                cls = "STATIC";
                win_style |= SS_SUNKEN | WS_BORDER;
            } else {
                win_style |= ES_LEFT | ES_AUTOHSCROLL;
                if (it->flStyle & 0x0008) win_style |= WS_BORDER; /* ES_MARGIN */
                if (it->flStyle & 0x0010) win_style |= ES_READONLY;
                if (it->flStyle & 0x0200) win_style |= ES_RIGHT;
                if (wcy < 18 && it->cChildren == 0 && parent_client_h > 60) wcy = 22;
            }
        } else if (strcmp(cls, "BUTTON") == 0) {
            uint32_t b_type = it->flStyle & 0x000F;
            if (b_type == 0x0001 || b_type == 0x0002) {
                win_style |= BS_AUTOCHECKBOX | WS_TABSTOP;
            } else if (b_type == 0x0003 || b_type == 0x0004) {
                if (it->flStyle & 0x4000)
                    win_style |= WS_GROUP;
                else
                    win_style |= BS_AUTORADIOBUTTON | WS_TABSTOP;
            } else {
                win_style |= BS_PUSHBUTTON | WS_TABSTOP;
            }
        } else if (strcmp(cls, "COMBOBOX") == 0) {
            uint32_t cb_type = it->flStyle & 0x000F;
            if (cb_type == 0x0001)      win_style |= CBS_SIMPLE | WS_VSCROLL | WS_TABSTOP;
            else if (cb_type == 0x0002) win_style |= CBS_DROPDOWN | WS_VSCROLL | WS_TABSTOP;
            else                        win_style |= CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP;
            if (wcy < 80) wcy = 100;
        } else if (strcmp(cls, "LISTBOX") == 0) {
            win_style |= WS_BORDER | WS_VSCROLL | LBS_NOTIFY | WS_TABSTOP;
        } else if (strcmp(cls, "SCROLLBAR") == 0) {
            win_style |= (wcx > wcy) ? SBS_HORZ : SBS_VERT;
        }

        HWND hCtrl = CreateWindowExA(
            ex_style, cls, txt_buf, win_style,
            wx, wy, wcx, wcy,
            hwndParent, (HMENU)(uintptr_t)it->id,
            GetModuleHandleA(NULL), NULL
        );

        if (hCtrl) {
            if (is_groupbox) {
                SetWindowPos(hCtrl, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            } else {
                SetWindowPos(hCtrl, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            if (strcmp(cls, "BUTTON") == 0 && !is_groupbox && (it->flStyle & 0x0100U)) { /* BS_HELP */
                SetPropA(hCtrl, "WineOS2HelpBtn", (HANDLE)(uintptr_t)1);
            }

            /* Se este item tiver controlos filhos aninhados (cChildren > 0), cria-os dentro dele */
            if (it->cChildren > 0) {
                RECT rcChildClient = {0};
                GetClientRect(hCtrl, &rcChildClient);
                int child_h = (rcChildClient.bottom > 0) ? rcChildClient.bottom : wcy;

                idx = create_os2_dialog_items_recursive(
                    hCtrl, child_h,
                    base, rsrc_size,
                    items, total_items,
                    idx, it->cChildren,
                    scale_x, scale_y
                );
            }
        } else if (it->cChildren > 0) {
            idx += it->cChildren;
        }
        (void)cur_idx;
    }

    return idx;
}

static void create_os2_dialog_controls(HWND hwndDlg, const uint8_t *base, uint32_t rsrc_size) {
    const OS2_DLGTEMPLATE *tmpl = (const OS2_DLGTEMPLATE *)base;
    if (tmpl->offadlgti + sizeof(OS2_DLGTITEM) > rsrc_size) return;

    const OS2_DLGTITEM *items = (const OS2_DLGTITEM *)(base + tmpl->offadlgti);
    uint16_t max_possible = (uint16_t)((rsrc_size - tmpl->offadlgti) / sizeof(OS2_DLGTITEM));
    if (max_possible == 0) return;

    uint16_t total_items = max_possible - 1;
    uint16_t root_children = items[0].cChildren;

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

    /* 3. create the resource tree from index 1 */
    create_os2_dialog_items_recursive(
        hwndDlg, client_h,
        base, rsrc_size,
        items, total_items,
        1, root_children,
        scale_x, scale_y
    );
}

/* Internal help to handle OS/2 RT_STRING (5) and RT_MESSAGE (6) */
static LONG pmwin_read_os2_string_table(uint16_t rsrc_type, ULONG id, LONG cchMax, PSZ pszBuffer) {
    if (!pszBuffer || cchMax <= 0) return 0;
    pszBuffer[0] = '\0';

    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_find_lx_resource pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    if (!pfnFindRsrc) return 0;

    uint32_t active_cp = 850;
    typedef uint32_t (CDECL *PFN_get_cp)(void);
    PFN_get_cp pfnGetCp = (PFN_get_cp)GetProcAddress(hCore, "wineos2_get_primary_codepage");
    if (pfnGetCp) active_cp = pfnGetCp();

    uint16_t block_id = (uint16_t)((id / 16) + 1);
    uint16_t index_in_block = (uint16_t)(id % 16);
    uint32_t rsrc_size = 0;
    const uint8_t *p = (const uint8_t *)pfnFindRsrc(rsrc_type, block_id, &rsrc_size);
    if (!p || rsrc_size == 0) return 0;

    /* check header (codepage) at the beginning of RT_STRING / RT_MESSAGE */
    uint32_t off = 0;
    if (rsrc_size >= 2) {
        uint16_t hdr_cp = *(const uint16_t *)p;
        if (hdr_cp == 0 || hdr_cp == (uint16_t)active_cp ||
            hdr_cp == 437 || hdr_cp == 850 || hdr_cp == 852 ||
            hdr_cp == 860 || hdr_cp == 863 || hdr_cp == 865 ||
            hdr_cp == 1004 || hdr_cp == 1252) {
            if (hdr_cp != 0) active_cp = hdr_cp;
            off = 2;
        }
    }

    for (uint16_t i = 0; i <= index_in_block && off < rsrc_size; i++) {
        uint8_t slen = p[off++];
        if (i == index_in_block) {
            uint32_t avail = (off + slen <= rsrc_size) ? slen : (rsrc_size - off);
            while (avail > 0 && p[off + avail - 1] == '\0') {
                avail--;
            }
            if (avail == 0) return 0;

            /* Codepage OS/2 conversion (ex: CP850) to ANSI Win32 */
            wchar_t wbuf[1024];
            int wlen = MultiByteToWideChar((UINT)active_cp, 0, (LPCCH)(p + off), (int)avail, wbuf, 1023);
            if (wlen > 0) {
                int alen = WideCharToMultiByte(CP_ACP, 0, wbuf, wlen, pszBuffer, (int)(cchMax - 1), NULL, NULL);
                if (alen > 0) {
                    pszBuffer[alen] = '\0';
                    return (LONG)alen;
                }
            }

            /* Direct Fallback if to set on host */
            uint32_t to_copy = (avail < (uint32_t)(cchMax - 1)) ? avail : (uint32_t)(cchMax - 1);
            memcpy(pszBuffer, p + off, to_copy);
            pszBuffer[to_copy] = '\0';
            return (LONG)to_copy;
        }
        off += slen;
    }
    return 0;
}


static ULONG os2_WinLoadDlgInternal(ULONG hwndParent, ULONG hwndOwner,
                                    PVOID pfnDlgProc32, uint16_t wp16_sel, uint16_t wp16_off,
                                    ULONG hmod, ULONG idDlg, ULONG createParams) {
    HWND parent = (hwndParent <= 2) ? NULL : (HWND)(uintptr_t)hwndParent;
    HWND owner  = (hwndOwner  <= 2) ? NULL : (HWND)(uintptr_t)hwndOwner;
    HWND hwndDlg;
    HMODULE hCore;
    PFN_wineos2_find_lx_resource pfnFindRsrc;
    uint32_t rsrc_size = 0;
    const uint8_t *base;

    ensure_pm_frame_class();

    BOOL is_child_dlg = (parent != NULL && GetMenu(parent) != NULL);
    DWORD dlg_style = is_child_dlg
    ? (WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_VISIBLE)
    : (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | WS_VISIBLE);
    DWORD dlg_ex_style = is_child_dlg ? 0 : WS_EX_DLGMODALFRAME;

    hwndDlg = CreateWindowExA(
    dlg_ex_style, "WineOS2PMFrame", is_child_dlg ? "" : "OS/2 Dialog",
    dlg_style,
    is_child_dlg ? 0 : CW_USEDEFAULT,
    is_child_dlg ? 0 : CW_USEDEFAULT,
    320, 240,
    is_child_dlg ? parent : (owner ? owner : parent),
    is_child_dlg ? (HMENU)0x8008U : NULL, /* Regista logo como FID_CLIENT! */
    GetModuleHandleA(NULL), NULL
   );

    if (!hwndDlg) return 0;

    if (pfnDlgProc32) {
        SetPropA(hwndDlg, "WineOS2DlgProc", (HANDLE)pfnDlgProc32);
    }
    if (wp16_sel || wp16_off) {
        SetPropA(hwndDlg, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)wp16_sel);
        SetPropA(hwndDlg, "WineOS2Wp16Off", (HANDLE)(uintptr_t)wp16_off);
    }

    hCore = GetModuleHandleA(NULL);
    pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    base = pfnFindRsrc
        ? (const uint8_t *)pfnFindRsrc(OS2_RT_DIALOG, (uint16_t)idDlg, &rsrc_size)
        : NULL;

    printf("[PMWIN] WinLoadDlg id=%u proc32=%p proc16=%04X:%04X owner=0x%08X rsrc=%p size=%u\n",
           idDlg, pfnDlgProc32, wp16_sel, wp16_off, hwndOwner, base, rsrc_size);
    fflush(stdout);

    if (base && rsrc_size >= sizeof(OS2_DLGTEMPLATE)) {
        create_os2_dialog_controls(hwndDlg, base, rsrc_size);
    }

    if (wp16_sel || wp16_off) {
        pmwin_call_wndproc16(wp16_sel, wp16_off,
                             (ULONG)(uintptr_t)hwndDlg,
                             OS2_WM_INITDLG,
                             hwndOwner,
                             createParams);
    } else if (pfnDlgProc32) {
        os2_386_call_guest(pfnDlgProc32, 4,
                           (uint32_t)(uintptr_t)hwndDlg,
                           OS2_WM_INITDLG,
                           (uint32_t)hwndOwner,
                           createParams);
    }

    InvalidateRect(hwndDlg, NULL, TRUE);
    return (ULONG)(uintptr_t)hwndDlg;
}

static ULONG os2_WinDlgBoxInternal(ULONG hwndParent, ULONG hwndOwner,
                                   PVOID pfnDlgProc32, uint16_t wp16_sel, uint16_t wp16_off,
                                   ULONG hmod, ULONG idDlg, ULONG createParams) {
    HWND hOwner = (hwndOwner > 2) ? (HWND)(uintptr_t)hwndOwner : NULL;
    ULONG hwndDlg = os2_WinLoadDlgInternal(hwndParent, hwndOwner, pfnDlgProc32, wp16_sel, wp16_off, hmod, idDlg, createParams);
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
        RemovePropA(hDlg, "WineOS2Wp16Sel");
        RemovePropA(hDlg, "WineOS2Wp16Off");
        DestroyWindow(hDlg);
    }

    return result;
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
    (void)hab;
    (void)hmod;
    LONG len = pmwin_read_os2_string_table(OS2_RT_STRING, idString, cchMax, pszBuffer);
    printf("[PMWIN] WinLoadString id=%lu -> len=%ld '%s'\n", idString, len, pszBuffer ? pszBuffer : "");
    fflush(stdout);
    return len;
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
    if (msg == 0x0027U || msg == 0x0028U) {
        return handle_os2_wndparams((HWND)(uintptr_t)hwnd, msg, mp1);
    }

    BOOL handled = FALSE;
    ULONG ctrl_res = dispatch_os2_ctrl_msg((HWND)(uintptr_t)hwnd, msg, mp1, mp2, &handled);
    if (handled) return ctrl_res;

    return (ULONG)SendMessageA((HWND)(uintptr_t)hwnd, (UINT)translate_os2_msg_to_win32(msg),
                               (WPARAM)mp1, (LPARAM)mp2);
}

/* Win32SendDlgItemMsg (#903) */
ULONG CDECL os2_WinSendDlgItemMsg(ULONG hwndDlg, ULONG idItem, ULONG msg,
                                  ULONG mp1, ULONG mp2) {
    HWND item;
    if (!hwndDlg) return 0;
    item = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndDlg, (int)idItem, 0);
    if (!item) return 0;

        printf("[PMWIN SendDlgItemMsg] dlg=%p id=%lu msg=0x%04lX mp1=0x%08lX mp2=0x%08lX\n",
           (void*)(uintptr_t)hwndDlg, idItem, msg, mp1, mp2);
    fflush(stdout);


    if (msg == 0x0027U || msg == 0x0028U) {
        return handle_os2_wndparams(item, msg, mp1);
    }

    BOOL handled = FALSE;
    ULONG ctrl_res = dispatch_os2_ctrl_msg(item, msg, mp1, mp2, &handled);
    if (handled) return ctrl_res;

    return (ULONG)SendMessageA(item, (UINT)translate_os2_msg_to_win32(msg), (WPARAM)mp1, (LPARAM)mp2);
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

/* Win32DefDlgProc (#910) */
ULONG CDECL os2_WinDefDlgProc(ULONG hwndDlg, ULONG msg, ULONG mp1, ULONG mp2) {
    if (msg == 0x0023U) { /* OS2_WM_PAINT: valida a janela se o guest não chamou WinBeginPaint */
        HWND h = (HWND)(uintptr_t)hwndDlg;
        if (h && GetUpdateRect(h, NULL, FALSE)) {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            EndPaint(h, &ps);
        }
        return 0;
    }
    if (msg == 0x0022U) { /* OS2_WM_HELP */
        check_and_dispatch_help_msg(0x00001001U, 0x0222U, mp1 & 0xFFFFU);
        return 0;
    }
    if (msg == 0x0020U) { /* OS2_WM_COMMAND: DID_OK (1) ou DID_CANCEL (2) */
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
    return os2_WinLoadDlgInternal(hwndParent, hwndOwner, pfnDlgProc, 0, 0, hmod, idDlg, (ULONG)(uintptr_t)pCreateParams);
}

/* Win32DlgBox (#923) */
ULONG CDECL os2_WinDlgBox(ULONG hwndParent, ULONG hwndOwner, PVOID pfnDlgProc,
                          ULONG hmod, ULONG idDlg, PVOID pCreateParams) {
    return os2_WinDlgBoxInternal(hwndParent, hwndOwner, pfnDlgProc, 0, 0, hmod, idDlg, (ULONG)(uintptr_t)pCreateParams);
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
    return pmwin_read_os2_string_table(OS2_RT_MESSAGE, idMessage, cchMax, pszBuffer);
}

/* Win32QueryDlgItemText (#815) */
LONG CDECL os2_WinQueryDlgItemText(ULONG hwndDlg, ULONG idItem, LONG cchBufferMax, PSZ pszBuffer) {
    if (!pszBuffer || cchBufferMax <= 0) return 0;
    pszBuffer[0] = '\0';
    if (!hwndDlg) return 0;
    HWND item = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndDlg, (int)idItem, 0);
    if (!item) return 0;
    return (LONG)GetWindowTextA(item, (LPSTR)pszBuffer, (int)cchBufferMax);
}

/* Win32SetDlgItemText (#859) */
BOOL32 CDECL os2_WinSetDlgItemText(ULONG hwndDlg, ULONG idItem, const char *pszText) {
    if (!hwndDlg) return FALSE;
    HWND item = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndDlg, (int)idItem, 0);
    if (!item) return FALSE;
    return SetWindowTextA(item, pszText ? pszText : "") ? TRUE : FALSE;
}

/* Win32CreateDlg (#922) - Cria diálogo a partir de um DLGTEMPLATE em memória */
ULONG CDECL os2_WinCreateDlg(ULONG hwndParent, ULONG hwndOwner, PVOID pfnDlgProc,
                             PVOID pdlgt, PVOID pCreateParams) {
    HWND parent = (hwndParent <= 2) ? NULL : (HWND)(uintptr_t)hwndParent;
    HWND owner  = (hwndOwner  <= 2) ? NULL : (HWND)(uintptr_t)hwndOwner;
    const OS2_DLGTEMPLATE *tmpl = (const OS2_DLGTEMPLATE *)pdlgt;

    ensure_pm_frame_class();

    HWND hwndDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, "WineOS2PMFrame", "OS/2 Dialog",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 320, 240,
        owner ? owner : parent, NULL, GetModuleHandleA(NULL), NULL
    );
    if (!hwndDlg) return 0;

    if (pfnDlgProc) {
        SetPropA(hwndDlg, "WineOS2DlgProc", (HANDLE)pfnDlgProc);
    }

    if (tmpl && tmpl->cbTemplate >= sizeof(OS2_DLGTEMPLATE)) {
        create_os2_dialog_controls(hwndDlg, (const uint8_t *)tmpl, tmpl->cbTemplate);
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

/* Win32SetDlgItemShort (#858) */
BOOL32 CDECL os2_WinSetDlgItemShort(ULONG hwndDlg, ULONG idItem, USHORT usValue, BOOL32 fSigned) {
    char buf[32];
    if (!hwndDlg) return FALSE;
    HWND item = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndDlg, (int)idItem, 0);
    if (!item) return FALSE;

    if (fSigned) {
        snprintf(buf, sizeof(buf), "%d", (int)(int16_t)usValue);
    } else {
        snprintf(buf, sizeof(buf), "%u", (unsigned int)usValue);
    }
    return SetWindowTextA(item, buf) ? TRUE : FALSE;
}

/* Win32QueryDlgItemShort (#814) */
BOOL32 CDECL os2_WinQueryDlgItemShort(ULONG hwndDlg, ULONG idItem, PUSHORT pusValue, BOOL32 fSigned) {
    char buf[64] = {0};
    char *endptr = NULL;
    if (!hwndDlg || !pusValue) return FALSE;
    HWND item = pmwin_find_dlg_item_recursive((HWND)(uintptr_t)hwndDlg, (int)idItem, 0);
    if (!item) return FALSE;

    GetWindowTextA(item, buf, sizeof(buf));
    if (fSigned) {
        long val = strtol(buf, &endptr, 10);
        if (endptr == buf) return FALSE;
        *pusValue = (USHORT)(int16_t)val;
    } else {
        unsigned long val = strtoul(buf, &endptr, 10);
        if (endptr == buf) return FALSE;
        *pusValue = (USHORT)val;
    }
    return TRUE;
}

/* Win32MapDlgPoints (#787) - Converte Dialog Units (DLUs) <-> Pixels */
BOOL32 CDECL os2_WinMapDlgPoints(ULONG hwndDlg, POS2_POINTL prgptl, ULONG cwpt, BOOL32 fCalcWindow) {
    (void)hwndDlg;
    if (!prgptl || cwpt == 0) return FALSE;

    /* Escala coerente com create_os2_dialog_controls (scale_x = 2.0, scale_y = 2.0) */
    for (ULONG i = 0; i < cwpt; i++) {
        if (fCalcWindow) {
            /* Dialog units -> Window pixels */
            prgptl[i].x = prgptl[i].x * 2;
            prgptl[i].y = prgptl[i].y * 2;
        } else {
            /* Window pixels -> Dialog units */
            prgptl[i].x = prgptl[i].x / 2;
            prgptl[i].y = prgptl[i].y / 2;
        }
    }
    return TRUE;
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

uint32_t CDECL os2_Win32QueryDlgItemText(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryDlgItemText(args[0], args[1], (LONG)args[2], (PSZ)(uintptr_t)args[3]);
}

uint32_t CDECL os2_Win32SetDlgItemText(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetDlgItemText(args[0], args[1], (const char *)(uintptr_t)args[2]);
}

uint32_t CDECL os2_Win32CreateDlg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateDlg(
        args[0], args[1],
        (PVOID)(uintptr_t)args[2],
        (PVOID)(uintptr_t)args[3],
        (PVOID)(uintptr_t)args[4]
    );
}

uint32_t CDECL os2_Win32SetDlgItemShort(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetDlgItemShort(args[0], args[1], (USHORT)args[2], (BOOL32)args[3]);
}

uint32_t CDECL os2_Win32QueryDlgItemShort(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryDlgItemShort(args[0], args[1], (PUSHORT)(uintptr_t)args[2], (BOOL32)args[3]);
}

uint32_t CDECL os2_Win32MapDlgPoints(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinMapDlgPoints(args[0], (POS2_POINTL)(uintptr_t)args[1], args[2], (BOOL32)args[3]);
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

/* Win16QueryAnchorBlock (Ord 609) -> 4 bytes */
uint32_t CDECL os2_Win16QueryAnchorBlock(CPU286_Context *ctx) {
    uint32_t hwnd = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return cpu286_ret32(ctx, (uint32_t)os2_WinQueryAnchorBlock(hwnd));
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
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t wp_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t wp_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t hmod       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idDlg      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    uint32_t createParams = ((uint32_t)prm_sel << 16) | prm_off;
    ULONG res = os2_WinDlgBoxInternal(hwndParent, hwndOwner, NULL, wp_sel, wp_off, (ULONG)hmod, (ULONG)idDlg, createParams);
    pmwin_bind_cpu286(ctx);
    return (uint16_t)res;
}

/* Win16LoadDlg (Ord 122) -> 20 bytes:
 * HWND APIENTRY WinLoadDlg(HWND hwndParent, HWND hwndOwner, PFNWP pfnDlgProc, HMODULE hmod, USHORT idDlg, PVOID pCreateParams) */
uint32_t CDECL os2_Win16LoadDlg(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint32_t hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t wp_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t wp_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t hmod       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idDlg      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    uint32_t createParams = ((uint32_t)prm_sel << 16) | prm_off;
    ULONG hwndDlg = os2_WinLoadDlgInternal(hwndParent, hwndOwner, NULL, wp_sel, wp_off,
                                           (ULONG)hmod, (ULONG)idDlg, createParams);
    pmwin_bind_cpu286(ctx);
    return cpu286_ret32(ctx, (uint32_t)hwndDlg);
}

/* Win16CreateDlg (Ord 123) -> 24 bytes:
 * HWND APIENTRY WinCreateDlg(HWND hwndParent, HWND hwndOwner, PFNWP pfnDlgProc, PDLGTEMPLATE pdlgt, PVOID pCreateParams) */
uint32_t CDECL os2_Win16CreateDlg(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 20);
    uint32_t hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t wp_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t wp_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t tpl_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t tpl_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    /* Nota: em OS/2 1.x WinCreateDlg tem 5 params = 20 bytes (HWND(4)+HWND(4)+PFNWP(4)+PDLGT(4)+PVOID(4)).
       Ajusta se a assinatura tiver flags extra. Aqui está o layout padrão de 20 bytes: */
    hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    hwndOwner  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    wp_sel     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    wp_off     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    tpl_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    tpl_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    HWND parent = (hwndParent <= 2) ? NULL : (HWND)(uintptr_t)hwndParent;
    HWND owner  = (hwndOwner  <= 2) ? NULL : (HWND)(uintptr_t)hwndOwner;
    const OS2_DLGTEMPLATE *tmpl = (tpl_sel || tpl_off) ? (const OS2_DLGTEMPLATE *)mode16to32(tpl_sel, tpl_off) : NULL;

    ensure_pm_frame_class();
    HWND hwndDlg = CreateWindowExA(
        WS_EX_DLGMODALFRAME, "WineOS2PMFrame", "OS/2 Dialog",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 320, 240,
        owner ? owner : parent, NULL, GetModuleHandleA(NULL), NULL
    );
    if (!hwndDlg) return cpu286_ret32(ctx, 0);

    if (wp_sel || wp_off) {
        SetPropA(hwndDlg, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)wp_sel);
        SetPropA(hwndDlg, "WineOS2Wp16Off", (HANDLE)(uintptr_t)wp_off);
    }
    if (tmpl && tmpl->cbTemplate >= sizeof(OS2_DLGTEMPLATE)) {
        create_os2_dialog_controls(hwndDlg, (const uint8_t *)tmpl, tmpl->cbTemplate);
    }
    if (wp_sel || wp_off) {
        uint32_t createParams = ((uint32_t)prm_sel << 16) | prm_off;
        pmwin_call_wndproc16(wp_sel, wp_off, (ULONG)(uintptr_t)hwndDlg, OS2_WM_INITDLG, hwndOwner, createParams);
    }
    pmwin_bind_cpu286(ctx);
    return cpu286_ret32(ctx, (uint32_t)(uintptr_t)hwndDlg);
}

/* Win16ProcessDlg (Ord 124) -> 4 bytes:
 * USHORT APIENTRY WinProcessDlg(HWND hwndDlg) */
uint16_t CDECL os2_Win16ProcessDlg(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG res = os2_WinProcessDlg(hwndDlg);
    pmwin_bind_cpu286(ctx);
    return (uint16_t)res;
}

/* Win16SetDlgItemShort (Ord 128) -> 10 bytes:
 * BOOL APIENTRY WinSetDlgItemShort(HWND hwndDlg, USHORT idItem, USHORT usValue, BOOL fSigned) */
uint16_t CDECL os2_Win16SetDlgItemShort(CPU286_Context *ctx) {
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idItem  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t usValue = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fSigned = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetDlgItemShort(hwndDlg, (ULONG)idItem, usValue, (BOOL32)fSigned) ? 1 : 0;
}

/* Win16QueryDlgItemShort (Ord 129) -> 12 bytes:
 * BOOL APIENTRY WinQueryDlgItemShort(HWND hwndDlg, USHORT idItem, PSHORT psResult, BOOL fSigned) */
uint16_t CDECL os2_Win16QueryDlgItemShort(CPU286_Context *ctx) {
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t idItem  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t res_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t res_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fSigned = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    PUSHORT pusVal = (res_sel || res_off) ? (PUSHORT)mode16to32(res_sel, res_off) : NULL;
    return os2_WinQueryDlgItemShort(hwndDlg, (ULONG)idItem, pusVal, (BOOL32)fSigned) ? 1 : 0;
}

/* Win16MapDlgPoints (Ord 130) -> 12 bytes:
 * BOOL APIENTRY WinMapDlgPoints(HWND hwndDlg, PPOINTL prgptl, USHORT cwpt, BOOL fCalcWindow) */
uint16_t CDECL os2_Win16MapDlgPoints(CPU286_Context *ctx) {
    uint32_t hwndDlg     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t pt_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pt_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cwpt        = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fCalcWindow = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_POINTL prgptl = (pt_sel || pt_off) ? (POS2_POINTL)mode16to32(pt_sel, pt_off) : NULL;
    return os2_WinMapDlgPoints(hwndDlg, prgptl, (ULONG)cwpt, (BOOL32)fCalcWindow) ? 1 : 0;
}

/* Win16SubclassWindow (Ord 37) -> 8 bytes:
 * PFNWP APIENTRY WinSubclassWindow(HWND hwnd, PFNWP pfnwp) */
uint32_t CDECL os2_Win16SubclassWindow(CPU286_Context *ctx) {
    uint32_t hwnd   = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t wp_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t wp_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    HWND target = (HWND)(uintptr_t)hwnd;
    if (!target) return cpu286_ret32(ctx, 0);

    uint16_t prev_sel = (uint16_t)(uintptr_t)GetPropA(target, "WineOS2Wp16Sel");
    uint16_t prev_off = (uint16_t)(uintptr_t)GetPropA(target, "WineOS2Wp16Off");

    SetPropA(target, "WineOS2Wp16Sel", (HANDLE)(uintptr_t)wp_sel);
    SetPropA(target, "WineOS2Wp16Off", (HANDLE)(uintptr_t)wp_off);

    uint32_t prev_far = ((uint32_t)prev_sel << 16) | prev_off;
    return cpu286_ret32(ctx, prev_far);
}

/* Win16QueryDlgItemText (Ord 135) -> 12 bytes */
uint16_t CDECL os2_Win16QueryDlgItemText(CPU286_Context *ctx) {
    uint32_t hwndDlg      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t idItem       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cchBufferMax = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PSZ pszBuffer         = (buf_sel || buf_off) ? (PSZ)mode16to32(buf_sel, buf_off) : NULL;
    return (uint16_t)os2_WinQueryDlgItemText(hwndDlg, (ULONG)idItem, (LONG)cchBufferMax, pszBuffer);
}

/* Win16SetDlgItemText (Ord 134) -> 10 bytes */
uint16_t CDECL os2_Win16SetDlgItemText(CPU286_Context *ctx) {
    uint32_t hwndDlg = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t idItem  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t txt_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t txt_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    const char *psz  = (txt_sel || txt_off) ? (const char *)mode16to32(txt_sel, txt_off) : NULL;
    return os2_WinSetDlgItemText(hwndDlg, (ULONG)idItem, psz) ? 1 : 0;
}

/* Win16LoadString (Ord 157) -> 14 bytes */
uint16_t CDECL os2_Win16LoadString(CPU286_Context *ctx) {
    uint32_t hab      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t hmod     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t idString = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cchMax   = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PSZ pszBuffer     = (buf_sel || buf_off) ? (PSZ)mode16to32(buf_sel, buf_off) : NULL;
    return (uint16_t)os2_WinLoadString(hab, (ULONG)hmod, (ULONG)idString, (LONG)cchMax, pszBuffer);
}

/* Win16LoadMessage (Ord 158) -> 14 bytes */
uint16_t CDECL os2_Win16LoadMessage(CPU286_Context *ctx) {
    uint32_t hab       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t hmod      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t idMessage = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    int16_t  cchMax    = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off   = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PSZ pszBuffer      = (buf_sel || buf_off) ? (PSZ)mode16to32(buf_sel, buf_off) : NULL;
    return (uint16_t)os2_WinLoadMessage(hab, (ULONG)hmod, (ULONG)idMessage, (LONG)cchMax, pszBuffer);
}
