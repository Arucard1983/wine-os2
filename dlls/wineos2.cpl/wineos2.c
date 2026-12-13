/*
 *  wineos2.c - Wine-OS/2 Control Panel Applet Engine
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SNDMSG SendMessageA
#include <commctrl.h>
#include <shellapi.h>
#include <cpl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WINEOS2_REG_ENV      "Software\\Wine\\WineOS2\\Environment"
#define WINEOS2_REG_CFGSYS   "Software\\Wine\\WineOS2\\Config.Sys"
#define WINEOS2_REG_OS2INI   "Software\\Wine\\WineOS2\\OS2.INI"
#define WINEOS2_REG_OS2SYS   "Software\\Wine\\WineOS2\\OS2SYS.INI"

#define IDC_TAB_MAIN         1000
#define IDC_BTN_WINECFG      1001
#define IDD_MAIN_DIALOG      100
#define IDD_TAB_CONFIGSYS    101
#define IDD_TAB_ENV          102
#define IDD_TAB_EXTRA        103

static HWND hTabPages[3] = { NULL, NULL, NULL };

/* Hive descriptor table for the Extra Keys Inspector */
typedef struct {
    const char* label;
    HKEY        root;
    const char* subkey;
} REG_HIVE_TARGET;

static const REG_HIVE_TARGET g_hives[] = {
    { "HKCU\\...\\OS2.INI (User Profile)",    HKEY_CURRENT_USER,  WINEOS2_REG_OS2INI },
    { "HKLM\\...\\OS2SYS.INI (System INI)",   HKEY_LOCAL_MACHINE, WINEOS2_REG_OS2SYS },
    { "HKLM\\...\\Config.Sys (Directives)",   HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS },
    { "HKLM\\...\\Environment (Variables)",   HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV    }
};

/* =========================================================================
 * REGISTRY HELPERS
 * ========================================================================= */
static void save_reg_string(HKEY root, const char* subkey, const char* value_name, DWORD reg_type, const char* buffer) {
    HKEY hKey;
    if (RegCreateKeyExA(root, subkey, 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        RegSetValueExA(hKey, value_name, 0, reg_type, (const BYTE*)buffer, (DWORD)strlen(buffer) + 1);
        RegCloseKey(hKey);
    }
}

static void save_reg_dword(HKEY root, const char* subkey, const char* value_name, DWORD val) {
    HKEY hKey;
    if (RegCreateKeyExA(root, subkey, 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        RegSetValueExA(hKey, value_name, 0, REG_DWORD, (const BYTE*)&val, sizeof(DWORD));
        RegCloseKey(hKey);
    }
}

static void load_reg_string(HKEY root, const char* subkey, const char* value_name, char* buffer, DWORD size, const char* def_val) {
    HKEY hKey;
    DWORD type;
    if (RegOpenKeyExA(root, subkey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExA(hKey, value_name, NULL, &type, (BYTE*)buffer, &size) != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ)) {
            snprintf(buffer, size, "%s", def_val);
        }
        RegCloseKey(hKey);
    } else {
        snprintf(buffer, size, "%s", def_val);
    }
}

static DWORD load_reg_dword(HKEY root, const char* subkey, const char* value_name, DWORD def_val) {
    HKEY hKey;
    DWORD type, val = def_val, size = sizeof(DWORD);
    char str_buf[64];

    if (RegOpenKeyExA(root, subkey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExA(hKey, value_name, NULL, &type, (BYTE*)&val, &size) == ERROR_SUCCESS && type == REG_DWORD) {
            RegCloseKey(hKey);
            return val;
        }
        size = sizeof(str_buf);
        if (RegQueryValueExA(hKey, value_name, NULL, &type, (BYTE*)str_buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
            RegCloseKey(hKey);
            return (DWORD)strtoul(str_buf, NULL, 10);
        }
        RegCloseKey(hKey);
    }
    return def_val;
}

/* =========================================================================
 * TAB 0: SYSTEM & CONFIG.SYS
 * ========================================================================= */
INT_PTR CALLBACK TabConfigSysProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    char buf[4096];

    if (uMsg == WM_INITDIALOG) {
        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "OS2Version", buf, sizeof(buf), "0000140A");
        SetDlgItemTextA(hDlg, 201, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "OS2MachineMode", buf, sizeof(buf), "1");
        SetDlgItemTextA(hDlg, 202, buf);

        DWORD threads = load_reg_dword(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "THREADS", 1024);
        snprintf(buf, sizeof(buf), "%lu", (unsigned long)threads);
        SetDlgItemTextA(hDlg, 203, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "LIBPATH", buf, sizeof(buf), ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM");
        SetDlgItemTextA(hDlg, 204, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "PROTSHELL", buf, sizeof(buf), "C:\\OS2\\PMSHELL.EXE");
        SetDlgItemTextA(hDlg, 205, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "PROTSHELL", buf, sizeof(buf), "C:\\OS2\\PMSHELL.EXE");
        SetDlgItemTextA(hDlg, 205, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "IOPL", buf, sizeof(buf), "NO");
        CheckDlgButton(hDlg, 206, (_stricmp(buf, "YES") == 0 || strcmp(buf, "1") == 0) ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;

    }
    return FALSE;
}

/* =========================================================================
 * TAB 1: ENVIRONMENT VARIABLES
 * ========================================================================= */
INT_PTR CALLBACK TabEnvProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    char buf[4096];

    if (uMsg == WM_INITDIALOG) {
        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "PATH", buf, sizeof(buf), "C:\\OS2;C:\\OS2\\SYSTEM;%PATH%");
        SetDlgItemTextA(hDlg, 301, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "DPATH", buf, sizeof(buf), "C:\\OS2;C:\\OS2\\SYSTEM");
        SetDlgItemTextA(hDlg, 302, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "HELP", buf, sizeof(buf), "C:\\OS2\\HELP");
        SetDlgItemTextA(hDlg, 303, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "BOOKSHELF", buf, sizeof(buf), "C:\\OS2\\BOOK");
        SetDlgItemTextA(hDlg, 304, buf);

        load_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "TMP", buf, sizeof(buf), "%TEMP%");
        SetDlgItemTextA(hDlg, 305, buf);
        return TRUE;
    }
    return FALSE;
}

/* =========================================================================
 * TAB 2: OS2.INI & EXTRA KEYS INSPECTOR
 * ========================================================================= */
static void populate_extra_listview(HWND hDlg) {
    HWND hCombo = GetDlgItem(hDlg, 401);
    HWND hList  = GetDlgItem(hDlg, 403);
    int sel = (int)SendMessageA(hCombo, CB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= 4) sel = 0;

    ListView_DeleteAllItems(hList);

    HKEY hKey;
    if (RegOpenKeyExA(g_hives[sel].root, g_hives[sel].subkey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return;
    }

    DWORD index = 0;
    char val_name[256];
    BYTE val_data[2048];

    while (1) {
        DWORD name_len = sizeof(val_name);
        DWORD data_len = sizeof(val_data);
        DWORD type = 0;

        LONG res = RegEnumValueA(hKey, index++, val_name, &name_len, NULL, &type, val_data, &data_len);
        if (res == ERROR_NO_MORE_ITEMS) break;
        if (res != ERROR_SUCCESS) continue;

        LVITEMA lvi;
        memset(&lvi, 0, sizeof(lvi));
        lvi.mask    = LVIF_TEXT;
        lvi.iItem   = ListView_GetItemCount(hList);
        lvi.pszText = val_name;
        int row = ListView_InsertItemA(hList, &lvi);

        const char* type_str = "REG_BINARY";
        char data_str[2048] = {0};

        if (type == REG_SZ) {
            type_str = "REG_SZ";
            val_data[sizeof(val_data) - 1] = '\0';
            lstrcpynA(data_str, (const char*)val_data, sizeof(data_str));
        } else if (type == REG_EXPAND_SZ) {
            type_str = "REG_EXPAND_SZ";
            val_data[sizeof(val_data) - 1] = '\0';
            lstrcpynA(data_str, (const char*)val_data, sizeof(data_str));
        } else if (type == REG_DWORD && data_len >= sizeof(DWORD)) {
            type_str = "REG_DWORD";
            snprintf(data_str, sizeof(data_str), "%lu (0x%lX)",
                     (unsigned long)*(DWORD*)val_data, (unsigned long)*(DWORD*)val_data);
        } else {
            snprintf(data_str, sizeof(data_str), "<%lu bytes>", (unsigned long)data_len);
        }

        ListView_SetItemTextA(hList, row, 1, (LPSTR)type_str);
        ListView_SetItemTextA(hList, row, 2, data_str);
    }

    RegCloseKey(hKey);
}

INT_PTR CALLBACK TabExtraProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_INITDIALOG: {
            HWND hCombo = GetDlgItem(hDlg, 401);
            HWND hList  = GetDlgItem(hDlg, 403);

            for (int i = 0; i < 4; i++) {
                SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)g_hives[i].label);
            }
            SendMessageA(hCombo, CB_SETCURSEL, 0, 0);

            ListView_SetExtendedListViewStyle(hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

            LVCOLUMNA lvc;
            memset(&lvc, 0, sizeof(lvc));
            lvc.mask = LVCF_TEXT | LVCF_WIDTH;

            lvc.pszText = "Key / Variable";
            lvc.cx      = 95;
            ListView_InsertColumnA(hList, 0, &lvc);

            lvc.pszText = "Type";
            lvc.cx      = 75;
            ListView_InsertColumnA(hList, 1, &lvc);

            lvc.pszText = "Data";
            lvc.cx      = 100;
            ListView_InsertColumnA(hList, 2, &lvc);

            populate_extra_listview(hDlg);
            return TRUE;
        }

        case WM_NOTIFY: {
            NMHDR* pnmh = (NMHDR*)lParam;
            if (pnmh->idFrom == 403 && pnmh->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* pnmv = (NMLISTVIEW*)lParam;
                if (pnmv->uNewState & LVIS_SELECTED) {
                    char name_buf[256] = {0};
                    char val_buf[2048] = {0};
                    ListView_GetItemTextA(pnmh->hwndFrom, pnmv->iItem, 0, name_buf, sizeof(name_buf));
                    ListView_GetItemTextA(pnmh->hwndFrom, pnmv->iItem, 2, val_buf, sizeof(val_buf));
                    SetDlgItemTextA(hDlg, 404, name_buf);
                    SetDlgItemTextA(hDlg, 405, val_buf);
                }
            }
            break;
        }
        case WM_COMMAND: {
            int ctrl_id = LOWORD(wParam);
            int code    = HIWORD(wParam);
            if ((ctrl_id == 401 && code == CBN_SELCHANGE) || ctrl_id == 402) {
                populate_extra_listview(hDlg);
                return TRUE;
            }
            if (ctrl_id == 406) { /* Set / Add Entry */
                int sel = (int)SendDlgItemMessageA(hDlg, 401, CB_GETCURSEL, 0, 0);
                char name_buf[256] = {0};
                char val_buf[2048] = {0};
                GetDlgItemTextA(hDlg, 404, name_buf, sizeof(name_buf));
                GetDlgItemTextA(hDlg, 405, val_buf, sizeof(val_buf));
                if (sel >= 0 && sel < 4 && name_buf[0] != '\0') {
                    DWORD reg_type = (strchr(val_buf, '%') != NULL) ? REG_EXPAND_SZ : REG_SZ;
                    save_reg_string(g_hives[sel].root, g_hives[sel].subkey, name_buf, reg_type, val_buf);
                    populate_extra_listview(hDlg);
                }
                return TRUE;
            }
            if (ctrl_id == 407) { /* Delete Entry */
                int sel = (int)SendDlgItemMessageA(hDlg, 401, CB_GETCURSEL, 0, 0);
                char name_buf[256] = {0};
                GetDlgItemTextA(hDlg, 404, name_buf, sizeof(name_buf));
                if (sel >= 0 && sel < 4 && name_buf[0] != '\0') {
                    HKEY hKey;
                    if (RegOpenKeyExA(g_hives[sel].root, g_hives[sel].subkey, 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
                        RegDeleteValueA(hKey, name_buf);
                        RegCloseKey(hKey);
                        SetDlgItemTextA(hDlg, 404, "");
                        SetDlgItemTextA(hDlg, 405, "");
                        populate_extra_listview(hDlg);
                    }
                }
                return TRUE;
            }
            break;
        }
    }
    return FALSE;
}
/* =========================================================================
 • * SAVE PRIMARY TABS (0 AND 1) ON OK
 • ========================================================================= */
static void save_primary_tabs(void) {
    char buf[4096];if (hTabPages[0]) {
        GetDlgItemTextA(hTabPages[0], 201, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "OS2Version", REG_SZ, buf);GetDlgItemTextA(hTabPages[0], 202, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "OS2MachineMode", REG_SZ, buf);GetDlgItemTextA(hTabPages[0], 203, buf, sizeof(buf));
        save_reg_dword(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "THREADS", (DWORD)strtoul(buf, NULL, 10));GetDlgItemTextA(hTabPages[0], 204, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "LIBPATH", REG_SZ, buf);GetDlgItemTextA(hTabPages[0], 205, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "PROTSHELL", REG_EXPAND_SZ, buf);
        BOOL iopl_checked = (IsDlgButtonChecked(hTabPages[0], 206) == BST_CHECKED);
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_CFGSYS, "IOPL", REG_SZ, iopl_checked ? "YES" : "NO");
    }if (hTabPages[1]) {
        GetDlgItemTextA(hTabPages[1], 301, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "PATH", REG_EXPAND_SZ, buf);GetDlgItemTextA(hTabPages[1], 302, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "DPATH", REG_SZ, buf);GetDlgItemTextA(hTabPages[1], 303, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "HELP", REG_SZ, buf);GetDlgItemTextA(hTabPages[1], 304, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "BOOKSHELF", REG_SZ, buf);GetDlgItemTextA(hTabPages[1], 305, buf, sizeof(buf));
        save_reg_string(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, "TMP", REG_EXPAND_SZ, buf);
    }
}
/* =========================================================================
 • * MAIN CONTAINER DIALOG PROCEDURE
 • ========================================================================= */
INT_PTR CALLBACK MainDialogProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_INITDIALOG: {
            HWND hTab = GetDlgItem(hDlg, IDC_TAB_MAIN);
            HINSTANCE hInst = GetModuleHandleA("wineos2.cpl");
            TCITEMA tie;memset(&tie, 0, sizeof(tie));
            tie.mask = TCIF_TEXT;tie.pszText = "System & Config.Sys";
            TabCtrl_InsertItemA(hTab, 0, &tie);tie.pszText = "Environment";
            TabCtrl_InsertItemA(hTab, 1, &tie);tie.pszText = "OS/2 INI & Extra";
            TabCtrl_InsertItemA(hTab, 2, &tie);hTabPages[0] = CreateDialogA(hInst, MAKEINTRESOURCEA(IDD_TAB_CONFIGSYS), hDlg, TabConfigSysProc);
            hTabPages[1] = CreateDialogA(hInst, MAKEINTRESOURCEA(IDD_TAB_ENV), hDlg, TabEnvProc);
            hTabPages[2] = CreateDialogA(hInst, MAKEINTRESOURCEA(IDD_TAB_EXTRA), hDlg, TabExtraProc);RECT rc;
            GetWindowRect(hTab, &rc);
            MapWindowPoints(HWND_DESKTOP, hDlg, (LPPOINT)&rc, 2);
            TabCtrl_AdjustRect(hTab, FALSE, &rc);for (int i = 0; i < 3; i++) {
                if (hTabPages[i]) {
                    SetWindowPos(hTabPages[i], HWND_TOP, rc.left, rc.top,
                                 rc.right - rc.left, rc.bottom - rc.top,
                                 (i == 0) ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
                }
            }
            return TRUE;
        }case WM_NOTIFY: {
            NMHDR *pnmh = (NMHDR *)lParam;
            if (pnmh->idFrom == IDC_TAB_MAIN && pnmh->code == TCN_SELCHANGE) {
                int sel = TabCtrl_GetCurSel(pnmh->hwndFrom);
                for (int i = 0; i < 3; i++) {
                    ShowWindow(hTabPages[i], (sel == i) ? SW_SHOW : SW_HIDE);
                }
                if (sel == 2 && hTabPages[2]) {
                    populate_extra_listview(hTabPages[2]);
                }
            }
            break;
        }case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case IDC_BTN_WINECFG:
                    ShellExecuteA(hDlg, "open", "winecfg.exe", NULL, NULL, SW_SHOWNORMAL);
                    return TRUE;case IDOK:
                    save_primary_tabs();
                    EndDialog(hDlg, IDOK);
                    return TRUE;case IDCANCEL:
                    EndDialog(hDlg, IDCANCEL);
                    return TRUE;
            }
            break;
        }
    }
    return FALSE;
}
/* =========================================================================
 • * CANONICAL CPLAPPLET EXPORT INTERFACE ENTRY POINT (MAPPED BY CONTROL.EXE)
 • ========================================================================= */
LONG CALLBACK CPlApplet(HWND hwndCPl, UINT uMsg, LPARAM lParam1, LPARAM lParam2) {
    switch (uMsg) {
        case CPL_INIT: {
            INITCOMMONCONTROLSEX icex;
            icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
            icex.dwICC  = ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES;
            InitCommonControlsEx(&icex);
            return TRUE;
        }case CPL_GETCOUNT:
        return 1;case CPL_INQUIRE: {
            CPLINFO *cplInfo = (CPLINFO *)lParam2;
            cplInfo->idIcon = 1;
            cplInfo->idName = 100;
            cplInfo->idInfo = -1;
            cplInfo->lData  = 0;
            break;
        }case CPL_DBLCLK:
        DialogBoxA(GetModuleHandleA("wineos2.cpl"), MAKEINTRESOURCEA(IDD_MAIN_DIALOG), hwndCPl, MainDialogProc);
        break;
    }
    return 0;
}
