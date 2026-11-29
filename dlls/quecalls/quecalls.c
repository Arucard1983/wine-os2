/*
 *  quecalls.c - OS/2 16/32-bit IPC Queue Subsystem Simulation
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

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
 * OS/2 QUEUE TYPES & CONSTANTS
 * ========================================================================= */
typedef ULONG HQUEUE;
typedef HQUEUE *PHQUEUE;

#define QUE_FIFO        0x0000
#define QUE_LIFO        0x0001
#define QUE_PRIORITY    0x0002

#define DCWW_WAIT       0
#define DCWW_NOWAIT     1

#define ERROR_QUE_NAME_NOT_EXIST   343
#define ERROR_QUE_NO_MEMORY        334
#define ERROR_QUE_INVALID_HANDLE   337
#define ERROR_QUE_EMPTY            342
#define ERROR_QUE_DUPLICATE        336
#define ERROR_QUE_PROC_NOT_OWNED   331

#pragma pack(push, 1)
typedef struct _REQUESTDATA32 {
    ULONG pid;
    ULONG ulData;
} REQUESTDATA32, *PREQUESTDATA32;

typedef struct _REQUESTDATA16 {
    USHORT pid;
    USHORT ulData;
} REQUESTDATA16, *PREQUESTDATA16;
#pragma pack(pop)

/* =========================================================================
 * INTERNAL IN-PROCESS QUEUE ENGINE (Thread-Safe via NTDLL CriticalSection)
 * ========================================================================= */
#define MAX_OS2_QUEUES 64

typedef struct _OS2_QUEUE_NODE {
    ULONG                   pid;
    ULONG                   event_code;
    ULONG                   cb_data;
    PVOID                   pb_data;
    ULONG                   priority;
    struct _OS2_QUEUE_NODE *next;
} OS2_QUEUE_NODE;

typedef struct {
    bool            in_use;
    HQUEUE          hq;
    ULONG           owner_pid;
    ULONG           flags;
    char            name[MAX_PATH];
    OS2_QUEUE_NODE *head;
    OS2_QUEUE_NODE *tail;
    ULONG           count;
    HANDLE          hEvent; /* Signaled when queue is non-empty */
} OS2_QUEUE_OBJECT;

static OS2_QUEUE_OBJECT g_queues[MAX_OS2_QUEUES];
static RTL_CRITICAL_SECTION g_que_lock;
static bool g_que_init = false;
static ULONG g_next_hq = 0x100;

static void que_ensure_init(void) {
    if (!g_que_init) {
        RtlInitializeCriticalSection(&g_que_lock);
        memset(g_queues, 0, sizeof(g_queues));
        g_que_init = true;
    }
}

static OS2_QUEUE_OBJECT* que_find_by_handle(HQUEUE hq) {
    for (int i = 0; i < MAX_OS2_QUEUES; i++) {
        if (g_queues[i].in_use && g_queues[i].hq == hq) {
            return &g_queues[i];
        }
    }
    return NULL;
}

static OS2_QUEUE_OBJECT* que_find_by_name(const char* name) {
    if (!name) return NULL;
    char upper[MAX_PATH];
    lstrcpynA(upper, name, sizeof(upper));
    for (int j = 0; upper[j]; j++) upper[j] = (char)toupper((unsigned char)upper[j]);

    for (int i = 0; i < MAX_OS2_QUEUES; i++) {
        if (g_queues[i].in_use && strcmp(g_queues[i].name, upper) == 0) {
            return &g_queues[i];
        }
    }
    return NULL;
}

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem - Official QUECALLS APIs)
 * ========================================================================= */

/* DosCreateQueue (#9) */
APIRET CDECL os2_DosCreateQueue(PHQUEUE phq, ULONG flag, const char* pszName) {
    if (!phq || !pszName) return 87; /* ERROR_INVALID_PARAMETER */
        que_ensure_init();

    RtlEnterCriticalSection(&g_que_lock);

    if (que_find_by_name(pszName) != NULL) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_DUPLICATE;
    }

    int slot = -1;
    for (int i = 0; i < MAX_OS2_QUEUES; i++) {
        if (!g_queues[i].in_use) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_NO_MEMORY;
    }

    OS2_QUEUE_OBJECT* q = &g_queues[slot];
    memset(q, 0, sizeof(OS2_QUEUE_OBJECT));
    q->in_use    = true;
    q->hq        = g_next_hq++;
    q->owner_pid = GetCurrentProcessId();
    q->flags     = flag;
    q->hEvent    = CreateEventA(NULL, TRUE, FALSE, NULL);

    lstrcpynA(q->name, pszName, sizeof(q->name));
    for (int j = 0; q->name[j]; j++) q->name[j] = (char)toupper((unsigned char)q->name[j]);

    *phq = q->hq;
    RtlLeaveCriticalSection(&g_que_lock);

    printf("[QUECALLS] DosCreateQueue -> Name='%s' | HQ=0x%lX | Flags=0x%lX\n", q->name, q->hq, flag);
    fflush(stdout);
    return NO_ERROR;
}

/* DosOpenQueue (#10) */
APIRET CDECL os2_DosOpenQueue(PULONG ppid, PHQUEUE phq, const char* pszName) {
    if (!phq || !pszName) return 87;
    que_ensure_init();

    RtlEnterCriticalSection(&g_que_lock);
    OS2_QUEUE_OBJECT* q = que_find_by_name(pszName);
    if (!q) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_NAME_NOT_EXIST;
    }

    if (ppid) *ppid = q->owner_pid;
    *phq = q->hq;
    RtlLeaveCriticalSection(&g_que_lock);
    return NO_ERROR;
}

/* DosCloseQueue (#11) */
APIRET CDECL os2_DosCloseQueue(HQUEUE hq) {
    que_ensure_init();
    RtlEnterCriticalSection(&g_que_lock);

    OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
    if (!q) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_INVALID_HANDLE;
    }

    OS2_QUEUE_NODE* cur = q->head;
    while (cur) {
        OS2_QUEUE_NODE* nxt = cur->next;
        free(cur);
        cur = nxt;
    }
    if (q->hEvent) CloseHandle(q->hEvent);
    q->in_use = false;

    RtlLeaveCriticalSection(&g_que_lock);
    return NO_ERROR;
}

/* DosWriteQueue (#13) */
APIRET CDECL os2_DosWriteQueue(HQUEUE hq, ULONG request, ULONG cbData, PVOID pbData, ULONG priority) {
    que_ensure_init();
    RtlEnterCriticalSection(&g_que_lock);

    OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
    if (!q) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_INVALID_HANDLE;
    }

    OS2_QUEUE_NODE* node = (OS2_QUEUE_NODE*)calloc(1, sizeof(OS2_QUEUE_NODE));
    if (!node) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_NO_MEMORY;
    }

    node->pid        = GetCurrentProcessId();
    node->event_code = request;
    node->cb_data    = cbData;
    node->pb_data    = pbData;
    node->priority   = priority;

    if ((q->flags & 0x03) == QUE_LIFO) {
        node->next = q->head;
        q->head = node;
        if (!q->tail) q->tail = node;
    } else {
        /* Default QUE_FIFO */
        if (q->tail) q->tail->next = node;
        else q->head = node;
        q->tail = node;
    }

    q->count++;
    if (q->hEvent) SetEvent(q->hEvent);

    RtlLeaveCriticalSection(&g_que_lock);
    return NO_ERROR;
}

/* DosReadQueue (#12) */
APIRET CDECL os2_DosReadQueue(HQUEUE hq, PREQUESTDATA32 pRequest, PULONG pcbData,
                              PVOID *ppbuf, ULONG element, BOOL fWait, PBYTE pPriority, ULONG hsem) {
    if (!pRequest || !pcbData || !ppbuf) return 87;
    que_ensure_init();

    while (1) {
        RtlEnterCriticalSection(&g_que_lock);
        OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
        if (!q) {
            RtlLeaveCriticalSection(&g_que_lock);
            return ERROR_QUE_INVALID_HANDLE;
        }

        if (q->head != NULL) {
            OS2_QUEUE_NODE* node = q->head;
            q->head = node->next;
            if (!q->head) q->tail = NULL;
            q->count--;

            if (q->count == 0 && q->hEvent) ResetEvent(q->hEvent);

            pRequest->pid    = node->pid;
            pRequest->ulData = node->event_code;
            *pcbData         = node->cb_data;
            *ppbuf           = node->pb_data;
            if (pPriority) *pPriority = (BYTE)node->priority;

            free(node);
            RtlLeaveCriticalSection(&g_que_lock);
            return NO_ERROR;
        }

        HANDLE hWaitEvt = q->hEvent;
        RtlLeaveCriticalSection(&g_que_lock);

        if (fWait == DCWW_NOWAIT) {
            return ERROR_QUE_EMPTY;
        }

        if (hWaitEvt) {
            WaitForSingleObject(hWaitEvt, INFINITE);
        } else {
            Sleep(1);
        }
    }
                              }

                              /* DosQueryQueue (#14) */
                              APIRET CDECL os2_DosQueryQueue(HQUEUE hq, PULONG pcElements) {
                                  if (!pcElements) return 87;
                                  que_ensure_init();

                                  RtlEnterCriticalSection(&g_que_lock);
                                  OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
                                  if (!q) {
                                      RtlLeaveCriticalSection(&g_que_lock);
                                      return ERROR_QUE_INVALID_HANDLE;
                                  }

                                  *pcElements = q->count;
                                  RtlLeaveCriticalSection(&g_que_lock);
                                  return NO_ERROR;
                              }

                              /* DosPurgeQueue (#15) */
                              APIRET CDECL os2_DosPurgeQueue(HQUEUE hq) {
                                  que_ensure_init();
                                  RtlEnterCriticalSection(&g_que_lock);

                                  OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
                                  if (!q) {
                                      RtlLeaveCriticalSection(&g_que_lock);
                                      return ERROR_QUE_INVALID_HANDLE;
                                  }

                                  OS2_QUEUE_NODE* cur = q->head;
                                  while (cur) {
                                      OS2_QUEUE_NODE* nxt = cur->next;
                                      free(cur);
                                      cur = nxt;
                                  }
                                  q->head  = NULL;
                                  q->tail  = NULL;
                                  q->count = 0;
                                  if (q->hEvent) ResetEvent(q->hEvent);

                                  RtlLeaveCriticalSection(&g_que_lock);
                                  return NO_ERROR;
                              }

                              /* =========================================================================
                               * 16-BIT EMULATED CORES (NE Subsystem - Pascal Stack Marshalling)
                               * ========================================================================= */

                              /* Dos16CreateQueue (#9) - Pascal: (PHQUEUE phq, USHORT fQueueOrder, PSZ pszName) -> 10 bytes */
                               uint16_t os2_Dos16CreateQueue(CPU286_Context* ctx) {
                               uint16_t phq_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                               uint16_t phq_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                               uint16_t order     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                               uint16_t name_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                               uint16_t name_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                               uint16_t* host_phq   = (uint16_t*)mode16to32(phq_sel, phq_off);
                               const char* host_str = (const char*)mode16to32(name_sel, name_off);
                               if (!host_phq || !host_str) return 87;
                               HQUEUE hq32 = 0;
                               APIRET rc = os2_DosCreateQueue(&hq32, (ULONG)order, host_str);
                               if (rc == NO_ERROR) *host_phq = (uint16_t)hq32;
                               return (uint16_t)rc;
                               }

                               /* Dos16OpenQueue (#10) - Pascal: (PUSHORT ppid, PHQUEUE phq, PSZ pszName) -> 12 bytes */
                                uint16_t os2_Dos16OpenQueue(CPU286_Context* ctx) {
                                uint16_t pid_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                uint16_t pid_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                uint16_t phq_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                uint16_t phq_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                uint16_t name_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                uint16_t name_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                uint16_t* host_pid   = (uint16_t*)mode16to32(pid_sel, pid_off);
                                uint16_t* host_phq   = (uint16_t*)mode16to32(phq_sel, phq_off);
                                const char* host_str = (const char*)mode16to32(name_sel, name_off);
                                if (!host_phq || !host_str) return 87;
                                ULONG pid32 = 0;
                                HQUEUE hq32 = 0;
                                APIRET rc = os2_DosOpenQueue(&pid32, &hq32, host_str);
                                if (rc == NO_ERROR) {
                                    if (host_pid) *host_pid = (uint16_t)pid32;
                                    *host_phq = (uint16_t)hq32;
                                    }
                                    return (uint16_t)rc;
                                    }

                                    /* Dos16CloseQueue (#11) - Pascal: (HQUEUE hq) -> 2 bytes */
                                     uint16_t os2_Dos16CloseQueue(CPU286_Context* ctx) {
                                     uint16_t hq = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                     return (uint16_t)os2_DosCloseQueue((HQUEUE)hq);
                                     }

                                     /* Dos16WriteQueue (#13) - Pascal: (HQUEUE hq, USHORT usRequest, USHORT cbData, PBYTE pbData, UCHAR priority) -> 12 bytes */
                                      uint16_t os2_Dos16WriteQueue(CPU286_Context* ctx) {
                                      uint16_t hq       = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                      uint16_t req      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                      uint16_t cbData   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                      uint16_t data_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                      uint16_t data_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                      uint16_t prio     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                      /* Store original 16:16 far pointer inside pb_data so 16-bit reader gets exact selector:offset */
                                      OS2_SEGPTR far_ptr = ((uint32_t)data_sel << 16) | data_off;
                                      return (uint16_t)os2_DosWriteQueue((HQUEUE)hq, (ULONG)req, (ULONG)cbData, (PVOID)(uintptr_t)far_ptr, (ULONG)(prio & 0xFF));
                                      }

                                      /* Dos16ReadQueue (#12) - Pascal: (HQUEUE hq, PREQUESTDATA pReq, PUSHORT pcbData, PULONG ppbuf, USHORT elem, UCHAR fWait, PBYTE pPrio, HSEM hsem) -> 24 bytes */
                                       uint16_t os2_Dos16ReadQueue(CPU286_Context* ctx) {
                                       uint16_t hq        = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
                                       uint16_t req_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
                                       uint16_t req_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
                                       uint16_t cb_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                                       uint16_t cb_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                                       uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                                       uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                       uint16_t elem      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                       uint16_t fWait     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                       uint16_t prio_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                       uint16_t prio_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                       uint16_t hsem      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                       PREQUESTDATA16 host_req = (PREQUESTDATA16)mode16to32(req_sel, req_off);
                                       uint16_t* host_cb       = (uint16_t*)mode16to32(cb_sel, cb_off);
                                       uint32_t* host_pbuf     = (uint32_t*)mode16to32(buf_sel, buf_off);
                                       BYTE* host_prio         = prio_sel ? (BYTE*)mode16to32(prio_sel, prio_off) : NULL;
                                       if (!host_req || !host_cb || !host_pbuf) return 87;
                                       REQUESTDATA32 req32 = {0};
                                       ULONG cb32 = 0;
                                       PVOID pbuf32 = NULL;
                                       BYTE prio8 = 0;
                                       APIRET rc = os2_DosReadQueue((HQUEUE)hq, &req32, &cb32, &pbuf32, (ULONG)elem, (BOOL)(fWait & 0xFF), &prio8, (ULONG)hsem);
                                       if (rc == NO_ERROR) {
                                           host_req->pid    = (USHORT)req32.pid;
                                           host_req->ulData = (USHORT)req32.ulData;
                                           *host_cb         = (uint16_t)cb32;
                                           *host_pbuf       = (uint32_t)(uintptr_t)pbuf32;
                                           if (host_prio) *host_prio = prio8;
                                           }
                                           return (uint16_t)rc;
                                           }
                                           /* Dos16QueryQueue (#14) - Pascal: (HQUEUE hq, PUSHORT pcElements) -> 6 bytes */
                                            uint16_t os2_Dos16QueryQueue(CPU286_Context* ctx) {
                                            uint16_t hq      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                            uint16_t cnt_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                            uint16_t cnt_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                            uint16_t* host_cnt = (uint16_t*)mode16to32(cnt_sel, cnt_off);
                                            if (!host_cnt) return 87;
                                            ULONG cnt32 = 0;
                                            APIRET rc = os2_DosQueryQueue((HQUEUE)hq, &cnt32);
                                            if (rc == NO_ERROR) *host_cnt = (uint16_t)cnt32;
                                            return (uint16_t)rc;
                                            }
                                            /* Dos16PurgeQueue (#15) - Pascal: (HQUEUE hq) -> 2 bytes */
                                             uint16_t os2_Dos16PurgeQueue(CPU286_Context* ctx) {
                                             uint16_t hq = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                             return (uint16_t)os2_DosPurgeQueue((HQUEUE)hq);
                                             }
                                             /* =========================================================================
                                              • * 32-BIT EMULATED CORES (LX Subsystem - _System Stack Marshalling)
                                              • ========================================================================= */
                                             uint32_t os2_Dos32CreateQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosCreateQueue((PHQUEUE)(uintptr_t)args, args, (const char *)(uintptr_t)args);
                                             }
                                             uint32_t os2_Dos32OpenQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosOpenQueue((PULONG)(uintptr_t)args, (PHQUEUE)(uintptr_t)args, (const char *)(uintptr_t)args);
                                             }
                                             uint32_t os2_Dos32CloseQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosCloseQueue((HQUEUE)args);
                                             }
                                             uint32_t os2_Dos32ReadQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosReadQueue(
                                                     (HQUEUE)args,
                                                                         (PREQUESTDATA32)(uintptr_t)args,
                                                                         (PULONG)(uintptr_t)args,
                                                                         (PVOID *)(uintptr_t)args,
                                                                         args,
                                                                         (BOOL)args,
                                                                         (PBYTE)(uintptr_t)args,
                                                                         args
                                                 );
                                             }
                                             uint32_t os2_Dos32WriteQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosWriteQueue((HQUEUE)args, args, args, (PVOID)(uintptr_t)args, args);
                                             }
                                             uint32_t os2_Dos32QueryQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosQueryQueue((HQUEUE)args, (PULONG)(uintptr_t)args);
                                             }
                                             uint32_t os2_Dos32PurgeQueue(CPU386_STATE *cpu) {
                                                 uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                 return os2_DosPurgeQueue((HQUEUE)args);
                                             }
                                             /* =========================================================================
                                              • * SUBSYSTEM INITIALIZATION - AUTONOMOUS BOOTSTRAP PIPELINE
                                              • ========================================================================= */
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
                                                     /* 16-bit NE Callgates (Official QUECALLS Ordinals) */
                                                     pfnRegister("QUECALLS", 9,  "DOSCREATEQUEUE", 10, os2_Dos16CreateQueue);
                                                     pfnRegister("QUECALLS", 10, "DOSOPENQUEUE",   12, os2_Dos16OpenQueue);
                                                     pfnRegister("QUECALLS", 11, "DOSCLOSEQUEUE",  2,  os2_Dos16CloseQueue);
                                                     pfnRegister("QUECALLS", 12, "DOSREADQUEUE",   24, os2_Dos16ReadQueue);
                                                     pfnRegister("QUECALLS", 13, "DOSWRITEQUEUE",  12, os2_Dos16WriteQueue);
                                                     pfnRegister("QUECALLS", 14, "DOSQUERYQUEUE",  6,  os2_Dos16QueryQueue);
                                                     pfnRegister("QUECALLS", 15, "DOSPURGEQUEUE",  2,  os2_Dos16PurgeQueue);
                                                     /* 32-bit LX Syscalls (Official QUECALLS Ordinals) */
                                                     pfnRegister32("QUECALLS", 9,  "DOSCREATEQUEUE", os2_Dos32CreateQueue);
                                                     pfnRegister32("QUECALLS", 10, "DOSOPENQUEUE",   os2_Dos32OpenQueue);
                                                     pfnRegister32("QUECALLS", 11, "DOSCLOSEQUEUE",  os2_Dos32CloseQueue);
                                                     pfnRegister32("QUECALLS", 12, "DOSREADQUEUE",   os2_Dos32ReadQueue);
                                                     pfnRegister32("QUECALLS", 13, "DOSWRITEQUEUE",  os2_Dos32WriteQueue);
                                                     pfnRegister32("QUECALLS", 14, "DOSQUERYQUEUE",  os2_Dos32QueryQueue);
                                                     pfnRegister32("QUECALLS", 15, "DOSPURGEQUEUE",  os2_Dos32PurgeQueue);
                                                     printf("[Quecalls] Autonomous 16/32-bit IPC Queue registration completed.\n");
                                                     fflush(stdout);
                                                 }
                                                 return TRUE;
                                             }
