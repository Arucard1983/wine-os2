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

extern APIRET CDECL os2_DosCreateEventSem(PCSZ pszName, PULONG phev, ULONG flAttr, BOOL32 fState);
extern APIRET CDECL os2_DosOpenEventSem(PCSZ pszName, PULONG phev);
extern APIRET CDECL os2_DosCloseEventSem(ULONG hev);
extern APIRET CDECL os2_DosResetEventSem(ULONG hev, PULONG pulPostCt);
extern APIRET CDECL os2_DosPostEventSem(ULONG hev);
extern APIRET CDECL os2_DosWaitEventSem(ULONG hev, ULONG ulTimeout);
extern APIRET CDECL os2_DosQueryEventSem(ULONG hev, PULONG pulPostCt);

extern APIRET CDECL os2_DosCreateMutexSem(PCSZ pszName, PULONG phmtx, ULONG flAttr, BOOL32 fState);
extern APIRET CDECL os2_DosOpenMutexSem(PCSZ pszName, PULONG phmtx);
extern APIRET CDECL os2_DosCloseMutexSem(ULONG hmtx);
extern APIRET CDECL os2_DosRequestMutexSem(ULONG hmtx, ULONG ulTimeout);
extern APIRET CDECL os2_DosReleaseMutexSem(ULONG hmtx);
extern APIRET CDECL os2_DosQueryMutexSem(ULONG hmtx, PULONG ppid, PULONG ptid, PULONG pulCount);

extern APIRET CDECL os2_DosCreateMuxWaitSem(PCSZ pszName, PULONG phmux, ULONG cSemRec, PVOID pSemRec, ULONG flAttr);
extern APIRET CDECL os2_DosCloseMuxWaitSem(ULONG hmux);
extern APIRET CDECL os2_DosWaitMuxWaitSem(ULONG hmux, ULONG ulTimeout, PULONG pulUser);
extern APIRET CDECL os2_DosAddMuxWaitSem(ULONG hmux, PVOID pSemRec);
extern APIRET CDECL os2_DosDeleteMuxWaitSem(ULONG hmux, ULONG hsem);

extern APIRET CDECL os2_DosQueryCurrentDisk(PULONG pdisknum, PULONG plogical);
extern APIRET CDECL os2_DosSetDefaultDisk(ULONG disknum);
extern APIRET CDECL os2_DosSetCurrentDir(const char* pszDir);
extern APIRET CDECL os2_DosQueryCurrentDir(ULONG disknum, PBYTE pBuf, PULONG pcbBuf);
extern APIRET CDECL os2_DosDevConfig(PVOID pDevInfo, ULONG item);
extern APIRET CDECL os2_DosQueryVerify(PBOOL32 pfVerify);
extern APIRET CDECL os2_DosScanEnv(PCSZ pszName, PSZ *ppszValue, POS2_PIB pib);
extern APIRET CDECL os2_DosQueryCp(ULONG cb, PULONG arCP, PULONG pcCP);
extern APIRET CDECL os2_DosQueryCtryInfo(ULONG cb, PVOID pcc, PVOID pci, PULONG pcbActual);
extern ULONG CDECL os2_DosFlatToSel(ULONG ulFlatAddr);
extern ULONG CDECL os2_DosSelToFlat(ULONG ulFlatAddr);

/* File & Directory Core Prototypes */
extern APIRET CDECL os2_DosSetPathInfo(const char* pszPathName, ULONG ulInfoLevel,
                                       PVOID pInfoBuf, ULONG cbInfoBuf, ULONG flOptions);
extern APIRET CDECL os2_DosQueryPathInfo(const char* pszPathName, ULONG ulInfoLevel,
                                         PVOID pInfoBuf, ULONG cbInfoBuf);
extern APIRET CDECL os2_DosDeleteDir(const char* pszDir);
extern APIRET CDECL os2_DosCreateDir(const char* pszDirName, PVOID peaop2);
extern APIRET CDECL os2_DosResetBuffer(ULONG hFile);
extern APIRET CDECL os2_DosCopy(const char* pszOld, const char* pszNew, ULONG option);
extern APIRET CDECL os2_DosFindClose(ULONG hDir);
extern APIRET CDECL os2_DosMove(const char* pszOld, const char* pszNew);
extern APIRET CDECL os2_DosQueryFSInfo(ULONG ulDrive, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf);

/* System, Process & Semaphore Core Prototypes */
extern APIRET CDECL os2_DosGetDateTime(PVOID pdt);
extern APIRET CDECL os2_DosQueryAppType(const char* pszName, PULONG pFlags);
extern APIRET CDECL os2_DosOpenMuxWaitSem(PCSZ pszName, PULONG phmux);
extern APIRET CDECL os2_DosQueryMuxWaitSem(ULONG hmux, PULONG pcSemRec, PSEMRECORD pSemRec, PULONG pflAttr);
extern APIRET CDECL os2_DosSetExceptionHandler(PVOID pERegRec);
extern APIRET CDECL os2_DosUnsetExceptionHandler(PVOID pERegRec);
extern APIRET CDECL os2_DosSetSignalExceptionFocus(BOOL32 flag, PULONG pulTimes);

extern APIRET CDECL os2_DosQueryModFromEIP(PULONG phMod, PULONG pObjNum, ULONG BuffLen, PCHAR pBuff, PULONG pOffset, ULONG Address);
extern APIRET CDECL os2_DosQueryModuleName(ULONG hmod, ULONG cbName, PCHAR pch);
extern APIRET CDECL os2_DosError(ULONG error);
extern APIRET CDECL os2_DosUnwindException(PVOID pHandler, PVOID TargetIP, PVOID pERepRec);
extern APIRET CDECL os2_DosQueryModuleHandle(const char* pszModname, PULONG phmod);

extern APIRET CDECL os2_DosAllocSharedMem(PVOID *ppb, PCSZ pszName, ULONG cb, ULONG flag);
extern APIRET CDECL os2_DosGetNamedSharedMem(PVOID *ppb, PCSZ pszName, ULONG flag);
extern APIRET CDECL os2_DosGetSharedMem(PVOID pb, ULONG flag);
extern APIRET CDECL os2_DosGiveSharedMem(PVOID pb, ULONG pid, ULONG flag);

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
extern uint16_t os2_Dos16SemSet(CPU286_Context* ctx);
extern uint16_t os2_Dos16SemClear(CPU286_Context* ctx);
extern uint16_t os2_Dos16SemWait(CPU286_Context* ctx);
extern uint16_t os2_Dos16SemSetWait(CPU286_Context* ctx);
extern uint16_t os2_Dos16SemRequest(CPU286_Context* ctx);
extern uint16_t os2_Dos16DevConfig(CPU286_Context* ctx);
extern uint16_t os2_Dos16ChDir(CPU286_Context* ctx);
extern uint16_t os2_Dos16QCurDisk(CPU286_Context* ctx);
extern uint16_t os2_Dos16QCurDir(CPU286_Context* ctx);
extern uint16_t os2_Dos16SelectDisk(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetCp(CPU286_Context* ctx);
extern uint16_t os2_Dos16ScanEnv(CPU286_Context* ctx);
extern uint16_t os2_Dos16FlatToSel(CPU286_Context* ctx);
extern uint16_t os2_Dos16SelToFlat(CPU286_Context* ctx);
extern uint16_t os2_Dos16SetSigHandler(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetDateTime(CPU286_Context* ctx);
extern uint16_t os2_Dos16Beep(CPU286_Context* ctx);
extern uint16_t os2_Dos16FreeSeg(CPU286_Context* ctx);
extern uint16_t os2_Dos16Move(CPU286_Context* ctx);
extern uint16_t os2_Dos16MkDir(CPU286_Context* ctx);
extern uint16_t os2_Dos16RmDir(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetEnv(CPU286_Context* ctx);
extern uint16_t os2_Dos16MemAvail(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetHugeShift(CPU286_Context* ctx);
extern uint16_t os2_Dos16GetPID(CPU286_Context* ctx);
extern uint16_t os2_Dos16BufReset(CPU286_Context* ctx);
extern uint16_t os2_Dos16FindClose(CPU286_Context* ctx);
extern uint16_t os2_Dos16QFSInfo(CPU286_Context* ctx);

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
extern uint32_t os2_Dos32QueryFSInfo(CPU386_STATE *cpu);

extern uint32_t os2_Dos32AllocMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FreeMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetMem(CPU386_STATE *cpu);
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

extern uint32_t os2_Dos32CreateEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32OpenEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32CloseEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ResetEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32PostEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32WaitEventSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryEventSem(CPU386_STATE *cpu);

extern uint32_t os2_Dos32CreateMutexSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32OpenMutexSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32CloseMutexSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32RequestMutexSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ReleaseMutexSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryMutexSem(CPU386_STATE *cpu);

extern uint32_t os2_Dos32CreateMuxWaitSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32CloseMuxWaitSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32WaitMuxWaitSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32AddMuxWaitSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32DeleteMuxWaitSem(CPU386_STATE *cpu);

extern uint32_t os2_Dos32QueryCurrentDisk(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetDefaultDisk(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetCurrentDir(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryCurrentDir(CPU386_STATE *cpu);
extern uint32_t os2_Dos32DevConfig(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryVerify(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ScanEnv(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryCp(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryCtryInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetExceptionHandler(CPU386_STATE *cpu);
extern uint32_t os2_Dos32UnsetExceptionHandler(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SetSignalExceptionFocus(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FlatToSel(CPU386_STATE *cpu);
extern uint32_t os2_Dos32SelToFlat(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Beep(CPU386_STATE *cpu);

extern uint32_t os2_Dos32SetPriority(CPU386_STATE *cpu);
extern uint32_t os2_Dos32DevIOCtl(CPU386_STATE *cpu);

extern uint32_t os2_Dos32SetPathInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryPathInfo(CPU386_STATE *cpu);
extern uint32_t os2_Dos32DeleteDir(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GetDateTime(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ResetBuffer(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Copy(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FindClose(CPU386_STATE *cpu);
extern uint32_t os2_Dos32CreateDir(CPU386_STATE *cpu);
extern uint32_t os2_Dos32Move(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryCp(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryAppType(CPU386_STATE *cpu);
extern uint32_t os2_Dos32OpenMuxWaitSem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryMuxWaitSem(CPU386_STATE *cpu);

extern uint32_t os2_Dos32LoadModule(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryProcAddr(CPU386_STATE *cpu);
extern uint32_t os2_Dos32FreeModule(CPU386_STATE *cpu);

extern uint32_t os2_Dos32ExitList(CPU386_STATE *cpu);
extern uint32_t os2_Dos32RaiseException(CPU386_STATE *cpu);

extern uint32_t os2_Dos32Error(CPU386_STATE *cpu);
extern uint32_t os2_Dos32UnwindException(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryModuleName(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryModFromEIP(CPU386_STATE *cpu);
extern uint32_t os2_Dos32QueryModuleHandle(CPU386_STATE *cpu);

extern uint32_t os2_Dos32AllocSharedMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GetNamedSharedMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GetSharedMem(CPU386_STATE *cpu);
extern uint32_t os2_Dos32GiveSharedMem(CPU386_STATE *cpu);

extern uint32_t os2_Dos32EnterCritSec(CPU386_STATE *cpu);
extern uint32_t os2_Dos32ExitCritSec(CPU386_STATE *cpu);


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

    static int err_count = 0;
    if (err_count < 10) {
        printf("[SENTINEL WRITE FAIL] hFile=%lu nt_handle=%p cbWrite=%lu status=0x%08lX\n",
               hFile, nt_handle, cbWrite, (unsigned long)status);
        fflush(stdout);
        err_count++;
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

    if (status == STATUS_END_OF_FILE) {
        if (pBytesRead) *pBytesRead = 0;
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
        pfnRegister("DOSCALLS", 14,  "DOSSETSIGHANDLER",  14, os2_Dos16SetSigHandler);
        pfnRegister("DOSCALLS", 20,  "DOSSEMSETWAIT",     8,  os2_Dos16SemSetWait);
        pfnRegister("DOSCALLS", 26,  "DOSRESUMETHREAD",   2,  os2_Dos16ResumeThread);
        pfnRegister("DOSCALLS", 27,  "DOSSUSPENDTHREAD",  2,  os2_Dos16SuspendThread);
        pfnRegister("DOSCALLS", 32,  "DOSSLEEP",          4,  os2_Dos16Sleep);
        pfnRegister("DOSCALLS", 33,  "DOSGETDATETIME",    4,  os2_Dos16GetDateTime);
        pfnRegister("DOSCALLS", 34,  "DOSALLOCSEG",       8,  os2_Dos16Allocseg);
        pfnRegister("DOSCALLS", 38,  "DOSREALLOCSEG",     4,  os2_Dos16ReAllocseg);
        pfnRegister("DOSCALLS", 39,  "DOSFREESEG",        2,  os2_Dos16FreeSeg);
        pfnRegister("DOSCALLS", 41,  "DOSGETHUGESHIFT",   4,  os2_Dos16GetHugeShift);
        pfnRegister("DOSCALLS", 49,  "DOSGETMACHINEMODE", 4,  os2_Dos16GetMachineMode);
        pfnRegister("DOSCALLS", 50,  "DOSBEEP",           4,  os2_Dos16Beep);
        pfnRegister("DOSCALLS", 52,  "DOSDEVCONFIG",      8,  os2_Dos16DevConfig);
        pfnRegister("DOSCALLS", 56,  "DOSBUFRESET",       2,  os2_Dos16BufReset);
        pfnRegister("DOSCALLS", 57,  "DOSCHDIR",          8,  os2_Dos16ChDir);
        pfnRegister("DOSCALLS", 58,  "DOSCHGFILEPTR",     12, os2_Dos16ChgFilePtr);
        pfnRegister("DOSCALLS", 59,  "DOSCLOSE",          2,  os2_Dos16Close);
        pfnRegister("DOSCALLS", 60,  "DOSDELETE",         8,  os2_Dos16Delete);
        pfnRegister("DOSCALLS", 63,  "DOSFINDCLOSE",      2,  os2_Dos16FindClose);
        pfnRegister("DOSCALLS", 64,  "DOSFINDFIRST",      24, os2_Dos16FindFirst);
        pfnRegister("DOSCALLS", 65,  "DOSFINDNEXT",       12, os2_Dos16FindNext);
        pfnRegister("DOSCALLS", 66,  "DOSMKDIR",          8,  os2_Dos16MkDir);
        pfnRegister("DOSCALLS", 67,  "DOSMOVE",           12, os2_Dos16Move);
        pfnRegister("DOSCALLS", 68,  "DOSNEWSIZE",        6,  os2_Dos16NewSize);
        pfnRegister("DOSCALLS", 70,  "DOSOPEN",           24, os2_Dos16Open);
        pfnRegister("DOSCALLS", 71,  "DOSQCURDIR",        10, os2_Dos16QCurDir);
        pfnRegister("DOSCALLS", 72,  "DOSQCURDISK",       8,  os2_Dos16QCurDisk);
        pfnRegister("DOSCALLS", 74,  "DOSQFHANDSTATE",    6,  os2_Dos16QFHandState);
        pfnRegister("DOSCALLS", 75,  "DOSQFILEMODE",      12, os2_Dos16QFileMode);
        pfnRegister("DOSCALLS", 76,  "DOSQFSINFO",        10, os2_Dos16QFSInfo);
        pfnRegister("DOSCALLS", 77,  "DOSQHANDTYPE",      10, os2_Dos16QHandType);
        pfnRegister("DOSCALLS", 80,  "DOSRMDIR",          8,  os2_Dos16RmDir);
        pfnRegister("DOSCALLS", 81,  "DOSSELECTDISK",     2,  os2_Dos16SelectDisk);
        pfnRegister("DOSCALLS", 83,  "DOSSETFILEINFO",    10, os2_Dos16SetFileInfo);
        pfnRegister("DOSCALLS", 84,  "DOSSETFILEMODE",    8,  os2_Dos16SetFileMode);
        pfnRegister("DOSCALLS", 89,  "DOSSETVEC",         10, os2_Dos16SetVec);
        pfnRegister("DOSCALLS", 91,  "DOSGETENV",         8,  os2_Dos16GetEnv);
        pfnRegister("DOSCALLS", 92,  "DOSGETVERSION",     4,  os2_Dos16GetVersion);
        pfnRegister("DOSCALLS", 94,  "DOSGETPID",         4,  os2_Dos16GetPID);
        pfnRegister("DOSCALLS", 96,  "DOSSELECTDISK",     2,  os2_Dos16SelectDisk);
        pfnRegister("DOSCALLS", 127, "DOSMEMAVAIL",       4,  os2_Dos16MemAvail);
        pfnRegister("DOSCALLS", 130, "DOSGETCP",          10, os2_Dos16GetCp);
        pfnRegister("DOSCALLS", 137, "DOSREAD",           12, os2_Dos16Read);
        pfnRegister("DOSCALLS", 138, "DOSWRITE",          12, os2_Dos16Write);
        pfnRegister("DOSCALLS", 140, "DOSSEMREQUEST",     8,  os2_Dos16SemRequest);
        pfnRegister("DOSCALLS", 141, "DOSSEMCLEAR",       4,  os2_Dos16SemClear);
        pfnRegister("DOSCALLS", 142, "DOSSEMWAIT",        8,  os2_Dos16SemWait);
        pfnRegister("DOSCALLS", 143, "DOSSEMSET",         4,  os2_Dos16SemSet);
        pfnRegister("DOSCALLS", 144, "DOSEXECPGM",        20, os2_Dos16ExecPgm);
        pfnRegister("DOSCALLS", 145, "DOSCREATETHREAD",   12, os2_Dos16CreateThread);
        pfnRegister("DOSCALLS", 151, "DOSSEARCHPATH",     16, os2_Dos16SearchPath);
        pfnRegister("DOSCALLS", 152, "DOSSCANENV",        8,  os2_Dos16ScanEnv);
        pfnRegister("DOSCALLS", 423, "DOSFLATTOSEL",      4,  os2_Dos16FlatToSel);
        pfnRegister("DOSCALLS", 424, "DOSSELTOFLAT",      4,  os2_Dos16SelToFlat);

        /* Ordinal & Name execution callback registration table for DOSCALLS 32-bits */
        pfnRegister32("DOSCALLS", 49,  "DOSGETMACHINEMODE",          os2_Dos32GetMachineMode);
        pfnRegister32("DOSCALLS", 75,  "DOSQUERYFILEMODE",           os2_Dos32QueryFileMode);
        pfnRegister32("DOSCALLS", 84,  "DOSSETFILEMODE",             os2_Dos32SetFileMode);
        pfnRegister32("DOSCALLS", 89,  "DOSSETVEC",                  os2_Dos32SetVec);
        pfnRegister32("DOSCALLS", 92,  "DOSGETVERSION",              os2_Dos32GetVersion);
        pfnRegister32("DOSCALLS", 111, "DOSKILLTHREAD",              os2_Dos32KillThread);
        pfnRegister32("DOSCALLS", 218, "DOSSETFILEINFO",             os2_Dos32SetFileInfo);
        pfnRegister32("DOSCALLS", 219, "DOSSETPATHINFO",             os2_Dos32SetPathInfo);
        pfnRegister32("DOSCALLS", 220, "DOSSETDEFAULTDISK",          os2_Dos32SetDefaultDisk);
        pfnRegister32("DOSCALLS", 223, "DOSQUERYPATHINFO",           os2_Dos32QueryPathInfo);
        pfnRegister32("DOSCALLS", 224, "DOSQUERYHTYPE",              os2_Dos32QueryHType);
        pfnRegister32("DOSCALLS", 225, "DOSQUERYVERIFY",             os2_Dos32QueryVerify);
        pfnRegister32("DOSCALLS", 226, "DOSDELETEDIR",               os2_Dos32DeleteDir);
        pfnRegister32("DOSCALLS", 227, "DOSSCANENV",                 os2_Dos32ScanEnv);
        pfnRegister32("DOSCALLS", 228, "DOSSEARCHPATH",              os2_Dos32SearchPath);
        pfnRegister32("DOSCALLS", 229, "DOSSLEEP",                   os2_Dos32Sleep);
        pfnRegister32("DOSCALLS", 230, "DOSGETDATETIME",             os2_Dos32GetDateTime);
        pfnRegister32("DOSCALLS", 231, "DOSDEVCONFIG",               os2_Dos32DevConfig);
        pfnRegister32("DOSCALLS", 232, "DOSENTERCRITSEC",            os2_Dos32EnterCritSec);
        pfnRegister32("DOSCALLS", 233, "DOSEXITCRITSEC",             os2_Dos32ExitCritSec);
        pfnRegister32("DOSCALLS", 234, "DOSEXIT",                    os2_Dos32Exit);
        pfnRegister32("DOSCALLS", 236, "DOSSETPRIORITY",             os2_Dos32SetPriority);
        pfnRegister32("DOSCALLS", 237, "DOSRESUMETHREAD",            os2_Dos32ResumeThread);
        pfnRegister32("DOSCALLS", 238, "DOSSUSPENDTHREAD",           os2_Dos32SuspendThread);
        pfnRegister32("DOSCALLS", 254, "DOSRESETBUFFER",             os2_Dos32ResetBuffer);
        pfnRegister32("DOSCALLS", 255, "DOSSETCURRENTDIR",           os2_Dos32SetCurrentDir);
        pfnRegister32("DOSCALLS", 256, "DOSSETFILEPTR",              os2_Dos32SetFilePtr);
        pfnRegister32("DOSCALLS", 257, "DOSCLOSE",                   os2_Dos32Close);
        pfnRegister32("DOSCALLS", 258, "DOSCOPY",                    os2_Dos32Copy);
        pfnRegister32("DOSCALLS", 259, "DOSDELETE",                  os2_Dos32Delete);
        pfnRegister32("DOSCALLS", 263, "DOSFINDCLOSE",               os2_Dos32FindClose);
        pfnRegister32("DOSCALLS", 264, "DOSFINDFIRST",               os2_Dos32FindFirst);
        pfnRegister32("DOSCALLS", 265, "DOSFINDNEXT",                os2_Dos32FindNext);
        pfnRegister32("DOSCALLS", 270, "DOSCREATEDIR",               os2_Dos32CreateDir);
        pfnRegister32("DOSCALLS", 271, "DOSMOVE",                    os2_Dos32Move);
        pfnRegister32("DOSCALLS", 272, "DOSSETFILESIZE",             os2_Dos32SetFileSize);
        pfnRegister32("DOSCALLS", 273, "DOSOPEN",                    os2_Dos32Open);
        pfnRegister32("DOSCALLS", 274, "DOSQUERYCURRENTDIR",         os2_Dos32QueryCurrentDir);
        pfnRegister32("DOSCALLS", 275, "DOSQUERYCURRENTDISK",        os2_Dos32QueryCurrentDisk);
        pfnRegister32("DOSCALLS", 278, "DOSQUERYFSINFO",             os2_Dos32QueryFSInfo);
        pfnRegister32("DOSCALLS", 279, "DOSQUERYFILEINFO",           os2_Dos32QueryFileInfo);
        pfnRegister32("DOSCALLS", 281, "DOSREAD",                    os2_Dos32Read);
        pfnRegister32("DOSCALLS", 282, "DOSWRITE",                   os2_Dos32Write);
        pfnRegister32("DOSCALLS", 283, "DOSEXECPGM",                 os2_Dos32ExecPgm);
        pfnRegister32("DOSCALLS", 284, "DOSDEVIOCTL",                os2_Dos32DevIOCtl);
        pfnRegister32("DOSCALLS", 286, "DOSBEEP",                    os2_Dos32Beep);
        pfnRegister32("DOSCALLS", 291, "DOSQUERYCP",                 os2_Dos32QueryCp);
        pfnRegister32("DOSCALLS", 296, "DOSEXITLIST",                os2_Dos32ExitList);
        pfnRegister32("DOSCALLS", 299, "DOSALLOCMEM",                os2_Dos32AllocMem);
        pfnRegister32("DOSCALLS", 300, "DOSALLOCSHAREDMEM",          os2_Dos32AllocSharedMem);
        pfnRegister32("DOSCALLS", 301, "DOSGETNAMEDSHAREDMEM",       os2_Dos32GetNamedSharedMem);
        pfnRegister32("DOSCALLS", 302, "DOSGETSHAREDMEM",            os2_Dos32GetSharedMem);
        pfnRegister32("DOSCALLS", 303, "DOSGIVESHAREDMEM",           os2_Dos32GiveSharedMem);
        pfnRegister32("DOSCALLS", 304, "DOSFREEMEM",                 os2_Dos32FreeMem);
        pfnRegister32("DOSCALLS", 305, "DOSSETMEM",                  os2_Dos32SetMem);
        pfnRegister32("DOSCALLS", 311, "DOSCREATETHREAD",            os2_Dos32CreateThread);
        pfnRegister32("DOSCALLS", 312, "DOSGETINFOBLOCKS",           os2_Dos32GetInfoBlocks);
        pfnRegister32("DOSCALLS", 318, "DOSLOADMODULE",              os2_Dos32LoadModule);
        pfnRegister32("DOSCALLS", 319, "DOSQUERYMODULEHANDLE",       os2_Dos32QueryModuleHandle);
        pfnRegister32("DOSCALLS", 320, "DOSQUERYMODULENAME",         os2_Dos32QueryModuleName);
        pfnRegister32("DOSCALLS", 321, "DOSQUERYPROCADDR",           os2_Dos32QueryProcAddr);
        pfnRegister32("DOSCALLS", 322, "DOSFREEMODULE",              os2_Dos32FreeModule);
        pfnRegister32("DOSCALLS", 323, "DOSQUERYAPPTYPE",            os2_Dos32QueryAppType);
        pfnRegister32("DOSCALLS", 324, "DOSCREATEEVENTSEM",          os2_Dos32CreateEventSem);
        pfnRegister32("DOSCALLS", 325, "DOSOPENEVENTSEM",            os2_Dos32OpenEventSem);
        pfnRegister32("DOSCALLS", 326, "DOSCLOSEEVENTSEM",           os2_Dos32CloseEventSem);
        pfnRegister32("DOSCALLS", 327, "DOSRESETEVENTSEM",           os2_Dos32ResetEventSem);
        pfnRegister32("DOSCALLS", 328, "DOSPOSTEVENTSEM",            os2_Dos32PostEventSem);
        pfnRegister32("DOSCALLS", 329, "DOSWAITEVENTSEM",            os2_Dos32WaitEventSem);
        pfnRegister32("DOSCALLS", 330, "DOSQUERYEVENTSEM",           os2_Dos32QueryEventSem);
        pfnRegister32("DOSCALLS", 331, "DOSCREATEMUTEXSEM",          os2_Dos32CreateMutexSem);
        pfnRegister32("DOSCALLS", 332, "DOSOPENMUTEXSEM",            os2_Dos32OpenMutexSem);
        pfnRegister32("DOSCALLS", 333, "DOSCLOSEMUTEXSEM",           os2_Dos32CloseMutexSem);
        pfnRegister32("DOSCALLS", 334, "DOSREQUESTMUTEXSEM",         os2_Dos32RequestMutexSem);
        pfnRegister32("DOSCALLS", 335, "DOSRELEASEMUTEXSEM",         os2_Dos32ReleaseMutexSem);
        pfnRegister32("DOSCALLS", 336, "DOSQUERYMUTEXSEM",           os2_Dos32QueryMutexSem);
        pfnRegister32("DOSCALLS", 337, "DOSCREATEMUXWAITSEM",        os2_Dos32CreateMuxWaitSem);
        pfnRegister32("DOSCALLS", 338, "DOSOPENMUXWAITSEM",          os2_Dos32OpenMuxWaitSem);
        pfnRegister32("DOSCALLS", 339, "DOSCLOSEMUXWAITSEM",         os2_Dos32CloseMuxWaitSem);
        pfnRegister32("DOSCALLS", 340, "DOSWAITMUXWAITSEM",          os2_Dos32WaitMuxWaitSem);
        pfnRegister32("DOSCALLS", 341, "DOSADDMUXWAITSEM",           os2_Dos32AddMuxWaitSem);
        pfnRegister32("DOSCALLS", 342, "DOSDELETEMUXWAITSEM",        os2_Dos32DeleteMuxWaitSem);
        pfnRegister32("DOSCALLS", 343, "DOSQUERYMUXWAITSEM",         os2_Dos32QueryMuxWaitSem);
        pfnRegister32("DOSCALLS", 348, "DOSQUERYSYSINFO",            os2_Dos32QuerySysInfo);
        pfnRegister32("DOSCALLS", 354, "DOSSETEXCEPTIONHANDLER",     os2_Dos32SetExceptionHandler);
        pfnRegister32("DOSCALLS", 355, "DOSUNSETEXCEPTIONHANDLER",   os2_Dos32UnsetExceptionHandler);
        pfnRegister32("DOSCALLS", 356, "DOSRAISEEXCEPTION",          os2_Dos32RaiseException);
        pfnRegister32("DOSCALLS", 357, "DOSUNWINDEXCEPTION",         os2_Dos32UnwindException);
        pfnRegister32("DOSCALLS", 378, "DOSSETSIGNALEXCEPTIONFOCUS", os2_Dos32SetSignalExceptionFocus);
        pfnRegister32("DOSCALLS", 382, "DOSERROR",                   os2_Dos32Error);
        pfnRegister32("DOSCALLS", 395, "DOSQUERYCTRYINFO",           os2_Dos32QueryCtryInfo);
        pfnRegister32("DOSCALLS", 418, "DOSQUERYMODFROMEIP",         os2_Dos32QueryModFromEIP);
        pfnRegister32("DOSCALLS", 425, "DOSFLATTOSEL",               os2_Dos32FlatToSel);
        pfnRegister32("DOSCALLS", 426, "DOSSELTOFLAT",               os2_Dos32SelToFlat);

        printf("[Doscalls] Autonomous 16/32-bit Core Engine registration completed via NTDLL pipeline.\n");
        fflush(stdout);
    }
    return TRUE;
}
