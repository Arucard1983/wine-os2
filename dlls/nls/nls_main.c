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

#pragma pack(push, 1)
typedef struct _NLS_COUNTRYCODE {
    ULONG country;
    ULONG codepage;
} NLS_COUNTRYCODE, *PNLS_COUNTRYCODE;

typedef struct _NLS_COUNTRYINFO {
    ULONG  country;
    ULONG  codepage;
    ULONG  fsDateFmt;
    CHAR   szCurrency[5];
    CHAR   szThousandsSeparator[2];
    CHAR   szDecimal[2];
    CHAR   szDateSeparator[2];
    CHAR   szTimeSeparator[2];
    UCHAR  fsCurrencyFmt;
    UCHAR  cDecimalPlace;
    UCHAR  fsTimeFmt;
    USHORT abReserved1[2];
    CHAR   szDataSeparator[2];
    USHORT abReserved2[5];
} NLS_COUNTRYINFO, *PNLS_COUNTRYINFO;
#pragma pack(pop)

/* =========================================================================
 * 32-BIT NATIVE CORES (4 Master OS/2 NLS Functions)
 * ========================================================================= */

/* #5: DosQueryCollate */
APIRET CDECL os2_DosQueryCollate(ULONG cbBuf, PVOID pCountryCode, PBYTE pBuf, PULONG pActualLen) {
    if (!pBuf || cbBuf < 2) return 87; /* ERROR_INVALID_PARAMETER */

        ULONG total_needed = 258;
    if (pActualLen) *pActualLen = total_needed;

    *(uint16_t*)pBuf = 256;

    for (ULONG i = 0; i < 256 && (i + 2) < cbBuf; i++) {
        pBuf[i + 2] = (BYTE)i;
    }

    return NO_ERROR;
}

/* #6: DosQueryDBCSEnv */
APIRET CDECL os2_DosQueryDBCSEnv(ULONG cbBuf, PVOID pCountryCode, PBYTE pBuf) {
    if (!pBuf || cbBuf < 2) return 87; /* ERROR_INVALID_PARAMETER */

        /* Double null terminator = Single-Byte Character Set (SBCS) */
        memset(pBuf, 0, cbBuf >= 12 ? 12 : cbBuf);
    return NO_ERROR;
}

/* #7: DosMapCase */
APIRET CDECL os2_DosMapCase(ULONG cbLen, PVOID pCountryCode, PCHAR pchString) {
    if (!pchString) return 87; /* ERROR_INVALID_PARAMETER */

        if (cbLen > 0) {
            CharUpperBuffA(pchString, (DWORD)cbLen);
        }
        return NO_ERROR;
}

/* #8: DosQueryCtryInfo */
APIRET CDECL os2_DosQueryCtryInfo(ULONG cbBuf, PVOID pCountryCode, PVOID pCountryInfo, PULONG pcbActual) {
    PNLS_COUNTRYCODE pcc = (PNLS_COUNTRYCODE)pCountryCode;
    NLS_COUNTRYINFO info;

    if (!pCountryInfo || !pcbActual) return 87; /* ERROR_INVALID_PARAMETER */

        memset(&info, 0, sizeof(info));
    info.country  = (pcc && pcc->country != 0)  ? pcc->country  : 351; /* Portugal (351) */
    info.codepage = (pcc && pcc->codepage != 0) ? pcc->codepage : 850; /* CP 850 */
    info.fsDateFmt = 1; /* DD/MM/YYYY */
    strcpy(info.szCurrency, "EUR");
    strcpy(info.szThousandsSeparator, ".");
    strcpy(info.szDecimal, ",");
    strcpy(info.szDateSeparator, "/");
    strcpy(info.szTimeSeparator, ":");
    info.cDecimalPlace = 2;
    info.fsTimeFmt = 1; /* 24-hour */
    strcpy(info.szDataSeparator, ";");

    ULONG to_copy = (cbBuf < sizeof(NLS_COUNTRYINFO)) ? cbBuf : sizeof(NLS_COUNTRYINFO);
    memcpy(pCountryInfo, &info, to_copy);
    *pcbActual = to_copy;
    return NO_ERROR;
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - 4 Thunks)
 * ========================================================================= */

/* #1: Dos16CaseMap(USHORT cbLen, PCOUNTRYCODE pcc, PCHAR pchStr) -> 10 bytes */
uint16_t os2_Dos16CaseMap(CPU286_Context* ctx) {
    uint16_t cbLen    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t ctry_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t ctry_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t str_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t str_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry = mode16to32(ctry_sel, ctry_off);
    char* host_str  = (char*)mode16to32(str_sel, str_off);
    if (!host_str) return 87;

    return (uint16_t)os2_DosMapCase((ULONG)cbLen, host_ctry, host_str);
}

/* #2: Dos16GetCollate(USHORT cbBuf, PCOUNTRYCODE pcc, PBYTE pBuf, PUSHORT pcbActual) -> 14 bytes */
uint16_t os2_Dos16GetCollate(CPU286_Context* ctx) {
    uint16_t cbBuf    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t ctry_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t ctry_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t buf_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t buf_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t len_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t len_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry    = mode16to32(ctry_sel, ctry_off);
    BYTE* host_buf     = (BYTE*)mode16to32(buf_sel, buf_off);
    uint16_t* host_len = (uint16_t*)mode16to32(len_sel, len_off);

    if (!host_buf || !host_len) return 87;

    ULONG actual32 = 0;
    APIRET rc = os2_DosQueryCollate((ULONG)cbBuf, host_ctry, host_buf, &actual32);
    if (rc == NO_ERROR) {
        *host_len = (uint16_t)actual32;
    }
    return (uint16_t)rc;
}

/* #3: Dos16GetCtryInfo(USHORT cbBuf, PCOUNTRYCODE pcc, PCOUNTRYINFO pci, PUSHORT pcbActual) -> 14 bytes */
uint16_t os2_Dos16GetCtryInfo(CPU286_Context* ctx) {
    uint16_t cbBuf    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t ctry_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t ctry_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t info_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t info_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t act_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t act_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry       = mode16to32(ctry_sel, ctry_off);
    void* host_ci         = mode16to32(info_sel, info_off);
    uint16_t* host_actual = (uint16_t*)mode16to32(act_sel, act_off);

    if (!host_ci || !host_actual) return 87;

    ULONG actual32 = 0;
    APIRET rc = os2_DosQueryCtryInfo((ULONG)cbBuf, host_ctry, host_ci, &actual32);
    if (rc == NO_ERROR) {
        *host_actual = (uint16_t)actual32;
    }
    return (uint16_t)rc;
}

/* #4: Dos16GetDBCSEv(USHORT cbBuf, PCOUNTRYCODE pcc, PBYTE pBuf) -> 10 bytes */
uint16_t os2_Dos16GetDBCSEv(CPU286_Context* ctx) {
    uint16_t cbBuf    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t ctry_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t ctry_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t buf_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_ctry = mode16to32(ctry_sel, ctry_off);
    BYTE* host_buf  = (BYTE*)mode16to32(buf_sel, buf_off);

    if (!host_buf) return 87;

    return (uint16_t)os2_DosQueryDBCSEnv((ULONG)cbBuf, host_ctry, host_buf);
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Marshalling - 4 Thunks)
 * ========================================================================= */

uint32_t os2_Dos32QueryCollate(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCollate(args[0], (PVOID)(uintptr_t)args[1], (PBYTE)(uintptr_t)args[2], (PULONG)(uintptr_t)args[3]);
}

uint32_t os2_Dos32QueryDBCSEnv(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryDBCSEnv(args[0], (PVOID)(uintptr_t)args[1], (PBYTE)(uintptr_t)args[2]);
}

uint32_t os2_Dos32MapCase(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosMapCase(args[0], (PVOID)(uintptr_t)args[1], (PCHAR)(uintptr_t)args[2]);
}

uint32_t os2_Dos32QueryCtryInfo(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCtryInfo(args[0], (PVOID)(uintptr_t)args[1], (PVOID)(uintptr_t)args[2], (PULONG)(uintptr_t)args[3]);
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

        /* 16-bit NE Callgates (Complete NLS 16-bit set) */
        pfnRegister("NLS", 1, "DOSCASEMAP",     10, os2_Dos16CaseMap);
        pfnRegister("NLS", 2, "DOSGETCOLLATE",  14, os2_Dos16GetCollate);
        pfnRegister("NLS", 3, "DOSGETCTRYINFO", 14, os2_Dos16GetCtryInfo);
        pfnRegister("NLS", 4, "DOSGETDBCSEV",   10, os2_Dos16GetDBCSEv);
        /* 32-bit LX Syscalls (Complete NLS 32-bit set) */
        pfnRegister32("NLS", 5, "DOSQUERYCOLLATE", os2_Dos32QueryCollate);
        pfnRegister32("NLS", 6, "DOSQUERYDBCSENV", os2_Dos32QueryDBCSEnv);
        pfnRegister32("NLS", 7, "DOSMAPCASE",      os2_Dos32MapCase);
        pfnRegister32("NLS", 8, "DOSQUERYCTRYINFO",os2_Dos32QueryCtryInfo);
        printf("[NLS] Complete 16/32-bit National Language Support subsystem initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
