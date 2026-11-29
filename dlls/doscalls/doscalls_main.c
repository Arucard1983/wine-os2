/*
 *  dos_main.c - OS/2 16/32-bit API Bridging routed through NTDLL
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include <stdio.h>
#include <stdlib.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

OS2_LDT_ENTRY* virtual_ldt = NULL;
OS2_IDT_ENTRY* virtual_idt = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_idt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t(CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* =========================================================================
 * EXTERNAL LINKS TO DOMAIN LOGIC MODULES (32-BIT LX)
 * ========================================================================= */
extern APIRET CDECL os2_DosOpen(const char* pszFileName, PULONG phFile, PULONG pulAction,
                                ULONG cbFile, ULONG ulAttribute, ULONG fsOpenFlags,
                                ULONG fsOpenMode, PVOID pEABuf);
extern APIRET CDECL os2_DosClose(ULONG hFile);
extern APIRET CDECL os2_DosDelete(const char* pszFileName, ULONG ulReserved);
extern APIRET CDECL os2_DosFindFirst(const char* pszFileSpec, PULONG phDir, ULONG ulAttribute,
                                     PVOID pFindBuf, ULONG cbFindBuf, PULONG pcFindCount, ULONG ulInfoLevel);
extern APIRET CDECL os2_DosFindNext(ULONG hDir, PVOID pFindBuf, ULONG cbFindBuf, PULONG pcFindCount);
extern APIRET CDECL os2_DosSetFilePtr(ULONG hFile, LONG ib, ULONG method, PULONG ibActual);
extern APIRET CDECL os2_DosSetFileSize(ULONG hFile, ULONG cbSize);
extern APIRET CDECL os2_DosQueryFileInfo(ULONG hFile, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf);
extern APIRET CDECL os2_DosQueryFileMode(const char* pszFileName, PULONG pulAttribute, ULONG ulReserved);
extern APIRET CDECL os2_DosSetFileMode(const char* pszFileName, ULONG ulAttribute, ULONG ulReserved);
extern APIRET CDECL os2_DosSetFileInfo(ULONG hFile, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf);
extern APIRET CDECL os2_DosQueryHType(ULONG hFile, PULONG pulHandleType, PULONG pulFlagWord);

extern APIRET CDECL os2_DosAllocMem(PVOID *ppBaseAddress, ULONG cbSize, ULONG ulFlags);
extern APIRET CDECL os2_DosSearchPath(ULONG flags, const char* pszPathRef, const char* pszFilename, PBYTE pBuf, ULONG cbBuf);
extern APIRET CDECL os2_DosQuerySysInfo(ULONG iStart, ULONG iLast, PVOID pData, ULONG cbData);
extern APIRET CDECL os2_DosSetVec(ULONG vecNum, PVOID pHandler, PVOID pPrevHandler);
extern APIRET CDECL os2_DosGetMachineMode(PBYTE pMode);

/* =========================================================================
 * EXTERNAL LINKS TO 16-BIT EMULATED HANDLERS (NE Subsystem)
 * ========================================================================= */
extern uint16_t os2_Dos16Allocseg(CPU286_Context* ctx);
extern uint16_t os2_Dos16ReAllocseg(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetMachineMode(CPU286_Context* ctx);
extern uint16_t os2_Dos16SetVec(CPU286_Context* ctx);
extern uint16_t os2_Dos16ExecPgm(CPU286_Context* ctx);
extern uint16_t os2_Dos16SearchPath(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetVersion(CPU286_Context* ctx);
extern uint16_t os2_Dos16ChgFilePtr(CPU286_Context* ctx);
extern uint16_t os2_Dos16Close(CPU286_Context* ctx);
extern uint16_t os2_Dos16Delete(CPU286_Context* ctx);
extern uint16_t os2_Dos16FindFirst(CPU286_Context* ctx);
extern uint16_t os2_Dos16FindNext(CPU286_Context* ctx);
extern uint16_t os2_Dos16NewSize(CPU286_Context* ctx);
extern uint16_t os2_Dos16Open(CPU286_Context* ctx);
extern uint16_t os2_Dos16QFHandState(CPU286_Context* ctx);
extern uint16_t os2_Dos16QFileMode(CPU286_Context* ctx);
extern uint16_t os2_Dos16QHandType(CPU286_Context* ctx);
extern uint16_t os2_Dos16SetFileInfo(CPU286_Context* ctx);
extern uint16_t os2_Dos16SetFileMode(CPU286_Context* ctx);
extern uint16_t os2_Dos16CreateThread(CPU286_Context* ctx);
extern uint16_t os2_Dos16SuspendThread(CPU286_Context* ctx);
extern uint16_t os2_Dos16ResumeThread(CPU286_Context* ctx);
extern uint16_t os2_Dos16Sleep(CPU286_Context* ctx);

/* =========================================================================
 * EXTERNAL LINKS TO 32-BIT EMULATED HANDLERS (LX Subsystem)
 * ========================================================================= */
extern uint32_t os2_Dos32Open(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Close(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Delete(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FindFirst(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FindNext(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetFilePtr(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetFileSize(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryFileInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryFileMode(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetFileMode(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetFileInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryHType(CPU386_STATE *cpu);

extern uint32_t os2_Dos32AllocMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FreeMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ExecPgm(CPU386_STATE *cpu);

extern uint32_t os2_Dos32GetVersion(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GetMachineMode(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QuerySysInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SearchPath(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetVec(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GetInfoBlocks(CPU386_STATE *cpu);

extern uint32_t os2_Dos32CreateThread(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SuspendThread(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ResumeThread(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Sleep(CPU386_STATE *cpu);
extern uint32_t os2_Dos32KillThread(CPU386_STATE *cpu);


/* Helper to map standard OS/2 console handles to NT native handles */
static inline HANDLE map_os2_handle_to_nt(ULONG hFile) {
    if (hFile == 1) return GetStdHandle(STD_OUTPUT_HANDLE);
    if (hFile == 2) return GetStdHandle(STD_ERROR_HANDLE);
    if (hFile == 0) return GetStdHandle(STD_INPUT_HANDLE);
    return (HANDLE)(uintptr_t)hFile;
}

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem - Routes directly to NTDLL / Domain Cores)
 * ========================================================================= */

APIRET CDECL os2_DosWrite(ULONG hFile, PVOID pBuffer, ULONG cbWrite, PULONG pBytesWritten) {
    IO_STATUS_BLOCK io_status;
    NTSTATUS status;
    HANDLE nt_handle = map_os2_handle_to_nt(hFile);

    if (cbWrite == 0) {
        if (pBytesWritten) *pBytesWritten = 0;
        return NO_ERROR;
    }

    /* Perform a native synchronous NT write call operation (Inherited from winternl.h) */
    status = NtWriteFile(nt_handle, NULL, NULL, NULL, &io_status, pBuffer, cbWrite, NULL, NULL);

    /* Safely check for pending synchronous behavior operations */
    if (status == STATUS_PENDING) {
        NtWaitForSingleObject(nt_handle, FALSE, NULL);
        status = io_status.Status;
    }

    if (status == STATUS_SUCCESS) {
        if (pBytesWritten) *pBytesWritten = (ULONG)io_status.Information;
        return NO_ERROR;
    }
    return 5; /* ERROR_ACCESS_DENIED */
}

APIRET CDECL os2_DosRead(ULONG hFile, PVOID pBuffer, ULONG cbRead, PULONG pBytesRead) {
    IO_STATUS_BLOCK io_status;
    NTSTATUS status;
    HANDLE nt_handle = map_os2_handle_to_nt(hFile);

    /* Perform a native synchronous NT read call operation (Inherited from winternl.h) */
    status = NtReadFile(nt_handle, NULL, NULL, NULL, &io_status, pBuffer, cbRead, NULL, NULL);

    if (status == STATUS_SUCCESS) {
        if (pBytesRead) *pBytesRead = (ULONG)io_status.Information;
        return NO_ERROR;
    }
    return 232; /* ERROR_PIPE_NOT_CONNECTED */
}

APIRET CDECL os2_DosExit(ULONG action, ULONG result) {
    if (action == EXIT_THREAD) {
        printf("[DOSCALLS] DosExit (EXIT_THREAD) -> Terminating current thread.\n");
        fflush(stdout);
        RtlExitUserThread((NTSTATUS)result);
    }
    printf("[DOSCALLS] DosExit (EXIT_PROCESS) -> Terminating process.\n");
    fflush(stdout);
    NtTerminateProcess(GetCurrentProcess(), (NTSTATUS)result);
    return NO_ERROR;
}


/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - Stack Preservation & Alignment Fix)
 * ========================================================================= */

uint16_t os2_Dos16Exit(CPU286_Context* ctx) {
    uint16_t action_flags = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t result_code  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    os2_DosExit((ULONG)action_flags, (ULONG)result_code);
    return 0;
}

uint16_t os2_Dos16Write(CPU286_Context* ctx) {
    ULONG bytes_written = 0;

    uint16_t hFile      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t pBuf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t pBuf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cbWrite    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pAct_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pAct_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    char* host_buffer     = (char*)mode16to32(pBuf_sel, pBuf_off);
    uint16_t* host_actual = (uint16_t*)mode16to32(pAct_sel, pAct_off);
    APIRET rc;

    if (!host_buffer || !host_actual) return 87;

    rc = os2_DosWrite((ULONG)hFile, host_buffer, (ULONG)cbWrite, &bytes_written);
    *host_actual = (uint16_t)bytes_written;
    return (uint16_t)rc;
}

uint16_t os2_Dos16Read(CPU286_Context* ctx) {
    ULONG bytes_read = 0;

    uint16_t hFile      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t pBuf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t pBuf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cbRead     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pRead_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pRead_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint8_t* host_buffer = (uint8_t*)mode16to32(pBuf_sel, pBuf_off);
    uint16_t* host_read  = (uint16_t*)mode16to32(pRead_sel, pRead_off);
    APIRET rc;

    if (!host_buffer || !host_read) return 87;

    rc = os2_DosRead((ULONG)hFile, host_buffer, (ULONG)cbRead, &bytes_read);
    *host_read = (uint16_t)bytes_read;
    return (uint16_t)rc;
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem - Stack Preservation & Alignment Fix)
 * ========================================================================= */

uint32_t os2_Dos32Write(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosWrite(args[0], (PVOID)(uintptr_t)args[1], args[2], (PULONG)(uintptr_t)args[3]);
}

uint32_t os2_Dos32Read(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosRead(args[0], (PVOID)(uintptr_t)args[1], args[2], (PULONG)(uintptr_t)args[3]);
}

uint32_t os2_Dos32Exit(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    cpu386_request_exit(cpu, args[0], args[1]);
    return NO_ERROR;
}

/* =========================================================================
 * SUBSYSTEM INITIALIZATION - AUTONOMOUS BOOTSTRAP PIPELINE
 * ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_register_callgate pfnRegister;
        PFN_wineos2_register_syscall32 pfnRegister32;
        PFN_wineos2_get_ldt_ptr pfnGetLdt;
        PFN_wineos2_get_idt_ptr pfnGetIdt;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;

        DisableThreadLibraryCalls(hinstDLL);

        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        pfnGetLdt = (PFN_wineos2_get_ldt_ptr)GetProcAddress(hCore, "wineos2_get_ldt_ptr");
        if (pfnGetLdt) virtual_ldt = (OS2_LDT_ENTRY*)pfnGetLdt();

        pfnGetIdt = (PFN_wineos2_get_idt_ptr)GetProcAddress(hCore, "wineos2_get_idt_ptr");
        if (pfnGetIdt) virtual_idt = (OS2_IDT_ENTRY*)pfnGetIdt();

        pfnRegister = (PFN_wineos2_register_callgate)GetProcAddress(hCore, "wineos2_register_callgate");
        if (!pfnRegister) return FALSE;

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        /* Ordinal & Name execution callback registration table for DOSCALLS 16-bits */
        pfnRegister("DOSCALLS", 5,   "DOSEXIT",           4,  os2_Dos16Exit);
        pfnRegister("DOSCALLS", 34,  "DOSALLOCSEG",       8,  os2_Dos16Allocseg);
        pfnRegister("DOSCALLS", 38,  "DOSREALLOCSEG",     4,  os2_Dos16ReAllocseg);
        pfnRegister("DOSCALLS", 49,  "DOSGETMACHINEMODE", 4,  os2_Dos16GetMachineMode);
        pfnRegister("DOSCALLS", 58,  "DOSCHGFILEPTR",     12, os2_Dos16ChgFilePtr);
        pfnRegister("DOSCALLS", 59,  "DOSCLOSE",          2,  os2_Dos16Close);
        pfnRegister("DOSCALLS", 60,  "DOSDELETE",         6,  os2_Dos16Delete);
        pfnRegister("DOSCALLS", 64,  "DOSFINDFIRST",      20, os2_Dos16FindFirst);
        pfnRegister("DOSCALLS", 65,  "DOSFINDNEXT",       12, os2_Dos16FindNext);
        pfnRegister("DOSCALLS", 68,  "DOSNEWSIZE",        6,  os2_Dos16NewSize);
        pfnRegister("DOSCALLS", 70,  "DOSOPEN",           24, os2_Dos16Open);
        pfnRegister("DOSCALLS", 74,  "DOSQFHANDSTATE",    6,  os2_Dos16QFHandState);
        pfnRegister("DOSCALLS", 75,  "DOSQFILEMODE",      6,  os2_Dos16QFileMode);
        pfnRegister("DOSCALLS", 77,  "DOSQHANDTYPE",      10, os2_Dos16QHandType);
        pfnRegister("DOSCALLS", 83,  "DOSSETFILEINFO",    10, os2_Dos16SetFileInfo);
        pfnRegister("DOSCALLS", 84,  "DOSSETFILEMODE",    8,  os2_Dos16SetFileMode);
        pfnRegister("DOSCALLS", 89,  "DOSSETVEC",         10, os2_Dos16SetVec);
        pfnRegister("DOSCALLS", 92,  "DOSGETVERSION",     4,  os2_Dos16GetVersion);
        pfnRegister("DOSCALLS", 137, "DOSREAD",           12, os2_Dos16Read);
        pfnRegister("DOSCALLS", 138, "DOSWRITE",          12, os2_Dos16Write);
        pfnRegister("DOSCALLS", 144, "DOSEXECPGM",        20, os2_Dos16ExecPgm);
        pfnRegister("DOSCALLS", 145, "DOSCREATETHREAD",   12, os2_Dos16CreateThread);
        pfnRegister("DOSCALLS", 151, "DOSSEARCHPATH",     16, os2_Dos16SearchPath);

        /* Ordinal & Name execution callback registration table for DOSCALLS 32-bits */
        pfnRegister32("DOSCALLS", 49,  "DOSGETMACHINEMODE", os2_Dos32GetMachineMode);
        pfnRegister32("DOSCALLS", 75,  "DOSQUERYFILEMODE",  os2_Dos32QueryFileMode);
        pfnRegister32("DOSCALLS", 84,  "DOSSETFILEMODE",    os2_Dos32SetFileMode);
        pfnRegister32("DOSCALLS", 89,  "DOSSETVEC",         os2_Dos32SetVec);
        pfnRegister32("DOSCALLS", 92,  "DOSGETVERSION",     os2_Dos32GetVersion);
        pfnRegister32("DOSCALLS", 111, "DOSKILLTHREAD",     os2_Dos32KillThread);
        pfnRegister32("DOSCALLS", 218, "DOSSETFILEINFO",    os2_Dos32SetFileInfo);
        pfnRegister32("DOSCALLS", 224, "DOSQUERYHTYPE",     os2_Dos32QueryHType);
        pfnRegister32("DOSCALLS", 228, "DOSSEARCHPATH",     os2_Dos32SearchPath);
        pfnRegister32("DOSCALLS", 229, "DOSSLEEP",          os2_Dos32Sleep);
        pfnRegister32("DOSCALLS", 234, "DOSEXIT",           os2_Dos32Exit);
        pfnRegister32("DOSCALLS", 237, "DOSRESUMETHREAD",   os2_Dos32ResumeThread);
        pfnRegister32("DOSCALLS", 238, "DOSSUSPENDTHREAD",  os2_Dos32SuspendThread);
        pfnRegister32("DOSCALLS", 256, "DOSSETFILEPTR",     os2_Dos32SetFilePtr);
        pfnRegister32("DOSCALLS", 257, "DOSCLOSE",          os2_Dos32Close);
        pfnRegister32("DOSCALLS", 259, "DOSDELETE",         os2_Dos32Delete);
        pfnRegister32("DOSCALLS", 264, "DOSFINDFIRST",      os2_Dos32FindFirst);
        pfnRegister32("DOSCALLS", 265, "DOSFINDNEXT",       os2_Dos32FindNext);
        pfnRegister32("DOSCALLS", 272, "DOSSETFILESIZE",    os2_Dos32SetFileSize);
        pfnRegister32("DOSCALLS", 273, "DOSOPEN",           os2_Dos32Open);
        pfnRegister32("DOSCALLS", 279, "DOSQUERYFILEINFO",  os2_Dos32QueryFileInfo);
        pfnRegister32("DOSCALLS", 281, "DOSREAD",           os2_Dos32Read);
        pfnRegister32("DOSCALLS", 282, "DOSWRITE",          os2_Dos32Write);
        pfnRegister32("DOSCALLS", 283, "DOSEXECPGM",        os2_Dos32ExecPgm);
        pfnRegister32("DOSCALLS", 299, "DOSALLOCMEM",       os2_Dos32AllocMem);
        pfnRegister32("DOSCALLS", 304, "DOSFREEMEM",        os2_Dos32FreeMem);
        pfnRegister32("DOSCALLS", 311, "DOSCREATETHREAD",   os2_Dos32CreateThread);
        pfnRegister32("DOSCALLS", 312, "DOSGETINFOBLOCKS",  os2_Dos32GetInfoBlocks);
        pfnRegister32("DOSCALLS", 348, "DOSQUERYSYSINFO",   os2_Dos32QuerySysInfo);


        printf("[Doscalls] Autonomous 16/32-bit Core Engine registration completed via NTDLL pipeline.\n");
        fflush(stdout);
    }
    return TRUE;
}
