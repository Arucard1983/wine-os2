/*
 *  pmwp_main.c - OS/2 32-bit Workplace Shell (WPS) Subsystem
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

/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

/* WinSetObjectData (#250) */
BOOL32 CDECL os2_WinSetObjectData(ULONG object, const char *pszSetupString) {
    printf("[PMWP] WinSetObjectData hObj=0x%08X Setup='%s'\n",
           object, pszSetupString ? pszSetupString : "");
    fflush(stdout);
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
    return 0x00003001U; /* Dummy valid HOBJECT */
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
