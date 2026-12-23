#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

ULONG CDECL os2_mmioOpen(PSZ pszFileName, PVOID pmmioinfo, ULONG ulOpenFlags) {
    printf("[MMIO] mmioOpen('%s', flags=0x%08lX)\n", pszFileName ? pszFileName : "NULL", ulOpenFlags);
    fflush(stdout);
    if (!pszFileName) return 0;

    HMMIO h = mmioOpenA((LPSTR)pszFileName, NULL, MMIO_READ);
    return (ULONG)(uintptr_t)h;
}

USHORT CDECL os2_mmioClose(ULONG hmmio, USHORT usFlags) {
    if (hmmio) {
        mmioClose((HMMIO)(uintptr_t)hmmio, (UINT)usFlags);
    }
    return 0; /* MMIO_SUCCESS */
}

uint32_t os2_mmio32Open(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_mmioOpen((PSZ)(uintptr_t)args[0], (PVOID)(uintptr_t)args[1], args[2]);
}

uint32_t os2_mmio32Close(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_mmioClose(args[0], (USHORT)args[1]);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        HMODULE hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;
        PFN_wineos2_register_syscall32 pfnRegister32 =
            (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("MMIO", 27, "MMIOOPEN",  os2_mmio32Open);
        pfnRegister32("MMIO", 32, "MMIOCLOSE", os2_mmio32Close);
        printf("[MMIO] Multimedia I/O Subsystem initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
