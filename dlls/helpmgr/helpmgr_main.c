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

/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

/* Win32CreateHelpInstance (#51) */
ULONG CDECL os2_WinCreateHelpInstance(ULONG hab, PVOID phinitHMInitStructure) {
    (void)hab;
    (void)phinitHMInitStructure;
    printf("[HELPMGR] WinCreateHelpInstance -> Returning dummy instance 0x00001001\n");
    fflush(stdout);
    return 0x00001001U; /* Non-NULL dummy HWND to prevent fatal Help Error dialogs */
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
