/*
 *  pmwp_main.c - OS/2 32-bit Workplace Shell (WPS) Subsystem
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* =========================================================================
 * WPS OBJECT REGISTRY & LINUX .DESKTOP GENERATOR
 * ========================================================================= */
#define MAX_WPS_OBJECTS 64
#define WPS_HOBJ_BASE   0x00003001U

typedef struct {
    BOOL  in_use;
    ULONG hobj;
    char  cls_name[64];
    char  title[128];
    char  location[128];
    char  exename[MAX_PATH];
    char  startupdir[MAX_PATH];
    char  iconfile[MAX_PATH];
    char  parameters[256];
} WPS_OBJECT_ENTRY;

static WPS_OBJECT_ENTRY g_wps_objects[MAX_WPS_OBJECTS];
static ULONG g_next_hobj = WPS_HOBJ_BASE;

static WPS_OBJECT_ENTRY* find_wps_object(ULONG hobj) {
    for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
        if (g_wps_objects[i].in_use && g_wps_objects[i].hobj == hobj) {
            return &g_wps_objects[i];
        }
    }
    return NULL;
}

/* Extrai chave=valor do SetupString do OS/2 (ex: "EXENAME=C:\BINGO\BINGO.EXE;STARTUPDIR=C:\BINGO") */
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
            }
        }
        token = strtok(NULL, ";");
    }
}

/* Converte um caminho Win32/OS2 (C:\BINGO\BINGO.EXE) para caminho POSIX Linux via winepath */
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

/* Gera o ficheiro .desktop no Desktop do Linux (e/ou ~/.local/share/applications) */
static void sync_wps_object_to_desktop(const WPS_OBJECT_ENTRY *obj) {
    if (!obj || _stricmp(obj->cls_name, "WPProgram") != 0 || obj->exename[0] == '\0') {
        return;
    }

    char user_profile[MAX_PATH] = {0};
    if (GetEnvironmentVariableA("USERPROFILE", user_profile, sizeof(user_profile)) == 0) {
        return;
    }

    /* Sanitiza o título para nome de ficheiro (ex: "OS/2 PM Bingo" -> "OS_2 PM Bingo.desktop") */
    char safe_name[128];
    size_t j = 0;
    for (size_t i = 0; obj->title[i] != '\0' && j + 1 < sizeof(safe_name); i++) {
        char c = obj->title[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            safe_name[j++] = '_';
        } else if (c == '\r' || c == '\n') {
            safe_name[j++] = ' ';
        } else {
            safe_name[j++] = c;
        }
    }
    safe_name[j] = '\0';
    if (safe_name[0] == '\0') strcpy(safe_name, "OS2_Program");

    /* Resolve caminho Linux do wineos2.exe e do executável alvo */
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

    /* Destino principal: <WP_DESKTOP> -> %USERPROFILE%\Desktop\<Titulo>.desktop */
    char desktop_file[MAX_PATH * 2];
    snprintf(desktop_file, sizeof(desktop_file), "%s\\Desktop\\%s.desktop", user_profile, safe_name);

    FILE *f = fopen(desktop_file, "wb");
    if (!f) {
        /* Fallback para menu de aplicações caso Desktop não exista */
        snprintf(desktop_file, sizeof(desktop_file), "%s\\Local Settings\\Application Data\\..\\..\\..\\..\\.local\\share\\applications\\%s.desktop", user_profile, safe_name);
        f = fopen(desktop_file, "wb");
    }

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

        printf("[PMWP] Created Linux launcher: '%s' -> Exec='%s'\n", desktop_file, exe_unix);
        fflush(stdout);
    }
}

/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

/* WinSetObjectData (#250) */
BOOL32 CDECL os2_WinSetObjectData(ULONG object, const char *pszSetupString) {
    printf("[PMWP] WinSetObjectData hObj=0x%08X Setup='%s'\n",
           object, pszSetupString ? pszSetupString : "");
    fflush(stdout);

    WPS_OBJECT_ENTRY *obj = find_wps_object(object);
    if (obj) {
        parse_wps_setup_string(obj, pszSetupString);
        sync_wps_object_to_desktop(obj);
    }
    return TRUE;
}

/* WinCreateObject (#281) */
ULONG CDECL os2_WinCreateObject(const char *pszClassName, const char *pszTitle,
                                const char *pszSetupString, const char *pszLocation,
                                ULONG ulFlags) {
    printf("[PMWP] WinCreateObject Class='%s' Title='%s' Loc='%s' Setup='%s' Flags=0x%08X\n",
           pszClassName ? pszClassName : "",
           pszTitle ? pszTitle : "",
           pszLocation ? pszLocation : "",
           pszSetupString ? pszSetupString : "",
           ulFlags);
    fflush(stdout);

    WPS_OBJECT_ENTRY *slot = NULL;
    for (int i = 0; i < MAX_WPS_OBJECTS; i++) {
        if (!g_wps_objects[i].in_use) {
            slot = &g_wps_objects[i];
            break;
        }
    }
    if (!slot) return 0;

    memset(slot, 0, sizeof(*slot));
    slot->in_use = TRUE;
    slot->hobj   = g_next_hobj++;

    if (pszClassName) lstrcpynA(slot->cls_name, pszClassName, sizeof(slot->cls_name));
    if (pszTitle)     lstrcpynA(slot->title, pszTitle, sizeof(slot->title));
    if (pszLocation)  lstrcpynA(slot->location, pszLocation, sizeof(slot->location));

    parse_wps_setup_string(slot, pszSetupString);
    sync_wps_object_to_desktop(slot);

    return slot->hobj;
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32SetObjectData(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetObjectData(args[0], (const char *)(uintptr_t)args[1]);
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

/* =========================================================================
 * SUBSYSTEM BOOTSTRAP
 * ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
        PFN_wineos2_register_syscall32 pfnRegister32;

        DisableThreadLibraryCalls(hinstDLL);

        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("PMWP", 250, "WINSETOBJECTDATA", os2_Win32SetObjectData);
        pfnRegister32("PMWP", 281, "WINCREATEOBJECT",  os2_Win32CreateObject);

        printf("[PmWp] Autonomous 32-bit PMWP registration completed.\n");
        fflush(stdout);
}
return TRUE;
}