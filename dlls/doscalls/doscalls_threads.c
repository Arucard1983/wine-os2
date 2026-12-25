/*
 *  dos_threads.c - OS/2 16/32-bit Thread Management routed through NTDLL
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

/* =========================================================================
 * INTERNAL THREAD REGISTRY (Maps OS/2 TID <-> Native NT Thread Handle)
 * ========================================================================= */
#define MAX_OS2_THREADS 256

typedef struct {
    bool     in_use;
    ULONG    os2_tid;
    HANDLE   nt_handle;
    bool     is_16bit;
} OS2_THREAD_RECORD;

static OS2_THREAD_RECORD g_thread_table[MAX_OS2_THREADS];
static RTL_CRITICAL_SECTION g_thread_lock;
static bool g_thread_subsys_init = false;
static LONG g_next_os2_tid = 2; /* TID 1 is reserved for Main Thread */

static RTL_CRITICAL_SECTION g_os2_critsec;
static bool g_os2_critsec_init = false;

static void os2_threads_ensure_init(void) {
    if (!g_thread_subsys_init) {
        RtlInitializeCriticalSection(&g_thread_lock);
        memset(g_thread_table, 0, sizeof(g_thread_table));
        g_thread_subsys_init = true;
    }
}

static ULONG os2_reserve_thread_slot(bool is_16bit, int *out_slot) {
    os2_threads_ensure_init();
    RtlEnterCriticalSection(&g_thread_lock);

    ULONG assigned_tid = 0;
    *out_slot = -1;
    for (int i = 0; i < MAX_OS2_THREADS; i++) {
        if (!g_thread_table[i].in_use) {
            assigned_tid = (ULONG)InterlockedIncrement(&g_next_os2_tid);
            g_thread_table[i].in_use    = true;
            g_thread_table[i].os2_tid   = assigned_tid;
            g_thread_table[i].nt_handle = NULL;
            g_thread_table[i].is_16bit  = is_16bit;
            *out_slot = i;
            break;
        }
    }

    RtlLeaveCriticalSection(&g_thread_lock);
    return assigned_tid;
}

static void os2_bind_thread_handle(int slot, HANDLE hThread) {
    if (slot < 0 || slot >= MAX_OS2_THREADS) return;
    RtlEnterCriticalSection(&g_thread_lock);
    g_thread_table[slot].nt_handle = hThread;
    RtlLeaveCriticalSection(&g_thread_lock);
}

static HANDLE os2_lookup_thread_handle(ULONG tid) {
    os2_threads_ensure_init();
    RtlEnterCriticalSection(&g_thread_lock);

    HANDLE hFound = NULL;
    for (int i = 0; i < MAX_OS2_THREADS; i++) {
        if (g_thread_table[i].in_use && g_thread_table[i].os2_tid == tid) {
            hFound = g_thread_table[i].nt_handle;
            break;
        }
    }

    RtlLeaveCriticalSection(&g_thread_lock);
    return hFound;
}

static void os2_unregister_thread_by_tid(ULONG tid) {
    os2_threads_ensure_init();
    RtlEnterCriticalSection(&g_thread_lock);

    for (int i = 0; i < MAX_OS2_THREADS; i++) {
        if (g_thread_table[i].in_use && g_thread_table[i].os2_tid == tid) {
            if (g_thread_table[i].nt_handle) {
                NtClose(g_thread_table[i].nt_handle);
            }
            g_thread_table[i].in_use    = false;
            g_thread_table[i].os2_tid   = 0;
            g_thread_table[i].nt_handle = NULL;
            break;
        }
    }

    RtlLeaveCriticalSection(&g_thread_lock);
}

/* =========================================================================
 * 32-BIT THREAD TRAMPOLINE & EMULATOR EXECUTION (LX / 386)
 * ========================================================================= */
static void WINAPI os2_nt_thread_trampoline_386(LPVOID lpParam) {
    cpu386_ensure_veh_installed();

    OS2_THREAD_START_CTX *in_ctx = (OS2_THREAD_START_CTX *)lpParam;
    OS2_THREAD_START_CTX local_ctx = *in_ctx;
    free(in_ctx);

    CPU386_STATE cpu;
    cpu386_init_thread_context(&cpu, &local_ctx);

    /* Sync stack limits with Win32 TEB so Wine's exception dispatcher validates ESP */
    NT_TIB *win_tib = (NT_TIB *)NtCurrentTeb();
    if (win_tib && cpu.tib) {
        win_tib->ExceptionList = (struct _EXCEPTION_REGISTRATION_RECORD *)(uintptr_t)0xFFFFFFFFU;
        win_tib->StackBase     = (PVOID)(uintptr_t)((cpu.tib->tib_pstacklimit + 0xFFFU) & ~0xFFFU);
        win_tib->StackLimit    = (PVOID)(uintptr_t)(cpu.tib->tib_pstack & ~0xFFFU);
    }

    os2_set_current_cpu386(&cpu);

    /* Start native x86-32 execution using NtContinue (like the main thread) */
    cpu386_enter_native(&cpu);

    /* Cleanup fallback if execution ever returns directly */
    os2_set_current_cpu386(NULL);
    os2_tib_destroy(cpu.tib);
    os2_unregister_thread_by_tid(local_ctx.tid);
    RtlExitUserThread(0);
}

/* =========================================================================
 * 32-BIT OS/2 THREAD APIs (LX Subsystem)
 * ========================================================================= */

/* DosCreateThread (#311) - 32-bit _System convention */
APIRET CDECL os2_DosCreateThread(PULONG ptid, PVOID pfn, ULONG param, ULONG flag, ULONG cbStack) {
    if (!ptid || !pfn) return 87; /* ERROR_INVALID_PARAMETER */

    int slot = -1;
    ULONG tid = os2_reserve_thread_slot(false, &slot);
    if (tid == 0 || slot < 0) return 164; /* ERROR_MAX_THRDS_REACHED */

    SIZE_T stack_size = (cbStack < 0x4000) ? 0x4000 : ((cbStack + 0xFFF) & ~0xFFFU);
    PVOID stack_mem = NULL;

    NTSTATUS status = NtAllocateVirtualMemory(
        GetCurrentProcess(),
        &stack_mem,
        0,
        &stack_size,
        MEM_COMMIT | MEM_RESERVE,
        PAGE_READWRITE
    );

    if (status != STATUS_SUCCESS || !stack_mem) {
        os2_unregister_thread_by_tid(tid);
        return 8; /* ERROR_NOT_ENOUGH_MEMORY */
    }

    OS2_THREAD_START_CTX *start_ctx = (OS2_THREAD_START_CTX *)calloc(1, sizeof(OS2_THREAD_START_CTX));
    if (!start_ctx) {
        SIZE_T free_sz = 0;
        NtFreeVirtualMemory(GetCurrentProcess(), &stack_mem, &free_sz, MEM_RELEASE);
        os2_unregister_thread_by_tid(tid);
        return 8;
    }

    CPU386_STATE *curr_cpu = os2_get_current_cpu386();

    start_ctx->entry_eip      = (uint32_t)(uintptr_t)pfn;
    start_ctx->stack_top      = (uint32_t)(uintptr_t)stack_mem + (uint32_t)stack_size;
    start_ctx->stack_size     = (uint32_t)stack_size;
    start_ctx->thread_arg     = param;
    start_ctx->tid            = tid;
    start_ctx->is_main_thread = false;
    start_ctx->pib            = curr_cpu ? curr_cpu->pib : NULL;

    *ptid = tid;

    /* Bit 0 of flag: 0 = Run immediately, 1 = Create suspended */
    BOOLEAN create_suspended = (flag & 0x01) ? TRUE : FALSE;

    HANDLE hThread = NULL;
    CLIENT_ID cid = {0};

    status = RtlCreateUserThread(
        GetCurrentProcess(),
        NULL,
        create_suspended,
        0,
        0,
        0,
        os2_nt_thread_trampoline_386,
        start_ctx,
        &hThread,
        &cid
    );

    if (status != STATUS_SUCCESS || !hThread) {
        SIZE_T free_sz = 0;
        free(start_ctx);
        NtFreeVirtualMemory(GetCurrentProcess(), &stack_mem, &free_sz, MEM_RELEASE);
        os2_unregister_thread_by_tid(tid);
        return 164; /* ERROR_MAX_THRDS_REACHED */
    }

    os2_bind_thread_handle(slot, hThread);

    printf("[DOSCALLS-32] DosCreateThread -> TID=%lu | Entry=0x%08X | Stack=%zu | Flags=0x%lX\n",
           tid, start_ctx->entry_eip, stack_size, flag);
    fflush(stdout);

    return NO_ERROR;
}

/* DosSuspendThread (#238) */
APIRET CDECL os2_DosSuspendThread(ULONG tid) {
    HANDLE hThread = os2_lookup_thread_handle(tid);
    if (!hThread) return 309; /* ERROR_INVALID_THREADID */

    NTSTATUS status = NtSuspendThread(hThread, NULL);
    return (status == STATUS_SUCCESS) ? NO_ERROR : 309;
}

/* DosResumeThread (#237) */
APIRET CDECL os2_DosResumeThread(ULONG tid) {
    HANDLE hThread = os2_lookup_thread_handle(tid);
    if (!hThread) return 309; /* ERROR_INVALID_THREADID */

    NTSTATUS status = NtResumeThread(hThread, NULL);
    return (status == STATUS_SUCCESS) ? NO_ERROR : 309;
}

/* DosSleep (#229) */
APIRET CDECL os2_DosSleep(ULONG msec) {
    LARGE_INTEGER interval;
    /* NTAPI uses relative negative time in 100-nanosecond units */
    interval.QuadPart = -(LONGLONG)msec * 10000LL;
    NtDelayExecution(FALSE, &interval);
    return NO_ERROR;
}

/* DosKillThread (#111) */
APIRET CDECL os2_DosKillThread(ULONG tid) {
    if (tid == 1) return 309; /* Cannot kill main thread via DosKillThread */
    HANDLE hThread = os2_lookup_thread_handle(tid);
    if (!hThread) return 309;

    NtTerminateThread(hThread, 0);
    os2_unregister_thread_by_tid(tid);
    return NO_ERROR;
}

/* DosEnterCritSec (#232) */
APIRET CDECL os2_DosEnterCritSec(VOID) {
    if (!g_os2_critsec_init) {
        RtlInitializeCriticalSection(&g_os2_critsec);
        g_os2_critsec_init = true;
    }
    RtlEnterCriticalSection(&g_os2_critsec);
    return NO_ERROR;
}

/* DosExitCritSec (#233) */
APIRET CDECL os2_DosExitCritSec(VOID) {
    if (g_os2_critsec_init) {
        RtlLeaveCriticalSection(&g_os2_critsec);
    }
    return NO_ERROR;
}

/* =========================================================================
 * 32-BIT SYSCALL THUNK WRAPPERS (Called by CPU386_STATE Trampoline)
 * ========================================================================= */

uint32_t os2_Dos32CreateThread(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    PULONG ptid    = (PULONG)(uintptr_t)args[0];
    PVOID  pfn     = (PVOID)(uintptr_t)args[1];
    ULONG  param   = args[2];
    ULONG  flag    = args[3];
    ULONG  cbStack = args[4];

    return os2_DosCreateThread(ptid, pfn, param, flag, cbStack);
}

uint32_t os2_Dos32SuspendThread(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSuspendThread(args[0]);
}

uint32_t os2_Dos32ResumeThread(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosResumeThread(args[0]);
}

uint32_t os2_Dos32Sleep(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSleep(args[0]);
}

uint32_t os2_Dos32KillThread(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosKillThread(args[0]);
}

uint32_t os2_Dos32EnterCritSec(CPU386_STATE *cpu) {
    (void)cpu;
    return os2_DosEnterCritSec();
}

uint32_t os2_Dos32ExitCritSec(CPU386_STATE *cpu) {
    (void)cpu;
    return os2_DosExitCritSec();
}

/* =========================================================================
 * 16-BIT OS/2 THREAD APIs (NE / 286 Subsystem)
 * ========================================================================= */
typedef struct {
    CPU286_Context initial_cpu;
    ULONG          tid;
    uint16_t       stack_sel;
} OS2_THREAD16_START_CTX;

static void WINAPI os2_nt_thread_trampoline_286(LPVOID lpParam) {
OS2_THREAD16_START_CTX *in_ctx = (OS2_THREAD16_START_CTX *)lpParam;
CPU286_Context cpu = in_ctx->initial_cpu;
ULONG tid = in_ctx->tid;
uint16_t stack_sel = in_ctx->stack_sel;
free(in_ctx);
/* Run 286 instruction loop until thread triggers DosExit(EXIT_THREAD) or sentinel CS:IP */
while (1) {
if (cpu.cs == 0xFFFF && cpu.ip == 0xFFFF) {
break;
}
cpu286_execute_opcode(&cpu);
}
/* Release virtual stack segment from LDT */
uint16_t ldt_idx = stack_sel >> 3;
if (ldt_idx > 0 && ldt_idx < LDT_MAX_ENTRIES && virtual_ldt[ldt_idx].present) {
PVOID base = (PVOID)(uintptr_t)virtual_ldt[ldt_idx].base;
SIZE_T sz = 0;
virtual_ldt[ldt_idx].present = 0;
NtFreeVirtualMemory(GetCurrentProcess(), &base, &sz, MEM_RELEASE);
}
os2_unregister_thread_by_tid(tid);
RtlExitUserThread(0);
}

/* Dos16CreateThread (#145) - Pascal 16-bit: (PFNTHREAD pfnFun, PTID pTid, PBYTE pbStack)*/
  uint16_t os2_Dos16CreateThread(CPU286_Context *ctx) {
 /* Pascal stack layout (12 bytes total):
  * [SP+10..8] = pfnFun (Far Ptr 16:16 -> sel at +10, off at +8)
  * [SP+6..4]  = pTid   (Far Ptr 16:16 -> sel at +6,  off at +4)
  * [SP+2..0]  = pbStack (Far Ptr 16:16 -> sel at +2, off at +0) */
 uint16_t pfn_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
 uint16_t pfn_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
 uint16_t ptid_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
 uint16_t ptid_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
 uint16_t stk_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
 uint16_t stk_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
 uint16_t *host_ptid = (uint16_t*)mode16to32(ptid_sel, ptid_off);
 if (!host_ptid || (pfn_sel >> 3) == 0 || (stk_sel >> 3) == 0) {
     return 87; /* ERROR_INVALID_PARAMETER */
 }

 int slot = -1;
ULONG tid = os2_reserve_thread_slot(true, &slot);
if (tid == 0 || slot < 0) {
return 164; /* ERROR_MAX_THRDS_REACHED */
}

 OS2_THREAD16_START_CTX *tctx = (OS2_THREAD16_START_CTX *)calloc(1, sizeof(OS2_THREAD16_START_CTX));
if (!tctx) {
os2_unregister_thread_by_tid(tid);
return 8;
}
tctx->initial_cpu.cs    = pfn_sel;
tctx->initial_cpu.ip    = pfn_off;
tctx->initial_cpu.ds    = ctx->ds;
tctx->initial_cpu.es    = ctx->ds;
tctx->initial_cpu.ss    = stk_sel;
tctx->initial_cpu.sp    = stk_off;
tctx->initial_cpu.flags = 0x0202;
tctx->tid               = tid;
tctx->stack_sel         = stk_sel;
*host_ptid = (uint16_t)tid;
/* Push sentinel Far Return address (0xFFFF:0xFFFF) onto 16-bit thread stack */
cpu286_push16(&tctx->initial_cpu, 0xFFFF);
cpu286_push16(&tctx->initial_cpu, 0xFFFF);
HANDLE hThread = NULL;
CLIENT_ID cid = {0};

 NTSTATUS status = RtlCreateUserThread(
GetCurrentProcess(),
NULL,
FALSE,
0,
0,
0,
os2_nt_thread_trampoline_286,
tctx,
&hThread,
&cid
);
if (status != STATUS_SUCCESS || !hThread) {
free(tctx);
os2_unregister_thread_by_tid(tid);
return 164; /* ERROR_MAX_THRDS_REACHED */
}
os2_bind_thread_handle(slot, hThread);
printf("[DOSCALLS-16] Dos16CreateThread -> TID=%u | CS:IP=%04X:%04X | SS:SP=%04X:%04X\n",
*host_ptid, pfn_sel, pfn_off, stk_sel, stk_off);
fflush(stdout);
return 0;
}

 /* Dos16SuspendThread (#25) - Pascal 16-bit: (TID tid) -> 2 bytes */
  uint16_t os2_Dos16SuspendThread(CPU286_Context *ctx) {
  uint16_t tid = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
  return (uint16_t)os2_DosSuspendThread((ULONG)tid);
  }

  /* Dos16ResumeThread (#26) - Pascal 16-bit: (TID tid) -> 2 bytes */
   uint16_t os2_Dos16ResumeThread(CPU286_Context *ctx) {
   uint16_t tid = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
   return (uint16_t)os2_DosResumeThread((ULONG)tid);
   }

   /* Dos16Sleep (#32) - Pascal 16-bit: (ULONG ulTimeInterval) -> 4 bytes */
    uint16_t os2_Dos16Sleep(CPU286_Context *ctx) {
    uint16_t hi = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t lo = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG msec = ((ULONG)hi << 16) | lo;
    return (uint16_t)os2_DosSleep(msec);
    }
