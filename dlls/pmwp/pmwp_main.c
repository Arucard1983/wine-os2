/*
 *  pmwp_main.c - OS/2 32-bit Workplace Shell (WPS) Subsystem
 *  (c) Arucard 2026-2027 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <shlobj.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

#define WINEOS2_REG_WPS_BASE    "Software\\Wine\\WineOS2\\WPS"
#define WINEOS2_REG_WPS_OBJECTS "Software\\Wine\\WineOS2\\WPS\\Objects"
#define WINEOS2_REG_WPS_IDS     "Software\\Wine\\WineOS2\\WPS\\ObjectIDs"

#define MAX_WPS_OBJECTS 64
#define WPS_HOBJ_BASE   0x00003001U

OS2_SYSCALL32_ENTRY *virtual_syscall32 = NULL;

typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char *mod_name, uint32_t ordinal, const char *func_name, void *thunk_ptr);

typedef struct {
    BOOL  in_use;
    ULONG hobj;
    char  cls_name[64];
    char  title[128];
    char  location[128];
    char  object_id[128];
    char  exename[MAX_PATH];
    char  startupdir[MAX_PATH];
    char  iconfile[MAX_PATH];
    char  parameters[256];
} WPS_OBJECT_ENTRY;

static WPS_OBJECT_ENTRY g_wps_objects[MAX_WPS_OBJECTS];

static ULONG alloc_persistent_hobj(void) {
    HKEY hKey;
    DWORD next_val = WPS_HOBJ_BASE;
    DWORD type = 0, size = sizeof(DWORD);

    if (RegCreateKeyExA(HKEY_CURRENT_USER, WINEOS2_REG_WPS_BASE, 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY,
                        NULL, &hKey, NULL) == ERROR_SUCCESS) {
        if (RegQueryValueExA(hKey, "NextHObject", NULL, &type, (LPBYTE)&next_val, &size) != ERROR_SUCCESS ||
            type != REG_DWORD || next_val < WPS_HOBJ_BASE) {
            next_val = WPS_HOBJ_BASE;
        }
        DWORD updated = next_val + 1;
        RegSetValueExA(hKey, "NextHObject", 0, REG_DWORD, (const BYTE *)&updated, sizeof(DWORD));
        RegCloseKey(hKey);
    }
    return (ULONG)next_val;
}

static void save_wps_object_to_registry(const WPS_OBJECT_ENTRY *obj) {
    if (!obj || obj->hobj == 0) return;

    char subkey[256];
    snprintf(subkey, sizeof(subkey), "%s\\0x%08lX", WINEOS2_REG_WPS_OBJECTS, obj->hobj);

    HKEY hKey;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, subkey, 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY,
                        NULL, &hKey, NULL) == ERROR_SUCCESS) {
        RegSetValueExA(hKey, "Class",      0, REG_SZ, (const BYTE *)obj->cls_name,   (DWORD)strlen(obj->cls_name) + 1);
        RegSetValueExA(hKey, "Title",      0, REG_SZ, (const BYTE *)obj->title,      (DWORD)strlen(obj->title) + 1);
        RegSetValueExA(hKey, "Location",   0, REG_SZ, (const BYTE *)obj->location,   (DWORD)strlen(obj->location) + 1);
        RegSetValueExA(hKey, "ObjectID",   0, REG_SZ, (const BYTE *)obj->object_id,  (DWORD)strlen(obj->object_id) + 1);
        RegSetValueExA(hKey, "ExeName",    0, REG_SZ, (const BYTE *)obj->exename,    (DWORD)strlen(obj->exename) + 1);
        RegSetValueExA(hKey, "StartupDir", 0, REG_SZ, (const BYTE *)obj->startupdir, (DWORD)strlen(obj->startupdir) + 1);
        RegSetValueExA(hKey, "IconFile",   0, REG_SZ, (const BYTE *)obj->iconfile,   (DWORD)strlen(obj->iconfile) + 1);
        RegSetValueExA(hKey, "Parameters", 0, REG_SZ, (const BYTE *)obj->parameters, (DWORD)strlen(obj->parameters) + 1);
        RegCloseKey(hKey);
    }

    if (obj->object_id[0] != '\0') {
        HKEY hIdKey;
        if (RegCreateKeyExA(HKEY_CURRENT_USER, WINEOS2_REG_WPS_IDS, 0, NULL,
                            REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY,
                            NULL, &hIdKey, NULL) == ERROR_SUCCESS) {
            DWORD hval = (DWORD)obj->hobj;
            RegSetValueExA(hIdKey, obj->object_id, 0, REG_DWORD, (const BYTE *)&hval, sizeof(DWORD));
            RegCloseKey(hIdKey);
        }
    }
}

static BOOL load_wps_object_from_registry(ULONG hobj, WPS_OBJECT_ENTRY *out_obj) {
    if (!out_obj || hobj == 0) return FALSE;

    char subkey[256];
    snprintf(subkey, sizeof(subkey), "%s\\0x%08lX", WINEOS2_REG_WPS_OBJECTS, hobj);

    HKEY hKey;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return FALSE;
    }

    memset(out_obj, 0, sizeof(*out_obj));
    out_obj->in_use = TRUE;
    out_obj->hobj   = hobj;

    DWORD sz;
    sz = sizeof(out_obj->cls_name);   RegQueryValueExA(hKey, "Class",      NULL, NULL, (LPBYTE)out_obj->cls_name,   &sz);
    sz = sizeof(out_obj->title);      RegQueryValueExA(hKey, "Title",      NULL, NULL, (LPBYTE)out_obj->title,      &sz);
    sz = sizeof(out_obj->location);   RegQueryValueExA(hKey, "Location",   NULL, NULL, (LPBYTE)out_obj->location,   &sz);
    sz = sizeof(out_obj->object_id);  RegQueryValueExA(hKey, "ObjectID",   NULL, NULL, (LPBYTE)out_obj->object_id,  &sz);
    sz = sizeof(out_obj->exename);    RegQueryValueExA(hKey, "ExeName",    NULL, NULL, (LPBYTE)out_obj->exename,    &sz);
    sz = sizeof(out_obj->startupdir); RegQueryValueExA(hKey, "StartupDir", NULL, NULL, (LPBYTE)out_obj->startupdir, &sz);
    sz = sizeof(out_obj->iconfile);   RegQueryValueExA(hKey, "IconFile",   NULL, NULL, (LPBYTE)out_obj->iconfile,   &sz);
    sz = sizeof(out_obj->parameters); RegQueryValueExA(hKey, "Parameters", NULL, NULL, (LPBYTE)out_obj->parameters, &sz);

    RegCloseKey(hKey);
    return TRUE;
}

static WPS_OBJECT_ENTRY *find_or_load_wps_object(ULONG hobj) {
    if (hobj == 0) return NULL;

    for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
        if (g_wps_objects[i].in_use && g_wps_objects[i].hobj == hobj) {
            return &g_wps_objects[i];
        }
    }

    WPS_OBJECT_ENTRY loaded;
    if (load_wps_object_from_registry(hobj, &loaded)) {
        for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
            if (!g_wps_objects[i].in_use) {
                g_wps_objects[i] = loaded;
                return &g_wps_objects[i];
            }
        }
    }
    return NULL;
}

static ULONG lookup_wps_hobj_by_id(const char *pszObjectId) {
    if (!pszObjectId || pszObjectId[0] == '\0') return 0;

    for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
        if (g_wps_objects[i].in_use && _stricmp(g_wps_objects[i].object_id, pszObjectId) == 0) {
            return g_wps_objects[i].hobj;
        }
    }

    HKEY hKey;
    DWORD hval = 0, type = 0, size = sizeof(DWORD);
    if (RegOpenKeyExA(HKEY_CURRENT_USER, WINEOS2_REG_WPS_IDS, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        LONG res = RegQueryValueExA(hKey, pszObjectId, NULL, &type, (LPBYTE)&hval, &size);
        RegCloseKey(hKey);
        if (res == ERROR_SUCCESS && type == REG_DWORD && hval != 0) {
            return (ULONG)hval;
        }
    }
    return 0;
}

static void parse_wps_setup_string(WPS_OBJECT_ENTRY *obj, const char *setup) {
    if (!obj || !setup || setup[0] == '\0') return;

    char buf[1024];
    lstrcpynA(buf, setup, sizeof(buf));

    char *token = strtok(buf, ";");
    while (token) {
        char *eq = strchr(token, '=');
        if (eq) {
            *eq = '\0';
            const char *key = token;
            const char *val = eq + 1;

            if (_stricmp(key, "EXENAME") == 0) {
                lstrcpynA(obj->exename, val, sizeof(obj->exename));
            } else if (_stricmp(key, "STARTUPDIR") == 0) {
                lstrcpynA(obj->startupdir, val, sizeof(obj->startupdir));
            } else if (_stricmp(key, "ICONFILE") == 0) {
                lstrcpynA(obj->iconfile, val, sizeof(obj->iconfile));
            } else if (_stricmp(key, "PARAMETERS") == 0) {
                lstrcpynA(obj->parameters, val, sizeof(obj->parameters));
            } else if (_stricmp(key, "OBJECTID") == 0) {
                lstrcpynA(obj->object_id, val, sizeof(obj->object_id));
            } else if (_stricmp(key, "TITLE") == 0) {
                lstrcpynA(obj->title, val, sizeof(obj->title));
            }
        }
        token = strtok(NULL, ";");
    }
}

static BOOL win_path_to_unix(const char *win_path, char *out_unix, size_t max_len) {
    if (!win_path || win_path[0] == '\0') return FALSE;

    char cmd[MAX_PATH * 2];
    snprintf(cmd, sizeof(cmd), "winepath -u \"%s\"", win_path);

    FILE *fp = _popen(cmd, "r");
    if (!fp) return FALSE;

    out_unix[0] = '\0';
    if (fgets(out_unix, (int)max_len, fp)) {
        size_t len = strlen(out_unix);
        while (len > 0 && (out_unix[len - 1] == '\n' || out_unix[len - 1] == '\r')) {
            out_unix[--len] = '\0';
        }
    }
    _pclose(fp);
    return (out_unix[0] != '\0');
}

static void get_desktop_file_path(const char *safe_name, char *out_path, size_t max_len) {
    char desktop_dir[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desktop_dir)) && desktop_dir[0] != '\0') {
        snprintf(out_path, max_len, "%s\\%s.desktop", desktop_dir, safe_name);
        return;
    }

    char user_profile[MAX_PATH] = {0};
    if (GetEnvironmentVariableA("USERPROFILE", user_profile, sizeof(user_profile)) > 0) {
        snprintf(out_path, max_len, "%s\\Desktop\\%s.desktop", user_profile, safe_name);
    } else {
        snprintf(out_path, max_len, "%s.desktop", safe_name);
    }
}

static void sanitize_desktop_name(const char *title, char *safe_name, size_t max_len) {
    size_t j = 0;
    for (size_t i = 0; title && title[i] != '\0' && j + 1 < max_len; i++) {
        char c = title[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            safe_name[j++] = '_';
        } else if (c == '\r' || c == '\n') {
            safe_name[j++] = ' ';
        } else {
            safe_name[j++] = c;
        }
    }
    safe_name[j] = '\0';
    if (safe_name[0] == '\0') {
        lstrcpynA(safe_name, "OS2_Program", (int)max_len);
    }
}

static void sync_wps_object_to_desktop(const WPS_OBJECT_ENTRY *obj) {
    if (!obj || _stricmp(obj->cls_name, "WPProgram") != 0 || obj->exename[0] == '\0') {
        return;
    }

    char safe_name[128];
    sanitize_desktop_name(obj->title, safe_name, sizeof(safe_name));

    char wineos2_win[MAX_PATH] = {0};
    char wineos2_unix[MAX_PATH] = "wineos2.exe";
    if (GetModuleFileNameA(NULL, wineos2_win, sizeof(wineos2_win)) > 0) {
        win_path_to_unix(wineos2_win, wineos2_unix, sizeof(wineos2_unix));
    }

    char exe_unix[MAX_PATH] = {0};
    if (!win_path_to_unix(obj->exename, exe_unix, sizeof(exe_unix))) {
        lstrcpynA(exe_unix, obj->exename, sizeof(exe_unix));
    }

    char dir_unix[MAX_PATH] = {0};
    if (obj->startupdir[0] != '\0') {
        win_path_to_unix(obj->startupdir, dir_unix, sizeof(dir_unix));
    }

    char icon_unix[MAX_PATH] = {0};
    if (obj->iconfile[0] != '\0') {
        win_path_to_unix(obj->iconfile, icon_unix, sizeof(icon_unix));
    }

    char desktop_file[MAX_PATH * 2];
    get_desktop_file_path(safe_name, desktop_file, sizeof(desktop_file));

    FILE *f = fopen(desktop_file, "wb");
    if (f) {
        fprintf(f, "[Desktop Entry]\n");
        fprintf(f, "Version=1.0\n");
        fprintf(f, "Type=Application\n");
        fprintf(f, "Name=%s\n", obj->title[0] ? obj->title : safe_name);
        if (obj->parameters[0] != '\0') {
            fprintf(f, "Exec=wine \"%s\" \"%s\" %s\n", wineos2_unix, exe_unix, obj->parameters);
        } else {
            fprintf(f, "Exec=wine \"%s\" \"%s\"\n", wineos2_unix, exe_unix);
        }
        if (dir_unix[0] != '\0') {
            fprintf(f, "Path=%s\n", dir_unix);
        }
        if (icon_unix[0] != '\0') {
            fprintf(f, "Icon=%s\n", icon_unix);
        }
        fprintf(f, "Terminal=false\n");
        fprintf(f, "Categories=Game;Emulator;\n");
        fclose(f);

        _chmod(desktop_file, 0755);
        printf("[PMWP] Synced Linux launcher: '%s' -> Exec='%s'\n", desktop_file, exe_unix);
        fflush(stdout);
    }
}

BOOL32 CDECL os2_WinSetObjectData(ULONG object, const char *pszSetupString) {
    printf("[PMWP] WinSetObjectData hObj=0x%08lX Setup='%s'\n",
           object, pszSetupString ? pszSetupString : "");
    fflush(stdout);

    WPS_OBJECT_ENTRY *obj = find_or_load_wps_object(object);
    if (!obj) return FALSE;

    parse_wps_setup_string(obj, pszSetupString);
    save_wps_object_to_registry(obj);
    sync_wps_object_to_desktop(obj);
    return TRUE;
}

ULONG CDECL os2_WinCreateObject(const char *pszClassName, const char *pszTitle,
                                const char *pszSetupString, const char *pszLocation,
                                ULONG ulFlags) {
    printf("[PMWP] WinCreateObject Class='%s' Title='%s' Loc='%s' Setup='%s' Flags=0x%08lX\n",
           pszClassName ? pszClassName : "",
           pszTitle ? pszTitle : "",
           pszLocation ? pszLocation : "",
           pszSetupString ? pszSetupString : "",
           ulFlags);
    fflush(stdout);

    WPS_OBJECT_ENTRY temp;
    memset(&temp, 0, sizeof(temp));
    if (pszClassName) lstrcpynA(temp.cls_name, pszClassName, sizeof(temp.cls_name));
    if (pszTitle)     lstrcpynA(temp.title,    pszTitle,     sizeof(temp.title));
    if (pszLocation)  lstrcpynA(temp.location, pszLocation,  sizeof(temp.location));
    parse_wps_setup_string(&temp, pszSetupString);

    ULONG existing_hobj = lookup_wps_hobj_by_id(temp.object_id);
    if (existing_hobj != 0) {
        if (ulFlags == 0) {
            return 0;
        }
        WPS_OBJECT_ENTRY *existing = find_or_load_wps_object(existing_hobj);
        if (existing) {
            if (ulFlags == 1) {
                temp.in_use = TRUE;
                temp.hobj   = existing_hobj;
                *existing   = temp;
            } else {
                if (pszTitle && pszTitle[0])       lstrcpynA(existing->title,    pszTitle,    sizeof(existing->title));
                if (pszLocation && pszLocation[0]) lstrcpynA(existing->location, pszLocation, sizeof(existing->location));
                parse_wps_setup_string(existing, pszSetupString);
            }
            save_wps_object_to_registry(existing);
            sync_wps_object_to_desktop(existing);
            return existing->hobj;
        }
    }

    WPS_OBJECT_ENTRY *slot = NULL;
    for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
        if (!g_wps_objects[i].in_use) {
            slot = &g_wps_objects[i];
            break;
        }
    }
    if (!slot) return 0;

    temp.in_use = TRUE;
    temp.hobj   = alloc_persistent_hobj();
    *slot       = temp;

    save_wps_object_to_registry(slot);
    sync_wps_object_to_desktop(slot);
    return slot->hobj;
}

ULONG CDECL os2_WinQueryObject(const char *pszObjectID) {
    ULONG hobj = lookup_wps_hobj_by_id(pszObjectID);
    printf("[PMWP] WinQueryObject ID='%s' -> hObj=0x%08lX\n",
           pszObjectID ? pszObjectID : "", hobj);
    fflush(stdout);
    return hobj;
}

BOOL32 CDECL os2_WinDestroyObject(ULONG hObject) {
    WPS_OBJECT_ENTRY *obj = find_or_load_wps_object(hObject);
    if (!obj) return FALSE;

    if (obj->object_id[0] != '\0') {
        HKEY hIdKey;
        if (RegOpenKeyExA(HKEY_CURRENT_USER, WINEOS2_REG_WPS_IDS, 0, KEY_WRITE | KEY_WOW64_64KEY, &hIdKey) == ERROR_SUCCESS) {
            RegDeleteValueA(hIdKey, obj->object_id);
            RegCloseKey(hIdKey);
        }
    }

    char subkey[256];
    snprintf(subkey, sizeof(subkey), "%s\\0x%08lX", WINEOS2_REG_WPS_OBJECTS, hObject);
    RegDeleteKeyExA(HKEY_CURRENT_USER, subkey, KEY_WOW64_64KEY, 0);

    if (_stricmp(obj->cls_name, "WPProgram") == 0) {
        char safe_name[128], desktop_file[MAX_PATH * 2];
        sanitize_desktop_name(obj->title, safe_name, sizeof(safe_name));
        get_desktop_file_path(safe_name, desktop_file, sizeof(desktop_file));
        DeleteFileA(desktop_file);
    }

    memset(obj, 0, sizeof(*obj));
    return TRUE;
}

uint32_t CDECL os2_Win32SetObjectData(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetObjectData(args[0], (const char *)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32DestroyObject(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDestroyObject(args[0]);
}

uint32_t CDECL os2_Win32QueryObject(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryObject((const char *)(uintptr_t)args[0]);
}

uint32_t CDECL os2_Win32CreateObject(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateObject(
        (const char *)(uintptr_t)args[0],
        (const char *)(uintptr_t)args[1],
        (const char *)(uintptr_t)args[2],
        (const char *)(uintptr_t)args[3],
        args[4]
    );
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
        PFN_wineos2_register_syscall32 pfnRegister32;

        DisableThreadLibraryCalls(hinstDLL);

        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY *)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("PMWP", 250, "WINSETOBJECTDATA", os2_Win32SetObjectData);
        pfnRegister32("PMWP", 251, "WINDESTROYOBJECT", os2_Win32DestroyObject);
        pfnRegister32("PMWP", 252, "WINQUERYOBJECT",   os2_Win32QueryObject);
        pfnRegister32("PMWP", 281, "WINCREATEOBJECT",  os2_Win32CreateObject);

        printf("[PmWp] Autonomous 32-bit PMWP registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}
