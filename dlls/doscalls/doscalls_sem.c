/*
 *  dos_sem.c - OS/2 16/32-bit Semaphores (Event, Mutex, MuxWait & 16-bit RAM Sem)
 *  Routed through NTDLL for Wine-OS/2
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
 * OS/2 SEMAPHORE CONSTANTS & ERROR CODES
 * ========================================================================= */
#ifndef NO_ERROR
#define NO_ERROR                    0
#endif
#define ERROR_INVALID_HANDLE        6
#define ERROR_NOT_ENOUGH_MEMORY     8
#define ERROR_INVALID_PARAMETER     87
#define ERROR_SEM_OWNER_DIED        105
#define ERROR_SEM_NOT_FOUND         187
#define ERROR_TOO_MANY_HANDLES      291
#define ERROR_DUPLICATE_NAME        295
#define ERROR_ALREADY_POSTED        299
#define ERROR_ALREADY_RESET         300
#define ERROR_SEM_BUSY              301
#define ERROR_NOT_OWNER             288
#define ERROR_SEM_TIMEOUT           640

#define SEM_INDEFINITE_WAIT         0xFFFFFFFFU

/* MuxWait flags & structures */
#define DCMW_WAIT_ANY               0x0002
#define DCMW_WAIT_ALL               0x0004
#define MAX_MUXWAIT_RECORDS         64

/* =========================================================================
 * INTERNAL HANDLE REGISTRY (Maps OS/2 HEV/HMTX/HMUX <-> NT Handles)
 * ========================================================================= */
#define MAX_OS2_SEMS        512
#define OS2_SEM_MAGIC_BASE  0x20000000U

typedef enum {
    SEM_TYPE_NONE = 0,
    SEM_TYPE_EVENT,
    SEM_TYPE_MUTEX,
    SEM_TYPE_MUXWAIT
} OS2_SEM_KIND;

typedef struct {
    bool         in_use;
    OS2_SEM_KIND kind;
    ULONG        os2_handle;
    HANDLE       nt_handle;
    char         name[MAX_PATH];
    ULONG        ref_count;

    /* Event specific */
    LONG         post_count;

    /* Mutex specific */
    ULONG        owner_tid;
    ULONG        request_count;

    /* MuxWait specific */
    ULONG        mux_flags;
    ULONG        mux_count;
    SEMRECORD    mux_records[MAX_MUXWAIT_RECORDS];
} OS2_SEM_ENTRY;

static OS2_SEM_ENTRY g_sem_table[MAX_OS2_SEMS];
static RTL_CRITICAL_SECTION g_sem_lock;
static bool g_sem_subsys_init = false;

static void os2_sem_ensure_init(void) {
    if (!g_sem_subsys_init) {
        RtlInitializeCriticalSection(&g_sem_lock);
        memset(g_sem_table, 0, sizeof(g_sem_table));
        g_sem_subsys_init = true;
    }
}

static OS2_SEM_ENTRY* os2_sem_alloc_slot(OS2_SEM_KIND kind, const char *pszName) {
    os2_sem_ensure_init();
    RtlEnterCriticalSection(&g_sem_lock);

    /* Check duplicate name if named */
    if (pszName && pszName[0] != '\0') {
        for (int i = 0; i < MAX_OS2_SEMS; i++) {
            if (g_sem_table[i].in_use && _stricmp(g_sem_table[i].name, pszName) == 0) {
                RtlLeaveCriticalSection(&g_sem_lock);
                return NULL; /* Caller treats NULL on named alloc as ERROR_DUPLICATE_NAME */
            }
        }
    }

    for (int i = 0; i < MAX_OS2_SEMS; i++) {
        if (!g_sem_table[i].in_use) {
            memset(&g_sem_table[i], 0, sizeof(OS2_SEM_ENTRY));
            g_sem_table[i].in_use     = true;
            g_sem_table[i].kind       = kind;
            g_sem_table[i].os2_handle = OS2_SEM_MAGIC_BASE | (ULONG)(i + 1);
            g_sem_table[i].ref_count  = 1;
            if (pszName) {
                lstrcpynA(g_sem_table[i].name, pszName, sizeof(g_sem_table[i].name));
            }
            RtlLeaveCriticalSection(&g_sem_lock);
            return &g_sem_table[i];
        }
    }

    RtlLeaveCriticalSection(&g_sem_lock);
    return NULL;
}

static OS2_SEM_ENTRY* os2_sem_lookup(ULONG handle, OS2_SEM_KIND expected_kind) {
    os2_sem_ensure_init();
    if ((handle & 0xF0000000U) != OS2_SEM_MAGIC_BASE) return NULL;
    uint32_t idx = (handle & 0x0FFFFFFFU) - 1;
    if (idx >= MAX_OS2_SEMS) return NULL;

    OS2_SEM_ENTRY *entry = &g_sem_table[idx];
    if (!entry->in_use || entry->os2_handle != handle) return NULL;
    if (expected_kind != SEM_TYPE_NONE && entry->kind != expected_kind) return NULL;
    return entry;
}

static OS2_SEM_ENTRY* os2_sem_lookup_by_name(const char *pszName, OS2_SEM_KIND expected_kind) {
    if (!pszName || pszName[0] == '\0') return NULL;
    os2_sem_ensure_init();
    RtlEnterCriticalSection(&g_sem_lock);

    OS2_SEM_ENTRY *found = NULL;
    for (int i = 0; i < MAX_OS2_SEMS; i++) {
        if (g_sem_table[i].in_use &&
            g_sem_table[i].kind == expected_kind &&
            _stricmp(g_sem_table[i].name, pszName) == 0) {
            g_sem_table[i].ref_count++;
            found = &g_sem_table[i];
            break;
        }
    }

    RtlLeaveCriticalSection(&g_sem_lock);
    return found;
}

static LARGE_INTEGER* os2_timeout_to_nt(ULONG ulTimeout, LARGE_INTEGER *li) {
    if (ulTimeout == SEM_INDEFINITE_WAIT) {
        return NULL; /* Infinite wait in NTAPI */
    }
    /* Relative timeout in 100ns units (negative) */
    li->QuadPart = -(LONGLONG)ulTimeout * 10000LL;
    return li;
}

/* =========================================================================
 * 1. 32-BIT EVENT SEMAPHORES (HEV)
 * ========================================================================= */

/* DosCreateEventSem (#324) */
APIRET CDECL os2_DosCreateEventSem(PCSZ pszName, PULONG phev, ULONG flAttr, BOOL32 fState) {
    if (!phev) return ERROR_INVALID_PARAMETER;

    OS2_SEM_ENTRY *entry = os2_sem_alloc_slot(SEM_TYPE_EVENT, (const char*)pszName);
    if (!entry) {
        return (pszName && pszName[0]) ? ERROR_DUPLICATE_NAME : ERROR_TOO_MANY_HANDLES;
    }

    HANDLE hEvent = NULL;
    /* OS/2 Event Semaphores are always manual-reset (NotificationEvent) */
    NTSTATUS status = NtCreateEvent(
        &hEvent,
        EVENT_ALL_ACCESS,
        NULL,
        NotificationEvent,
        fState ? TRUE : FALSE
    );

    if (status != STATUS_SUCCESS || !hEvent) {
        entry->in_use = false;
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    entry->nt_handle  = hEvent;
    entry->post_count = fState ? 1 : 0;
    *phev = entry->os2_handle;
    return NO_ERROR;
}

/* DosOpenEventSem (#325) */
APIRET CDECL os2_DosOpenEventSem(PCSZ pszName, PULONG phev) {
    if (!phev) return ERROR_INVALID_PARAMETER;

    if (*phev != 0) {
        OS2_SEM_ENTRY *entry = os2_sem_lookup(*phev, SEM_TYPE_EVENT);
        if (!entry) return ERROR_INVALID_HANDLE;
        InterlockedIncrement((LONG*)&entry->ref_count);
        return NO_ERROR;
    }

    OS2_SEM_ENTRY *entry = os2_sem_lookup_by_name((const char*)pszName, SEM_TYPE_EVENT);
    if (!entry) return ERROR_SEM_NOT_FOUND;

    *phev = entry->os2_handle;
    return NO_ERROR;
}

/* DosCloseEventSem (#326) */
APIRET CDECL os2_DosCloseEventSem(ULONG hev) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hev, SEM_TYPE_EVENT);
    if (!entry) return ERROR_INVALID_HANDLE;

    RtlEnterCriticalSection(&g_sem_lock);
    if (--entry->ref_count == 0) {
        if (entry->nt_handle) NtClose(entry->nt_handle);
        entry->in_use = false;
    }
    RtlLeaveCriticalSection(&g_sem_lock);
    return NO_ERROR;
}

/* DosResetEventSem (#327) */
APIRET CDECL os2_DosResetEventSem(ULONG hev, PULONG pulPostCt) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hev, SEM_TYPE_EVENT);
    if (!entry) return ERROR_INVALID_HANDLE;

    LONG prev = InterlockedExchange(&entry->post_count, 0);
    if (pulPostCt) *pulPostCt = (ULONG)prev;

    NtResetEvent(entry->nt_handle, NULL);
    return (prev == 0) ? ERROR_ALREADY_RESET : NO_ERROR;
}

/* DosPostEventSem (#328) */
APIRET CDECL os2_DosPostEventSem(ULONG hev) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hev, SEM_TYPE_EVENT);
    if (!entry) return ERROR_INVALID_HANDLE;

    LONG prev = InterlockedIncrement(&entry->post_count) - 1;
    NtSetEvent(entry->nt_handle, NULL);
    return (prev > 0) ? ERROR_ALREADY_POSTED : NO_ERROR;
}

/* DosWaitEventSem (#329) */
APIRET CDECL os2_DosWaitEventSem(ULONG hev, ULONG ulTimeout) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hev, SEM_TYPE_EVENT);
    if (!entry) return ERROR_INVALID_HANDLE;

    LARGE_INTEGER li;
    NTSTATUS status = NtWaitForSingleObject(entry->nt_handle, FALSE, os2_timeout_to_nt(ulTimeout, &li));
    if (status == STATUS_SUCCESS) return NO_ERROR;
    if (status == STATUS_TIMEOUT) return ERROR_SEM_TIMEOUT;
    return ERROR_INVALID_HANDLE;
}

/* DosQueryEventSem (#330) */
APIRET CDECL os2_DosQueryEventSem(ULONG hev, PULONG pulPostCt) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hev, SEM_TYPE_EVENT);
    if (!entry || !pulPostCt) return ERROR_INVALID_HANDLE;

    *pulPostCt = (ULONG)entry->post_count;
    return NO_ERROR;
}

/* =========================================================================
 * 2. 32-BIT MUTEX SEMAPHORES (HMTX)
 * ========================================================================= */

/* DosCreateMutexSem (#331) */
APIRET CDECL os2_DosCreateMutexSem(PCSZ pszName, PULONG phmtx, ULONG flAttr, BOOL32 fState) {
    if (!phmtx) return ERROR_INVALID_PARAMETER;

    OS2_SEM_ENTRY *entry = os2_sem_alloc_slot(SEM_TYPE_MUTEX, (const char*)pszName);
    if (!entry) {
        return (pszName && pszName[0]) ? ERROR_DUPLICATE_NAME : ERROR_TOO_MANY_HANDLES;
    }

    HANDLE hMutant = NULL;
    NTSTATUS status = NtCreateMutant(
        &hMutant,
        MUTANT_ALL_ACCESS,
        NULL,
        fState ? TRUE : FALSE
    );

    if (status != STATUS_SUCCESS || !hMutant) {
        entry->in_use = false;
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    entry->nt_handle = hMutant;
    if (fState) {
        entry->owner_tid     = (ULONG)(uintptr_t)GetCurrentThreadId();
        entry->request_count = 1;
    }
    *phmtx = entry->os2_handle;
    return NO_ERROR;
}

/* DosOpenMutexSem (#332) */
APIRET CDECL os2_DosOpenMutexSem(PCSZ pszName, PULONG phmtx) {
    OS2_SEM_ENTRY *entry = NULL;

    if (!phmtx) return ERROR_INVALID_PARAMETER;

    if (*phmtx != 0) {
        entry = os2_sem_lookup(*phmtx, SEM_TYPE_MUTEX);
        if (!entry) return ERROR_INVALID_HANDLE;
        InterlockedIncrement((LONG*)&entry->ref_count);
        return NO_ERROR;
    }

    entry = os2_sem_lookup_by_name((const char*)pszName, SEM_TYPE_MUTEX);
    if (!entry) return ERROR_SEM_NOT_FOUND;

    *phmtx = entry->os2_handle;
    return NO_ERROR;
}


/* DosCloseMutexSem (#333) */
APIRET CDECL os2_DosCloseMutexSem(ULONG hmtx) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmtx, SEM_TYPE_MUTEX);
    if (!entry) return ERROR_INVALID_HANDLE;
    RtlEnterCriticalSection(&g_sem_lock);
    if (--entry->ref_count == 0) {
        if (entry->nt_handle) NtClose(entry->nt_handle);
        entry->in_use = false;
    }
    RtlLeaveCriticalSection(&g_sem_lock);
    return NO_ERROR;
}

/* DosRequestMutexSem (#334) */
APIRET CDECL os2_DosRequestMutexSem(ULONG hmtx, ULONG ulTimeout) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmtx, SEM_TYPE_MUTEX);
    if (!entry) return ERROR_INVALID_HANDLE;
    LARGE_INTEGER li;
    NTSTATUS status = NtWaitForSingleObject(entry->nt_handle, FALSE, os2_timeout_to_nt(ulTimeout, &li));
    if (status == STATUS_SUCCESS || status == STATUS_ABANDONED_WAIT_0) {
        entry->owner_tid = (ULONG)(uintptr_t)GetCurrentThreadId();
        entry->request_count++;
        return (status == STATUS_ABANDONED_WAIT_0) ? ERROR_SEM_OWNER_DIED : NO_ERROR;
    }
    if (status == STATUS_TIMEOUT) return ERROR_SEM_TIMEOUT;
    return ERROR_INVALID_HANDLE;
}

/* DosReleaseMutexSem (#335) */
APIRET CDECL os2_DosReleaseMutexSem(ULONG hmtx) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmtx, SEM_TYPE_MUTEX);
    if (!entry) return ERROR_INVALID_HANDLE;
    if (entry->request_count > 0) {
        entry->request_count--;
        if (entry->request_count == 0) entry->owner_tid = 0;
    }
    NTSTATUS status = NtReleaseMutant(entry->nt_handle, NULL);
    return (status == STATUS_SUCCESS) ? NO_ERROR : ERROR_NOT_OWNER;
}

/* DosQueryMutexSem (#336) */
APIRET CDECL os2_DosQueryMutexSem(ULONG hmtx, PULONG ppid, PULONG ptid, PULONG pulCount) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmtx, SEM_TYPE_MUTEX);
    if (!entry) return ERROR_INVALID_HANDLE;
    if (ppid)     *ppid     = (entry->owner_tid != 0) ? (ULONG)GetCurrentProcessId() : 0;
    if (ptid)     *ptid     = entry->owner_tid;
    if (pulCount) *pulCount = entry->request_count;
    return NO_ERROR;
}

/* =========================================================================
 •                               *
 3. 32-BIT MUXWAIT SEMAPHORES (HMUX)
 • ========================================================================= */
/* DosCreateMuxWaitSem (#337) */
APIRET CDECL os2_DosCreateMuxWaitSem(PCSZ pszName, PULONG phmux, ULONG cSemRec, PSEMRECORD pSemRec, ULONG flAttr) {
    OS2_SEM_ENTRY *entry = NULL;

    if (!phmux || cSemRec > MAX_MUXWAIT_RECORDS || (cSemRec > 0 && !pSemRec)) {
        return ERROR_INVALID_PARAMETER;
    }

    entry = os2_sem_alloc_slot(SEM_TYPE_MUXWAIT, (const char*)pszName);
    if (!entry) {
        return (pszName && *pszName) ? ERROR_DUPLICATE_NAME : ERROR_TOO_MANY_HANDLES;
    }

    entry->mux_flags = flAttr;
    entry->mux_count = cSemRec;
    if (cSemRec > 0) {
        memcpy(entry->mux_records, pSemRec, cSemRec * sizeof(SEMRECORD));
    }

    *phmux = entry->os2_handle;
    return NO_ERROR;
}

/* DosCloseMuxWaitSem (#339) */
APIRET CDECL os2_DosCloseMuxWaitSem(ULONG hmux) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmux, SEM_TYPE_MUXWAIT);
    if (!entry) return ERROR_INVALID_HANDLE;
    RtlEnterCriticalSection(&g_sem_lock);
    if (--entry->ref_count == 0) {
        entry->in_use = false;
    }
    RtlLeaveCriticalSection(&g_sem_lock);
    return NO_ERROR;
}

/* DosWaitMuxWaitSem (#340) */
APIRET CDECL os2_DosWaitMuxWaitSem(ULONG hmux, ULONG ulTimeout, PULONG pulUser) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmux, SEM_TYPE_MUXWAIT);
    if (!entry) return ERROR_INVALID_HANDLE;
    HANDLE nt_handles[MAX_MUXWAIT_RECORDS];
    ULONG count = entry->mux_count;
    if (count == 0) return ERROR_INVALID_PARAMETER;
    for (ULONG i = 0; i < count; i++) {
        OS2_SEM_ENTRY *sub = os2_sem_lookup(entry->mux_records[i].hsemCur, SEM_TYPE_NONE);
        if (!sub || !sub->nt_handle) return ERROR_INVALID_HANDLE;
        nt_handles[i] = sub->nt_handle;
    }
    BOOLEAN wait_type = (entry->mux_flags & DCMW_WAIT_ALL) ? WaitAll : WaitAny;
    LARGE_INTEGER li;
    NTSTATUS status = NtWaitForMultipleObjects(
        (CHAR)count,
                                               nt_handles,
                                               wait_type,
                                               FALSE,
                                               os2_timeout_to_nt(ulTimeout, &li)
    );
    if (status >= STATUS_WAIT_0 && status < (NTSTATUS)(STATUS_WAIT_0 + count)) {
        ULONG idx = (ULONG)(status - STATUS_WAIT_0);
        if (pulUser) *pulUser = entry->mux_records[idx].ulUser;
        return NO_ERROR;
    }
    if (status >= STATUS_ABANDONED_WAIT_0 && status < (NTSTATUS)(STATUS_ABANDONED_WAIT_0 + count)) {
        ULONG idx = (ULONG)(status - STATUS_ABANDONED_WAIT_0);
        if (pulUser) *pulUser = entry->mux_records[idx].ulUser;
        return ERROR_SEM_OWNER_DIED;
    }
    if (status == STATUS_TIMEOUT) return ERROR_SEM_TIMEOUT;
    return ERROR_INVALID_HANDLE;
}

/* DosAddMuxWaitSem (#341) */
APIRET CDECL os2_DosAddMuxWaitSem(ULONG hmux, PSEMRECORD pSemRec) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmux, SEM_TYPE_MUXWAIT);
    if (!entry || !pSemRec) return ERROR_INVALID_HANDLE;
    RtlEnterCriticalSection(&g_sem_lock);
    if (entry->mux_count >= MAX_MUXWAIT_RECORDS) {
        RtlLeaveCriticalSection(&g_sem_lock);
        return ERROR_TOO_MANY_HANDLES;
    }
    entry->mux_records[entry->mux_count++] = *pSemRec;
    RtlLeaveCriticalSection(&g_sem_lock);
    return NO_ERROR;
}

/* DosDeleteMuxWaitSem (#342) */
APIRET CDECL os2_DosDeleteMuxWaitSem(ULONG hmux, ULONG hsem) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmux, SEM_TYPE_MUXWAIT);
    if (!entry) return ERROR_INVALID_HANDLE;
    RtlEnterCriticalSection(&g_sem_lock);
    for (ULONG i = 0; i < entry->mux_count; i++) {
        if (entry->mux_records[i].hsemCur == hsem) {
            for (ULONG j = i; j + 1 < entry->mux_count; j++) {
                entry->mux_records[j] = entry->mux_records[j + 1];
            }
            entry->mux_count--;
            RtlLeaveCriticalSection(&g_sem_lock);
            return NO_ERROR;
        }
    }
    RtlLeaveCriticalSection(&g_sem_lock);
    return ERROR_INVALID_HANDLE;
}

/* DosOpenMuxWaitSem (#338) */
APIRET CDECL os2_DosOpenMuxWaitSem(PCSZ pszName, PULONG phmux) {
    if (!phmux) return ERROR_INVALID_PARAMETER;

    if (*phmux != 0) {
        OS2_SEM_ENTRY *entry = os2_sem_lookup(*phmux, SEM_TYPE_MUXWAIT);
        if (!entry) return ERROR_INVALID_HANDLE;
        InterlockedIncrement((LONG*)&entry->ref_count);
        return NO_ERROR;
    }

    OS2_SEM_ENTRY *entry = os2_sem_lookup_by_name((const char*)pszName, SEM_TYPE_MUXWAIT);
    if (!entry) return ERROR_SEM_NOT_FOUND;

    *phmux = entry->os2_handle;
    return NO_ERROR;
}

/* DosQueryMuxWaitSem (#343) */
APIRET CDECL os2_DosQueryMuxWaitSem(ULONG hmux, PULONG pcSemRec, PSEMRECORD pSemRec, PULONG pflAttr) {
    OS2_SEM_ENTRY *entry = os2_sem_lookup(hmux, SEM_TYPE_MUXWAIT);
    if (!entry || !pcSemRec || !pflAttr) return ERROR_INVALID_HANDLE;

    RtlEnterCriticalSection(&g_sem_lock);
    ULONG avail = *pcSemRec;
    *pcSemRec = entry->mux_count;
    *pflAttr  = entry->mux_flags;

    if (pSemRec && avail < entry->mux_count) {
        RtlLeaveCriticalSection(&g_sem_lock);
        return 111; /* ERROR_BUFFER_OVERFLOW */
    }

    if (pSemRec && entry->mux_count > 0) {
        memcpy(pSemRec, entry->mux_records, entry->mux_count * sizeof(SEMRECORD));
    }
    RtlLeaveCriticalSection(&g_sem_lock);
    return NO_ERROR;
}


/* =========================================================================
 •                                                                             *
 4. 32-BIT SYSCALL THUNK WRAPPERS (_System Stack Layout)
 • ========================================================================= */

uint32_t os2_Dos32CreateEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCreateEventSem((PCSZ)(uintptr_t)args[0], (PULONG)(uintptr_t)args[1], args[2], args[3]);
}
uint32_t os2_Dos32OpenEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosOpenEventSem((PCSZ)(uintptr_t)args[0], (PULONG)(uintptr_t)args[1]);
}
uint32_t os2_Dos32CloseEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCloseEventSem(args[0]);
}
uint32_t os2_Dos32ResetEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosResetEventSem(args[0], (PULONG)(uintptr_t)args[1]);
}
uint32_t os2_Dos32PostEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosPostEventSem(args[0]);
}
uint32_t os2_Dos32WaitEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosWaitEventSem(args[0], args[1]);
}
uint32_t os2_Dos32QueryEventSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryEventSem(args[0], (PULONG)(uintptr_t)args[1]);
}
uint32_t os2_Dos32CreateMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCreateMutexSem((PCSZ)(uintptr_t)args[0], (PULONG)(uintptr_t)args[1], args[2], args[3]);
}
uint32_t os2_Dos32OpenMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosOpenMutexSem((PCSZ)(uintptr_t)args[0], (PULONG)(uintptr_t)args[1]);
}
uint32_t os2_Dos32CloseMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCloseMutexSem(args[0]);
}
uint32_t os2_Dos32RequestMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosRequestMutexSem(args[0], args[1]);
}
uint32_t os2_Dos32ReleaseMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosReleaseMutexSem(args[0]);
}
uint32_t os2_Dos32QueryMutexSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryMutexSem(args[0], (PULONG)(uintptr_t)args[1], (PULONG)(uintptr_t)args[2], (PULONG)(uintptr_t)args[3]);
}
uint32_t os2_Dos32CreateMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCreateMuxWaitSem((PCSZ)(uintptr_t)args[0], (PULONG)(uintptr_t)args[1], args[2], (PSEMRECORD)(uintptr_t)args[3], args[4]);
}
uint32_t os2_Dos32CloseMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCloseMuxWaitSem(args[0]);
}
uint32_t os2_Dos32WaitMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosWaitMuxWaitSem(args[0], args[1], (PULONG)(uintptr_t)args[2]);
}
uint32_t os2_Dos32AddMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosAddMuxWaitSem(args[0], (PSEMRECORD)(uintptr_t)args[1]);
}
uint32_t os2_Dos32DeleteMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosDeleteMuxWaitSem(args[0], args[1]);
}

uint32_t os2_Dos32OpenMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosOpenMuxWaitSem((PCSZ)(uintptr_t)args, (PULONG)(uintptr_t)args);
}

uint32_t os2_Dos32QueryMuxWaitSem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryMuxWaitSem(
        args,                          /* hmux */
        (PULONG)(uintptr_t)args,       /* pcSemRec */
                                  (PSEMRECORD)(uintptr_t)args,   /* pSemRec */
                                  (PULONG)(uintptr_t)args        /* pflAttr */
    );
}


/* =========================================================================
 * 5. 16-BIT RAM SEMAPHORES (NE / 286 Subsystem - Pascal Calling Convention)
 * ========================================================================= */
static uint32_t* os2_16_resolve_hsem(CPU286_Context *ctx, uint16_t sp_offset) {
    uint16_t sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + sp_offset + 2);
    uint16_t off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + sp_offset + 0);
    if ((sel >> 3) == 0) return NULL;
    return (uint32_t*)mode16to32(sel, off);
}

/* Dos16SemSet (#143) - Pascal: (HSEM hsem) -> 4 bytes */
uint16_t os2_Dos16SemSet(CPU286_Context *ctx) {
    uint32_t *ram_sem = os2_16_resolve_hsem(ctx, 0);
    if (!ram_sem) return ERROR_INVALID_HANDLE;
    InterlockedExchange((LONG*)ram_sem, 1);
    return NO_ERROR;
}

/* Dos16SemClear (#141) - Pascal: (HSEM hsem) -> 4 bytes */
uint16_t os2_Dos16SemClear(CPU286_Context *ctx) {
    uint32_t *ram_sem = os2_16_resolve_hsem(ctx, 0);
    if (!ram_sem) return ERROR_INVALID_HANDLE;
    InterlockedExchange((LONG*)ram_sem, 0);
    return NO_ERROR;
}

/* Dos16SemWait (#142) - Pascal: (HSEM hsem, LONG lTimeOut) -> 8 bytes */
uint16_t os2_Dos16SemWait(CPU286_Context *ctx) {
    uint32_t *ram_sem = os2_16_resolve_hsem(ctx, 4);
    uint16_t hi = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t lo = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG timeout = ((ULONG)hi << 16) | lo;
    if (!ram_sem) return ERROR_INVALID_HANDLE;

    ULONG elapsed = 0;
    while (InterlockedCompareExchange((LONG*)ram_sem, 0, 0) != 0) {
        if (timeout != SEM_INDEFINITE_WAIT && elapsed >= timeout) {
            return ERROR_SEM_TIMEOUT;
        }
        LARGE_INTEGER interval;
        interval.QuadPart = -10000LL; /* 1 ms yield */
        NtDelayExecution(FALSE, &interval);
        elapsed++;
    }
    return NO_ERROR;
}

/* Dos16SemSetWait (#20) - Pascal: (HSEM hsem, LONG lTimeOut) -> 8 bytes */
uint16_t os2_Dos16SemSetWait(CPU286_Context *ctx) {
    uint32_t *ram_sem = os2_16_resolve_hsem(ctx, 4);
    if (!ram_sem) return ERROR_INVALID_HANDLE;
    InterlockedExchange((LONG*)ram_sem, 1);
    return os2_Dos16SemWait(ctx);
}

/* Dos16SemRequest (#140) - Pascal: (HSEM hsem, LONG lTimeOut) -> 8 bytes */
uint16_t os2_Dos16SemRequest(CPU286_Context *ctx) {
    uint32_t *ram_sem = os2_16_resolve_hsem(ctx, 4);
    uint16_t hi = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t lo = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG timeout = ((ULONG)hi << 16) | lo;
    if (!ram_sem) return ERROR_INVALID_HANDLE;

    ULONG elapsed = 0;
    while (InterlockedCompareExchange((LONG*)ram_sem, 1, 0) != 0) {
        if (timeout != SEM_INDEFINITE_WAIT && elapsed >= timeout) {
            return ERROR_SEM_TIMEOUT;
        }
        LARGE_INTEGER interval;
        interval.QuadPart = -10000LL; /* 1 ms yield */
        NtDelayExecution(FALSE, &interval);
        elapsed++;
    }
    return NO_ERROR;
}
