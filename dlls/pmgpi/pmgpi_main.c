/*
 *  pmgpi_main.c - OS/2 32-bit PMGPI Subsystem Bootstrap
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

extern uint32_t CDECL os2_Gpi32DeleteBitmap(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32LoadBitmap(CPU386_STATE *cpu);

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

        pfnRegister32("PMGPI", 377, "GPIDELETEBITMAP", os2_Gpi32DeleteBitmap);
        pfnRegister32("PMGPI", 399, "GPILOADBITMAP",   os2_Gpi32LoadBitmap);

        printf("[PmGpi] Autonomous 32-bit PMGPI registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}

