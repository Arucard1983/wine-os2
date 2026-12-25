/*
 *  helpmgr_main.c - OS/2 32-bit IPF Help Manager Subsystem
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

#pragma pack(push, 1)
typedef struct _OS2_HELPINIT {
    ULONG   cb;
    ULONG   ulReturnCode;
    PSZ     pszTutorialName;
    PVOID   phtHelpTable;
    ULONG   hmodHelpTableModule;
    ULONG   hmodAccelActionBarModule;
    ULONG   idAccelTable;
    ULONG   idActionBar;
    PSZ     pszHelpWindowTitle;
    ULONG   fShowPanelId;
    PSZ     pszHelpLibraryName;
} OS2_HELPINIT, *POS2_HELPINIT;
#pragma pack(pop)

static char g_help_library[MAX_PATH] = {0};

__declspec(dllexport) void CDECL helpmgr_launch_viewer(ULONG panel_id) {
    (void)panel_id;
    char resolved_hlp[MAX_PATH] = {0};
    char cmd[MAX_PATH * 2];

    if (g_help_library[0]) {
        if (SearchPathA(".;C:\\OS2\\HELP;C:\\OS2\\BOOK", g_help_library, NULL, MAX_PATH, resolved_hlp, NULL) == 0) {
            lstrcpynA(resolved_hlp, g_help_library, sizeof(resolved_hlp));
        }
        snprintf(cmd, sizeof(cmd), "os2view.exe \"%s\"", resolved_hlp);
    } else {
        lstrcpynA(cmd, "os2view.exe", sizeof(cmd));
    }

    STARTUPINFOA si = { sizeof(si) };
    PROCESS_INFORMATION pi = {0};
    printf("[HELPMGR] Launching viewer: %s\n", cmd);
    fflush(stdout);

    if (CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

/* Win32CreateHelpInstance (#51) */
ULONG CDECL os2_WinCreateHelpInstance(ULONG hab, PVOID phinitHMInitStructure) {
    (void)hab;
    POS2_HELPINIT pInit = (POS2_HELPINIT)phinitHMInitStructure;
    if (pInit) {
        pInit->ulReturnCode = 0; /* Success */
        if (pInit->pszHelpLibraryName && pInit->pszHelpLibraryName[0]) {
            lstrcpynA(g_help_library, (const char *)pInit->pszHelpLibraryName, sizeof(g_help_library));
            printf("[HELPMGR] WinCreateHelpInstance -> Library='%s'\n", g_help_library);
            fflush(stdout);
        }
    }
    return 0x00001001U; /* Dummy valid HWND */
}

/* Win32DestroyHelpInstance (#52) */
BOOL32 CDECL os2_WinDestroyHelpInstance(ULONG hwndHelpInstance) {
    (void)hwndHelpInstance;
    return TRUE;
}

/* Win32QueryHelpInstance (#53) */
ULONG CDECL os2_WinQueryHelpInstance(ULONG hwndApp) {
    (void)hwndApp;
    return 0x00001001U;
}

/* Win32AssociateHelpInstance (#54) */
BOOL32 CDECL os2_WinAssociateHelpInstance(ULONG hwndHelpInstance, ULONG hwndApp) {
    (void)hwndHelpInstance;
    (void)hwndApp;
    return TRUE;
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32CreateHelpInstance(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateHelpInstance(args[0], (PVOID)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32DestroyHelpInstance(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDestroyHelpInstance(args[0]);
}

uint32_t CDECL os2_Win32QueryHelpInstance(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQueryHelpInstance(args[0]);
}

uint32_t CDECL os2_Win32AssociateHelpInstance(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinAssociateHelpInstance(args[0], args[1]);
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

        pfnRegister32("HELPMGR", 51, "WINCREATEHELPINSTANCE",    os2_Win32CreateHelpInstance);
        pfnRegister32("HELPMGR", 52, "WINDESTROYHELPINSTANCE",   os2_Win32DestroyHelpInstance);
        pfnRegister32("HELPMGR", 53, "WINQUERYHELPINSTANCE",     os2_Win32QueryHelpInstance);
        pfnRegister32("HELPMGR", 54, "WINASSOCIATEHELPINSTANCE", os2_Win32AssociateHelpInstance);

        printf("[HelpMgr] Autonomous 32-bit HELPMGR registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}
