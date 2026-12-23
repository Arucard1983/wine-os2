/*
 *  pmgre_main.c - OS/2 PMGRE Graphics Engine 32-bit Dispatchers
 *  Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* Códigos comuns de função GRE (ulFun) no OS/2 PMGRE */
#define GRE_GETDRIVERINFO       0x00004017L
#define GRE_QUERYDEVICECAPS     0x00004018L
#define GRE_GETREGIONBOX        0x00004037L
#define GRE_GETCLIPRECTS        0x00004038L
#define GRE_BITBLT              0x00004050L

/* =========================================================================
 * CORE IMPLEMENTATIONS (Gre32Entry2 .. Gre32Entry10)
 * ========================================================================= */

uint32_t CDECL os2_pmgre_Gre32Entry2(uint32_t a1, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry2(0x%08X, ulFun=0x%08X)\n", a1, ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry3(uint32_t a1, uint32_t a2, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry3(0x%08X, 0x%08X, ulFun=0x%08X)\n", a1, a2, ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry4(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry4(0x%08X, 0x%08X, 0x%08X, ulFun=0x%08X)\n", a1, a2, a3, ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry5(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry5(0x%08X, 0x%08X, 0x%08X, 0x%08X, ulFun=0x%08X)\n", a1, a2, a3, a4, ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry6(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry6(..., ulFun=0x%08X)\n", ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry7(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry7(..., ulFun=0x%08X)\n", ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry8(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry8(..., ulFun=0x%08X)\n", ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry9(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7, uint32_t a8, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry9(..., ulFun=0x%08X)\n", ulFun);
    fflush(stdout);
    return 1;
}

uint32_t CDECL os2_pmgre_Gre32Entry10(uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint32_t a7, uint32_t a8, uint32_t a9, uint32_t ulFun) {
    printf("[PMGRE] Gre32Entry10(..., ulFun=0x%08X)\n", ulFun);
    fflush(stdout);
    return 1;
}

/* =========================================================================
 * 32-BIT LX THUNKS (_System Calling Convention)
 * ========================================================================= */

uint32_t os2_Pmgre32_Gre32Entry2(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry2(args[0], args[1]);
}

uint32_t os2_Pmgre32_Gre32Entry3(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry3(args[0], args[1], args[2]);
}

uint32_t os2_Pmgre32_Gre32Entry4(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry4(args[0], args[1], args[2], args[3]);
}

uint32_t os2_Pmgre32_Gre32Entry5(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry5(args[0], args[1], args[2], args[3], args[4]);
}

uint32_t os2_Pmgre32_Gre32Entry6(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry6(args[0], args[1], args[2], args[3], args[4], args[5]);
}

uint32_t os2_Pmgre32_Gre32Entry7(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry7(args[0], args[1], args[2], args[3], args[4], args[5], args[6]);
}

uint32_t os2_Pmgre32_Gre32Entry8(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry8(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7]);
}

uint32_t os2_Pmgre32_Gre32Entry9(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry9(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8]);
}

uint32_t os2_Pmgre32_Gre32Entry10(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_pmgre_Gre32Entry10(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8], args[9]);
}

/* =========================================================================
 * DLL BOOTSTRAP
 * ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        HMODULE hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        PFN_wineos2_register_syscall32 pfnRegister32 =
            (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("PMGRE", 62, "GRE32ENTRY2",  os2_Pmgre32_Gre32Entry2);
        pfnRegister32("PMGRE", 63, "GRE32ENTRY3",  os2_Pmgre32_Gre32Entry3);
        pfnRegister32("PMGRE", 64, "GRE32ENTRY4",  os2_Pmgre32_Gre32Entry4);
        pfnRegister32("PMGRE", 65, "GRE32ENTRY5",  os2_Pmgre32_Gre32Entry5);
        pfnRegister32("PMGRE", 66, "GRE32ENTRY6",  os2_Pmgre32_Gre32Entry6);
        pfnRegister32("PMGRE", 67, "GRE32ENTRY7",  os2_Pmgre32_Gre32Entry7);
        pfnRegister32("PMGRE", 68, "GRE32ENTRY8",  os2_Pmgre32_Gre32Entry8);
        pfnRegister32("PMGRE", 69, "GRE32ENTRY9",  os2_Pmgre32_Gre32Entry9);
        pfnRegister32("PMGRE", 70, "GRE32ENTRY10", os2_Pmgre32_Gre32Entry10);

        printf("[PMGRE] OS/2 Graphics Engine Dispatchers initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
