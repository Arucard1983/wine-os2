/*
 *  nls_main.c - OS/2 16/32-bit National Language Support Simulation
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE 
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

OS2_LDT_ENTRY* virtual_ldt = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem - Native NLS Logic)
 * ========================================================================= */

APIRET CDECL os2_DosQueryCollate(ULONG cbBuf, PVOID pCountryCode, PBYTE pBuf, PULONG pActualLen) {
    if (!pBuf || cbBuf < 2) return 87; /* ERROR_INVALID_PARAMETER */

    /* OS/2 a table with 2 bytes for size, thehna 256 bytes table */
    ULONG total_needed = 258;
    if (pActualLen) *pActualLen = total_needed;

    /* Fill the table with head sized (256 bytes = 0x0100) */
    if (cbBuf >= 2) {
        *(uint16_t*)pBuf = 256;
    }

    /* Fill the sequence with ASCII 1:1 */
    for (ULONG i = 0; i < 256 && (i + 2) < cbBuf; i++) {
        pBuf[i + 2] = (BYTE)i;
    }

    return NO_ERROR;
}

APIRET CDECL os2_DosQueryDBCSEnv(ULONG cbBuf, PVOID pCountryCode, PBYTE pBuf) {
    if (!pBuf || cbBuf < 2) return 87;

    /* Two null bytes means the end of DBCS (Single-Byte environment) */
    memset(pBuf, 0, cbBuf >= 12 ? 12 : cbBuf);
    return NO_ERROR;
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem)
 * ========================================================================= */

uint16_t os2_Dos16GetCollate(CPU286_Context* ctx) {
    uint16_t cbBuf      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t ctry_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t ctry_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t buf_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t buf_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t len_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t len_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry     = mode16to32(ctry_sel, ctry_off);
    BYTE* host_buf      = (BYTE*)mode16to32(buf_sel, buf_off);
    uint16_t* host_len  = (uint16_t*)mode16to32(len_sel, len_off);

    if (!host_buf || !host_len) return 87;

    ULONG actual32 = 0;
    APIRET rc = os2_DosQueryCollate((ULONG)cbBuf, host_ctry, host_buf, &actual32);
    
    if (rc == NO_ERROR) {
        *host_len = (uint16_t)actual32;
    }
    return (uint16_t)rc;
}

uint16_t os2_Dos16GetDBCSEv(CPU286_Context* ctx) {
    uint16_t cbBuf     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t ctry_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t ctry_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry = mode16to32(ctry_sel, ctry_off);
    BYTE* host_buf  = (BYTE*)mode16to32(buf_sel, buf_off);

    if (!host_buf) return 87;

    APIRET rc = os2_DosQueryDBCSEnv((ULONG)cbBuf, host_ctry, host_buf);
    return (uint16_t)rc;
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Marshalling)
 * ========================================================================= */

uint32_t os2_Dos32QueryCollate(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCollate(args[0], (PVOID)(uintptr_t)args[1], (PBYTE)(uintptr_t)args[2], (PULONG)(uintptr_t)args[3]);
}

uint32_t os2_Dos32QueryDBCSEnv(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryDBCSEnv(args[0], (PVOID)(uintptr_t)args[1], (PBYTE)(uintptr_t)args[2]);
}

/* =========================================================================
 * SUBSYSTEM INITIALIZATION
 * ========================================================================= */
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_register_callgate pfnRegister;
        PFN_wineos2_get_ldt_ptr pfnGetLdt;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
        PFN_wineos2_register_syscall32 pfnRegister32;

        DisableThreadLibraryCalls(hinstDLL);
        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        pfnGetLdt = (PFN_wineos2_get_ldt_ptr)GetProcAddress(hCore, "wineos2_get_ldt_ptr");
        if (pfnGetLdt) virtual_ldt = (OS2_LDT_ENTRY*)pfnGetLdt();

        pfnRegister = (PFN_wineos2_register_callgate)GetProcAddress(hCore, "wineos2_register_callgate");
        if (!pfnRegister) return FALSE;

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        /* 16-bit NE Callgates */
        pfnRegister("NLS", 2, "DOSGETCOLLATE", 14, os2_Dos16GetCollate);
        pfnRegister("NLS", 4, "DOSGETDBCSEV",  10, os2_Dos16GetDBCSEv);

        /* 32-bit LX Syscalls (Official OS/2 NLS Ordinals: #5 DosQueryCollate, #6 DosQueryDBCSEnv) */
        pfnRegister32("NLS", 5, "DOSQUERYCOLLATE", os2_Dos32QueryCollate);
        pfnRegister32("NLS", 6, "DOSQUERYDBCSENV", os2_Dos32QueryDBCSEnv);

        printf("[NLS] Dynamic 16/32-bit tables allocated successfully!\n");
        fflush(stdout);
    }
    return TRUE;
}
