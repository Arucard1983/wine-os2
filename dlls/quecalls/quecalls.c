/*
 *  quecalls.c - OS/2 16/32-bit IPC Queue Subsystem Simulation (Hybrid In-Process & NT Named Pipes)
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

/* Serial head using Named Pipe NT between process */
typedef struct _OS2_PIPE_MSG_HDR {
    ULONG pid;
    ULONG event_code;
    ULONG priority;
    ULONG cb_data;
} OS2_PIPE_MSG_HDR;
#pragma pack(pop)

/* =========================================================================
 * INTERNAL QUEUE ENGINE (Thread-Safe + NT Named Pipe IPC Bridge)
 * ========================================================================= */
#define MAX_OS2_QUEUES 64

typedef struct _OS2_QUEUE_NODE {
    ULONG                   pid;
    ULONG                   event_code;
    ULONG                   cb_data;
    PVOID                   pb_data;
    ULONG                   priority;
    bool                    owns_buffer; /* TRUE if locally created by NT drain */
    struct _OS2_QUEUE_NODE *next;
} OS2_QUEUE_NODE;

typedef struct {
    bool            in_use;
    bool            is_remote_client;
    HQUEUE          hq;
    ULONG           owner_pid;
    ULONG           flags;
    char            name[MAX_PATH];
    OS2_QUEUE_NODE *head;
    OS2_QUEUE_NODE *tail;
    ULONG           count;
    HANDLE          hEvent; /* Signaled when queue is non-empty */
    HANDLE          hPipe;  /* NT Named Pipe handle for cross-process IPC */
} OS2_QUEUE_OBJECT;

/* Build the NT pipe from OS/2 name (ex: "\QUEUES\TEST" -> "\\.\pipe\wineos2_que__QUEUES_TEST") */
static void que_build_nt_pipe_name(const char* os2_name, char* out_pipe, size_t out_sz) {
    char clean[MAX_PATH];
    size_t j = 0;
    for (size_t i = 0; os2_name[i] && j + 1 < sizeof(clean); i++) {
        char c = (char)toupper((unsigned char)os2_name[i]);
        if (c == '\\' || c == '/') c = '_';
        clean[j++] = c;
    }
    clean[j] = '\0';
    snprintf(out_pipe, out_sz, "\\\\.\\pipe\\wineos2_que_%s", clean);
}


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

/* Build the NT pipe from OS/2 name (ex: "\QUEUES\TEST" -> "\\.\pipe\wineos2_que_TEST") */
static void build_os2_queue_pipe_name(const char* os2_qname, char* out_pipe, size_t max_len) {
    char clean[MAX_PATH];
    size_t j = 0;
    for (size_t i = 0; os2_qname[i] && j + 1 < sizeof(clean); i++) {
        char c = (char)toupper((unsigned char)os2_qname[i]);
        if (c == '\\' || c == '/') c = '_';
        clean[j++] = c;
    }
    clean[j] = '\0';
    snprintf(out_pipe, max_len, "\\\\.\\pipe\\wineos2_que_%s", clean);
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

static void que_enqueue_node(OS2_QUEUE_OBJECT* q, OS2_QUEUE_NODE* node) {
    if ((q->flags & 0x03) == QUE_LIFO) {
        node->next = q->head;
        q->head = node;
        if (!q->tail) q->tail = node;
    } else {
        if (q->tail) q->tail->next = node;
        else q->head = node;
        q->tail = node;
    }
    q->count++;
    if (q->hEvent) SetEvent(q->hEvent);
}

/* Drain messages bwtween Named Pipe NT to local queue */
static void que_drain_nt_pipe(OS2_QUEUE_OBJECT* q) {
    if (!q || q->is_remote_client || !q->hPipe || q->hPipe == INVALID_HANDLE_VALUE) return;

    ConnectNamedPipe(q->hPipe, NULL);

    DWORD bytes_avail = 0;
    while (PeekNamedPipe(q->hPipe, NULL, 0, NULL, &bytes_avail, NULL) && bytes_avail >= sizeof(OS2_PIPE_MSG_HDR)) {
        BYTE* msg_buf = (BYTE*)HeapAlloc(GetProcessHeap(), 0, bytes_avail);
        if (!msg_buf) break;

        DWORD bytes_read = 0;
        if (ReadFile(q->hPipe, msg_buf, bytes_avail, &bytes_read, NULL) && bytes_read >= sizeof(OS2_PIPE_MSG_HDR)) {
            OS2_PIPE_MSG_HDR* hdr = (OS2_PIPE_MSG_HDR*)msg_buf;
            OS2_QUEUE_NODE* node = (OS2_QUEUE_NODE*)calloc(1, sizeof(OS2_QUEUE_NODE));
            if (node) {
                node->pid        = hdr->pid;
                node->event_code = hdr->event_code;
                node->priority   = hdr->priority;
                node->cb_data    = hdr->cb_data;

                if (hdr->cb_data > 0 && bytes_read >= sizeof(OS2_PIPE_MSG_HDR) + hdr->cb_data) {
                    node->pb_data = HeapAlloc(GetProcessHeap(), 0, hdr->cb_data);
                    if (node->pb_data) {
                        memcpy(node->pb_data, msg_buf + sizeof(OS2_PIPE_MSG_HDR), hdr->cb_data);
                        node->owns_buffer = true;
                    }
                }
                que_enqueue_node(q, node);
            }
        }
        HeapFree(GetProcessHeap(), 0, msg_buf);
        bytes_avail = 0;
    }
}

/* Convert a flat 32-bit pointer16:16 (while allocate a free LDT slot) */
static uint32_t que_flat_to_far16(void* flat_ptr, ULONG size) {
    if (!flat_ptr || !virtual_ldt) return 0;

    uintptr_t addr = (uintptr_t)flat_ptr;
    uint16_t sel = 0, off = 0;

    /* 1. Check if exist a free LDT slot to cover that adress */
    if (mode32to16(flat_ptr, &sel, &off)) {
        return ((uint32_t)sel << 16) | (uint32_t)off;
    }

    /* 2. Allocate a slot to the virtual_ldt (index 16..8191) */
    ULONG limit = (size == 0) ? 0xFFFF : ((size > 0x10000) ? 0xFFFF : (size - 1));
    for (int i = 16; i < 8192; i++) {
        if (virtual_ldt[i].base == 0 && virtual_ldt[i].limit == 0 && !virtual_ldt[i].present) {
            virtual_ldt[i].base    = (uint32_t)addr;
            virtual_ldt[i].limit   = limit;
            virtual_ldt[i].present = 1;
            virtual_ldt[i].type    = LDT_TYPE_SEGMENT;
            uint16_t new_sel = (uint16_t)((i << 3) | 0x0007);
            return ((uint32_t)new_sel << 16); /* Offset 0 */
        }
    }

    return 0;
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

    char pipe_name[MAX_PATH * 2];
    que_build_nt_pipe_name(pszName, pipe_name, sizeof(pipe_name));

    HANDLE hPipe = CreateNamedPipeA(
        pipe_name,
        PIPE_ACCESS_INBOUND,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT,
        PIPE_UNLIMITED_INSTANCES,
        65536,
        65536,
        0,
        NULL
    );

    if (hPipe == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_DUPLICATE;
    }

    OS2_QUEUE_OBJECT* q = &g_queues[slot];
    memset(q, 0, sizeof(OS2_QUEUE_OBJECT));
    q->in_use           = true;
    q->is_remote_client = false;
    q->hq               = g_next_hq++;
    q->owner_pid        = GetCurrentProcessId();
    q->flags            = flag;
    q->hEvent           = CreateEventA(NULL, TRUE, FALSE, NULL);
    q->hPipe            = hPipe;

    lstrcpynA(q->name, pszName, sizeof(q->name));
    for (int j = 0; q->name[j]; j++) q->name[j] = (char)toupper((unsigned char)q->name[j]);

    *phq = q->hq;
    RtlLeaveCriticalSection(&g_que_lock);

    printf("[QUECALLS] DosCreateQueue -> Name='%s' | Pipe='%s' | HQ=0x%lX\n", q->name, pipe_name, q->hq);
    fflush(stdout);
    return NO_ERROR;
}

/* DosOpenQueue (#10) */
APIRET CDECL os2_DosOpenQueue(PULONG ppid, PHQUEUE phq, const char* pszName) {
    if (!phq || !pszName) return 87;
    que_ensure_init();

    RtlEnterCriticalSection(&g_que_lock);

    /* 1. Try to find first on same process */
    OS2_QUEUE_OBJECT* q = que_find_by_name(pszName);
    if (q) {
        if (ppid) *ppid = q->owner_pid;
        *phq = q->hq;
        RtlLeaveCriticalSection(&g_que_lock);
        return NO_ERROR;
    }

    /* 2. If do not exist locally, open Named Pipe NT created by another process */
    char pipe_name[MAX_PATH * 2];
    que_build_nt_pipe_name(pszName, pipe_name, sizeof(pipe_name));

    HANDLE hClientPipe = CreateFileA(pipe_name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (hClientPipe == INVALID_HANDLE_VALUE) {
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_NAME_NOT_EXIST;
    }

    DWORD pipe_mode = PIPE_READMODE_MESSAGE;
    SetNamedPipeHandleState(hClientPipe, &pipe_mode, NULL, NULL);

    int slot = -1;
    for (int i = 0; i < MAX_OS2_QUEUES; i++) {
        if (!g_queues[i].in_use) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        CloseHandle(hClientPipe);
        RtlLeaveCriticalSection(&g_que_lock);
        return ERROR_QUE_NO_MEMORY;
    }
    OS2_QUEUE_OBJECT* proxy = &g_queues[slot];
    memset(proxy, 0, sizeof(OS2_QUEUE_OBJECT));
    proxy->in_use           = true;
    proxy->is_remote_client = true;
    proxy->hq               = g_next_hq++;
    proxy->owner_pid        = 0;
    proxy->hPipe            = hClientPipe;
    lstrcpynA(proxy->name, pszName, sizeof(proxy->name));
    for (int j = 0; proxy->name[j]; j++) proxy->name[j] = (char)toupper((unsigned char)proxy->name[j]);
    if (ppid) *ppid = proxy->owner_pid;
    *phq = proxy->hq;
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
            if (cur->owns_buffer && cur->pb_data) HeapFree(GetProcessHeap(), 0, cur->pb_data);
            free(cur);
            cur = nxt;
        }
        if (q->hEvent) CloseHandle(q->hEvent);
        if (q->hPipe && q->hPipe != INVALID_HANDLE_VALUE) {
            if (!q->is_remote_client) DisconnectNamedPipe(q->hPipe);
            CloseHandle(q->hPipe);
        }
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
    /* If it is an open remote queue using Pipe NT, send the serial message */
    if (q->is_remote_client) {
        if (!q->hPipe || q->hPipe == INVALID_HANDLE_VALUE) {
            RtlLeaveCriticalSection(&g_que_lock);
            return ERROR_QUE_INVALID_HANDLE;
        }
        SIZE_T total_sz = sizeof(OS2_PIPE_MSG_HDR) + (pbData ? cbData : 0);
        BYTE* pkt = (BYTE*)HeapAlloc(GetProcessHeap(), 0, total_sz);
        if (!pkt) {
            RtlLeaveCriticalSection(&g_que_lock);
            return ERROR_QUE_NO_MEMORY;
        }
        OS2_PIPE_MSG_HDR* hdr = (OS2_PIPE_MSG_HDR*)pkt;
        hdr->pid        = GetCurrentProcessId();
        hdr->event_code = request;
        hdr->priority   = priority;
        hdr->cb_data    = (pbData ? cbData : 0);
        if (hdr->cb_data > 0) {
            memcpy(pkt + sizeof(OS2_PIPE_MSG_HDR), pbData, hdr->cb_data);
        }
        DWORD written = 0;
        BOOL ok = WriteFile(q->hPipe, pkt, (DWORD)total_sz, &written, NULL);
        HeapFree(GetProcessHeap(), 0, pkt);
        RtlLeaveCriticalSection(&g_que_lock);
        return ok ? NO_ERROR : ERROR_QUE_INVALID_HANDLE;
    }
    /* Otherwise place directly (zero-copy in-process) */
     OS2_QUEUE_NODE* node = (OS2_QUEUE_NODE*)calloc(1, sizeof(OS2_QUEUE_NODE));
     if (!node) {
         RtlLeaveCriticalSection(&g_que_lock);
         return ERROR_QUE_NO_MEMORY;
      }
      node->pid         = GetCurrentProcessId();
      node->event_code  = request;
      node->cb_data     = cbData;
      node->pb_data     = pbData;
      node->priority    = priority;
      node->owns_buffer = false;
      que_enqueue_node(q, node);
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
        if (!q || q->is_remote_client) {
            RtlLeaveCriticalSection(&g_que_lock);
            return ERROR_QUE_INVALID_HANDLE;
        }
        que_drain_nt_pipe(q);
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
            WaitForSingleObject(hWaitEvt, 10); /* Short Poll to catch data from Pipe NT */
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
    que_drain_nt_pipe(q);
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
    que_drain_nt_pipe(q);
    OS2_QUEUE_NODE* cur = q->head;
    while (cur) {
        OS2_QUEUE_NODE* nxt = cur->next;
        if (cur->owns_buffer && cur->pb_data) HeapFree(GetProcessHeap(), 0, cur->pb_data);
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

/* DosPeekQueue (#16) - Read next element without removing from queue */
APIRET CDECL os2_DosPeekQueue(HQUEUE hq, PREQUESTDATA32 pRequest, PULONG pcbData,
                              PVOID *ppbuf, PULONG pElement, BOOL fWait, PBYTE pPriority, ULONG hsem) {
    if (!pRequest || !pcbData || !ppbuf || !pElement) return 87;
    que_ensure_init();
    while (1) {
        RtlEnterCriticalSection(&g_que_lock);
        OS2_QUEUE_OBJECT* q = que_find_by_handle(hq);
        if (!q || q->is_remote_client) {
            RtlLeaveCriticalSection(&g_que_lock);
            return ERROR_QUE_INVALID_HANDLE;
        }
        que_drain_nt_pipe(q);
        if (q->head != NULL) {
            OS2_QUEUE_NODE* node = q->head;
            pRequest->pid    = node->pid;
            pRequest->ulData = node->event_code;
            *pcbData         = node->cb_data;
            *ppbuf           = node->pb_data;
            *pElement        = 0;
            if (pPriority) *pPriority = (BYTE)node->priority;
            RtlLeaveCriticalSection(&g_que_lock);
            return NO_ERROR;
        }
        HANDLE hWaitEvt = q->hEvent;
        RtlLeaveCriticalSection(&g_que_lock);
        if (fWait == DCWW_NOWAIT) {
            return ERROR_QUE_EMPTY;
        }
        if (hWaitEvt) {
            WaitForSingleObject(hWaitEvt, 10);
        } else {
            Sleep(1);
        }
    }
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - Pascal Stack Marshalling)
 * ========================================================================= */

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

uint16_t os2_Dos16CloseQueue(CPU286_Context* ctx) {
    uint16_t hq = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_DosCloseQueue((HQUEUE)hq);
}

uint16_t os2_Dos16WriteQueue(CPU286_Context* ctx) {
    uint16_t hq       = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t req      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t cbData   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t data_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t data_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t prio     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    que_ensure_init();
    RtlEnterCriticalSection(&g_que_lock);
    OS2_QUEUE_OBJECT* q = que_find_by_handle((HQUEUE)hq);
    bool is_remote = (q && q->is_remote_client);
    RtlLeaveCriticalSection(&g_que_lock);

    /* Se for fila remota via Pipe NT, converte 16:16 -> flat para copiar os bytes reais */
    if (is_remote) {
        void* flat_data = (data_sel != 0 && cbData > 0) ? mode16to32(data_sel, data_off) : NULL;
        return (uint16_t)os2_DosWriteQueue((HQUEUE)hq, (ULONG)req, (ULONG)cbData, flat_data, (ULONG)(prio & 0xFF));
    }

    /* Se for in-process, preserva o ponteiro 16:16 original */
    uint32_t far_ptr = ((uint32_t)data_sel << 16) | data_off;
    return (uint16_t)os2_DosWriteQueue((HQUEUE)hq, (ULONG)req, (ULONG)cbData, (PVOID)(uintptr_t)far_ptr, (ULONG)(prio & 0xFF));
}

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

        if (pbuf32 && cb32 > 0) {
            uint32_t mapped16 = que_flat_to_far16(pbuf32, cb32);
            *host_pbuf = mapped16 ? mapped16 : (uint32_t)(uintptr_t)pbuf32;
        } else {
            *host_pbuf = (uint32_t)(uintptr_t)pbuf32;
        }

        if (host_prio) *host_prio = prio8;
    }
    return (uint16_t)rc;
}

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

uint16_t os2_Dos16PurgeQueue(CPU286_Context* ctx) {
    uint16_t hq = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_DosPurgeQueue((HQUEUE)hq);
}

uint16_t os2_Dos16PeekQueue(CPU286_Context* ctx) {
    uint16_t hq        = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 24);
    uint16_t req_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
    uint16_t req_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
    uint16_t cb_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t cb_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t elem_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t elem_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t fWait     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t prio_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t prio_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hsem      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    PREQUESTDATA16 host_req = (PREQUESTDATA16)mode16to32(req_sel, req_off);
    uint16_t* host_cb       = (uint16_t*)mode16to32(cb_sel, cb_off);
    uint32_t* host_pbuf     = (uint32_t*)mode16to32(buf_sel, buf_off);
    uint16_t* host_elem     = (uint16_t*)mode16to32(elem_sel, elem_off);
    BYTE* host_prio         = prio_sel ? (BYTE*)mode16to32(prio_sel, prio_off) : NULL;
    if (!host_req || !host_cb || !host_pbuf || !host_elem) return 87;

    REQUESTDATA32 req32 = {0};
    ULONG cb32 = 0;
    PVOID pbuf32 = NULL;
    ULONG elem32 = (ULONG)*host_elem;
    BYTE prio8 = 0;

    APIRET rc = os2_DosPeekQueue((HQUEUE)hq, &req32, &cb32, &pbuf32, &elem32, (BOOL)(fWait & 0xFF), &prio8, (ULONG)hsem);
    if (rc == NO_ERROR) {
        host_req->pid    = (USHORT)req32.pid;
        host_req->ulData = (USHORT)req32.ulData;
        *host_cb         = (uint16_t)cb32;

        if (pbuf32 && cb32 > 0) {
            uint32_t mapped16 = que_flat_to_far16(pbuf32, cb32);
            *host_pbuf = mapped16 ? mapped16 : (uint32_t)(uintptr_t)pbuf32;
        } else {
            *host_pbuf = (uint32_t)(uintptr_t)pbuf32;
        }

        if (host_prio) *host_prio = prio8;
    }
    return (uint16_t)rc;
}


/* =========================================================================
 • 32-BIT EMULATED CORES (LX Subsystem - _System Stack Marshalling)            *
 • ========================================================================= */

uint32_t os2_Dos32CreateQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCreateQueue((PHQUEUE)(uintptr_t)args[0], args[1], (const char *)(uintptr_t)args[2]);
}

uint32_t os2_Dos32OpenQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosOpenQueue((PULONG)(uintptr_t)args[0], (PHQUEUE)(uintptr_t)args[1], (const char *)(uintptr_t)args[2]);
}

uint32_t os2_Dos32CloseQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCloseQueue((HQUEUE)args[0]);
}

uint32_t os2_Dos32ReadQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosReadQueue(
        (HQUEUE)args[0],
        (PREQUESTDATA32)(uintptr_t)args[1],
        (PULONG)(uintptr_t)args[2],
        (PVOID *)(uintptr_t)args[3],
        args[4],
        (BOOL)args[5],
        (PBYTE)(uintptr_t)args[6],
        args[7]
    );
}

uint32_t os2_Dos32WriteQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosWriteQueue((HQUEUE)args[0], args[1], args[2], (PVOID)(uintptr_t)args[3], args[4]);
}

uint32_t os2_Dos32QueryQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryQueue((HQUEUE)args[0], (PULONG)(uintptr_t)args[1]);
}

uint32_t os2_Dos32PurgeQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosPurgeQueue((HQUEUE)args[0]);
}

uint32_t os2_Dos32PeekQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosPeekQueue(
        (HQUEUE)args[0],
        (PREQUESTDATA32)(uintptr_t)args[1],
        (PULONG)(uintptr_t)args[2],
        (PVOID *)(uintptr_t)args[3],
        (PULONG)(uintptr_t)args[4],
        (BOOL)args[5],
        (PBYTE)(uintptr_t)args[6],
        args[7]
    );
}


/* =========================================================================
 • SUBSYSTEM INITIALIZATION - AUTONOMOUS BOOTSTRAP PIPELINE                    *
 • ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_register_callgate pfnRegister;
        PFN_wineos2_get_ldt_ptr pfnGetLdt;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
        PFN_wineos2_register_syscall32 pfnRegister32;DisableThreadLibraryCalls(hinstDLL);
        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;pfnGetLdt = (PFN_wineos2_get_ldt_ptr)GetProcAddress(hCore, "wineos2_get_ldt_ptr");
        if (pfnGetLdt) virtual_ldt = (OS2_LDT_ENTRY*)pfnGetLdt();pfnRegister = (PFN_wineos2_register_callgate)GetProcAddress(hCore, "wineos2_register_callgate");
        if (!pfnRegister) return FALSE;pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        /* 16-bit NE Callgates (Official QUECALLS Ordinals) */
        pfnRegister("QUECALLS", 9,  "DOSCREATEQUEUE", 10, os2_Dos16CreateQueue);
        pfnRegister("QUECALLS", 10, "DOSOPENQUEUE",   12, os2_Dos16OpenQueue);
        pfnRegister("QUECALLS", 11, "DOSCLOSEQUEUE",  2,  os2_Dos16CloseQueue);
        pfnRegister("QUECALLS", 12, "DOSREADQUEUE",   24, os2_Dos16ReadQueue);
        pfnRegister("QUECALLS", 13, "DOSWRITEQUEUE",  12, os2_Dos16WriteQueue);
        pfnRegister("QUECALLS", 14, "DOSQUERYQUEUE",  6,  os2_Dos16QueryQueue);
        pfnRegister("QUECALLS", 15, "DOSPURGEQUEUE",  2,  os2_Dos16PurgeQueue);
        pfnRegister("QUECALLS", 16, "DOSPEEKQUEUE",   26, os2_Dos16PeekQueue);

        /* 32-bit LX Syscalls (Official QUECALLS Ordinals) */
        pfnRegister32("QUECALLS", 9,  "DOSCREATEQUEUE", os2_Dos32CreateQueue);
        pfnRegister32("QUECALLS", 10, "DOSOPENQUEUE",   os2_Dos32OpenQueue);
        pfnRegister32("QUECALLS", 11, "DOSCLOSEQUEUE",  os2_Dos32CloseQueue);
        pfnRegister32("QUECALLS", 12, "DOSREADQUEUE",   os2_Dos32ReadQueue);
        pfnRegister32("QUECALLS", 13, "DOSWRITEQUEUE",  os2_Dos32WriteQueue);
        pfnRegister32("QUECALLS", 14, "DOSQUERYQUEUE",  os2_Dos32QueryQueue);
        pfnRegister32("QUECALLS", 15, "DOSPURGEQUEUE",  os2_Dos32PurgeQueue);
        pfnRegister32("QUECALLS", 16, "DOSPEEKQUEUE",   os2_Dos32PeekQueue);

        printf("[Quecalls] Autonomous 16/32-bit IPC Queue + NT Pipe registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}
