/*
*  doscalls_mem.c - OS/2 LDT & Flat Memory Segment Management via NTDLL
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

/* Shared selector base from doscalls_main.c initialization sequence */
extern OS2_LDT_ENTRY* virtual_ldt;

#define MAX_OS2_SHMEM 64
typedef struct {
    bool  in_use;
    char  name[MAX_PATH];
    PVOID base;
    ULONG size;
} OS2_SHMEM_ENTRY;

static OS2_SHMEM_ENTRY g_shmem_table[MAX_OS2_SHMEM];

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem Memory Management - Pure NTDLL)
 * ========================================================================= */

/* 32-bits OS/2 flags for DosAllocMem / DosSetMem (ulFlags) */
#define OS2_PAG_READ      0x00000001  /* Read Permission */
#define OS2_PAG_WRITE     0x00000002  /* Write Permission */
#define OS2_PAG_EXECUTE   0x00000004  /* Execution Permission */
#define OS2_PAG_GUARD     0x00000008  /* Guard Page (Stack guard pages) */
#define OS2_PAG_COMMIT    0x00000010  /* Commit physical storage */
#define OS2_PAG_DECOMMIT  0x00000020  /* Decommit physical storage */
#define OS2_OBJ_TILE      0x00000040  /* 16-bit compatible mapping (LDT) */
#define OS2_OBJ_ANY       0x00000400  /* Allow allocation above 512 MB boundary */

static ULONG os2_flags_to_nt_protect(ULONG ulFlags) {
    ULONG protect;

    if (ulFlags & OS2_PAG_EXECUTE) {
        protect = (ulFlags & OS2_PAG_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
    } else if (ulFlags & (OS2_PAG_READ | OS2_PAG_WRITE)) {
        protect = (ulFlags & OS2_PAG_WRITE) ? PAGE_READWRITE : PAGE_READONLY;
    } else {
        /* Safe fallback: prevent PAGE_NOACCESS when CRT reserves without explicit R/W bits */
        protect = PAGE_READWRITE;
    }

    if (ulFlags & OS2_PAG_GUARD) {
        protect |= PAGE_GUARD;
    }

    return protect;
}

/* API call */
/* DosAllocMem (#299) */
APIRET CDECL os2_DosAllocMem(PVOID *ppBaseAddress, ULONG cbSize, ULONG ulFlags) {
    SIZE_T region_size = (cbSize + 0xFFFU) & ~0xFFFU;
    NTSTATUS status = STATUS_UNSUCCESSFUL;
    PVOID allocation_address = NULL;

    if (!ppBaseAddress || cbSize == 0) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    ULONG protect = os2_flags_to_nt_protect(ulFlags);

    /* If do not have OBJ_ANY (0x400), try first a lower value (0x10000000 = 256 MB)
     * with ZeroBits = 0 (Never use ZeroBits != 0 on Wine!) */
    /* If OBJ_ANY (0x400) is not set, scan 64KB-aligned slots below 512 MB (0x20000000) */
    if (!(ulFlags & OS2_OBJ_ANY)) {
        for (uintptr_t try_addr = 0x10000000U; try_addr < 0x1FE00000U; try_addr += 0x00010000U) {
            allocation_address = (PVOID)try_addr;
            region_size = (cbSize + 0xFFFU) & ~0xFFFU;
            status = NtAllocateVirtualMemory(NtCurrentProcess(),
                                             &allocation_address,
                                             0,
                                             &region_size,
                                             MEM_COMMIT | MEM_RESERVE,
                                             protect);
            if (status == STATUS_SUCCESS) {
                break;
            }
        }
    }

    /* Standard Fallback: leave the kernel to choose pages by itself (ZeroBits = 0) */
    if (status != STATUS_SUCCESS) {
        allocation_address = NULL;
        region_size = (cbSize + 0xFFFU) & ~0xFFFU;
        status = NtAllocateVirtualMemory(NtCurrentProcess(),
                                         &allocation_address,
                                         0,
                                         &region_size,
                                         MEM_COMMIT | MEM_RESERVE,
                                         protect);
    }

    if (status != STATUS_SUCCESS) {
        if (status == STATUS_NO_MEMORY || status == STATUS_INSUFFICIENT_RESOURCES) {
            return 8; /* ERROR_NOT_ENOUGH_MEMORY */
        }
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    /* Note: NtAllocateVirtualMemory alrerady delivers zero pages; do not make manual memset */
    *ppBaseAddress = allocation_address;
    return 0; /* NO_ERROR */
}

/* DosAllocSharedMem (#300) - APIRET APIENTRY DosAllocSharedMem(PPVOID ppb, PCSZ pszName, ULONG cb, ULONG flag) */
APIRET CDECL os2_DosAllocSharedMem(PVOID *ppb, PCSZ pszName, ULONG cb, ULONG flag) {
    if (!ppb || cb == 0) return 87; /* ERROR_INVALID_PARAMETER */

        if (pszName && pszName[0] != '\0') {
            for (int i = 0; i < MAX_OS2_SHMEM; i++) {
                if (g_shmem_table[i].in_use && _stricmp(g_shmem_table[i].name, (const char*)pszName) == 0) {
                    return 183; /* ERROR_ALREADY_EXISTS */
                }
            }
        }

        PVOID base = NULL;
    APIRET rc = os2_DosAllocMem(&base, cb, flag);
    if (rc != 0) return rc;

    for (int i = 0; i < MAX_OS2_SHMEM; i++) {
        if (!g_shmem_table[i].in_use) {
            g_shmem_table[i].in_use = true;
            g_shmem_table[i].base   = base;
            g_shmem_table[i].size   = cb;
            g_shmem_table[i].name[0] = '\0';
            if (pszName) lstrcpynA(g_shmem_table[i].name, (const char*)pszName, MAX_PATH);
            break;
        }
    }

    *ppb = base;
    return 0; /* NO_ERROR */
}

/* DosGetNamedSharedMem (#301) - APIRET APIENTRY DosGetNamedSharedMem(PPVOID ppb, PCSZ pszName, ULONG flag) */
APIRET CDECL os2_DosGetNamedSharedMem(PVOID *ppb, PCSZ pszName, ULONG flag) {
    (void)flag;
    if (!ppb || !pszName || pszName[0] == '\0') return 87; /* ERROR_INVALID_PARAMETER */

        for (int i = 0; i < MAX_OS2_SHMEM; i++) {
            if (g_shmem_table[i].in_use && _stricmp(g_shmem_table[i].name, (const char*)pszName) == 0) {
                *ppb = g_shmem_table[i].base;
                return 0; /* NO_ERROR */
            }
        }

        return 2; /* ERROR_FILE_NOT_FOUND (o chamador vai criar com DosAllocSharedMem) */
}

/* DosGetSharedMem (#302) - APIRET APIENTRY DosGetSharedMem(PVOID pb, ULONG flag) */
APIRET CDECL os2_DosGetSharedMem(PVOID pb, ULONG flag) {
    (void)flag;
    return pb ? 0 : 87;
}

/* DosGiveSharedMem (#303) - APIRET APIENTRY DosGiveSharedMem(PVOID pb, PID pid, ULONG flag) */
APIRET CDECL os2_DosGiveSharedMem(PVOID pb, ULONG pid, ULONG flag) {
    (void)pid; (void)flag;
    return pb ? 0 : 87;
}



/* DosSetMem (#305) - Allows CRTs (Watcom/EMX/VAC++) to commit/change page protection */
APIRET CDECL os2_DosSetMem(PVOID pBaseAddress, ULONG cbSize, ULONG ulFlags) {
    if (!pBaseAddress || cbSize == 0) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    PVOID base = pBaseAddress;
    SIZE_T region_size = (cbSize + 0xFFFU) & ~0xFFFU;
    ULONG protect = os2_flags_to_nt_protect(ulFlags);
    ULONG old_protect = 0;

    if (ulFlags & OS2_PAG_DECOMMIT) {
        NTSTATUS st = NtFreeVirtualMemory(NtCurrentProcess(), &base, &region_size, MEM_DECOMMIT);
        return (st == STATUS_SUCCESS) ? 0 : 87;
    }

    /* Ensure pages are committed and apply updated protection */
    NtAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &region_size, MEM_COMMIT, protect);
    NTSTATUS status = NtProtectVirtualMemory(NtCurrentProcess(), &base, &region_size, protect, &old_protect);

    return (status == STATUS_SUCCESS) ? 0 : 87;
}

APIRET CDECL os2_DosFreeMem(PVOID pBaseAddress) {
    if (!pBaseAddress) return 87; /* ERROR_INVALID_PARAMETER */
        SIZE_T region_size = 0;
    NTSTATUS status = NtFreeVirtualMemory(NtCurrentProcess(), &pBaseAddress, &region_size, MEM_RELEASE);
    return (status == STATUS_SUCCESS) ? NO_ERROR : 87;
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Memory Marshalling)
 * ========================================================================= */

uint32_t os2_Dos32AllocMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosAllocMem((PVOID *)(uintptr_t)args[0], args[1], args[2]);
}

uint32_t os2_Dos32FreeMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosFreeMem((PVOID)(uintptr_t)args[0]);
}

uint32_t os2_Dos32SetMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetMem((PVOID)(uintptr_t)args[0], args[1], args[2]);
}

uint32_t os2_Dos32AllocSharedMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosAllocSharedMem((PVOID *)(uintptr_t)args[0], (PCSZ)(uintptr_t)args[1], args[2], args[3]);
}

uint32_t os2_Dos32GetNamedSharedMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetNamedSharedMem((PVOID *)(uintptr_t)args[0], (PCSZ)(uintptr_t)args[1], args[2]);
}

uint32_t os2_Dos32GetSharedMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetSharedMem((PVOID)(uintptr_t)args[0], args[1]);
}

uint32_t os2_Dos32GiveSharedMem(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGiveSharedMem((PVOID)(uintptr_t)args[0], args[1], args[2]);
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem LDT Marshalling)
 * ========================================================================= */

/* Local helper to scan and claim an available dynamic LDT selector slot */
static uint16_t allocate_ldt_entry(void* linear_address, ULONG size) {
    int i;
    if (!virtual_ldt) return 0;

    /* Scan virtual LDT table. Skip the first 16 indexes to preserve real-mode vector maps safely */
    for (i = 16; i < 8192; i++) {
        if (virtual_ldt[i].base == 0 && virtual_ldt[i].limit == 0) {
            virtual_ldt[i].base    = (uint32_t)(uintptr_t)linear_address;
            virtual_ldt[i].limit   = (uint32_t)(size - 1);
            virtual_ldt[i].present = 1;
            virtual_ldt[i].type    = LDT_TYPE_SEGMENT;

            /* Transform index allocation integer to valid protected descriptor format (TI=1, RPL=3) */
            return (uint16_t)((i << 3) | 0x0007);
        }
    }
    return 0;
}

/* API OS/2 1.x: DosAllocSeg(USHORT cbSize, PSEL pSel, USHORT fsAlloc) -> Total 8 Bytes */
uint16_t os2_Dos16Allocseg(CPU286_Context* ctx) {
    uint16_t fsAlloc  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t pSel_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pSel_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cbSize   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);

    uint16_t* host_selector_ptr = (uint16_t*)mode16to32(pSel_sel, pSel_off);
    if (!host_selector_ptr) return 87; /* ERROR_INVALID_PARAMETER */

        ULONG real_size = (cbSize == 0) ? 65536 : cbSize;

    /* Allocate full 64KB virtual region, plus a 4kb guard, so future DosReallocSeg never moves base pointer */
    void* seg_alloc = VirtualAlloc(NULL, 0x11000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!seg_alloc) return 8; /* ERROR_NOT_ENOUGH_MEMORY */
        memset(seg_alloc, 0, 0x11000);

    uint16_t selector = allocate_ldt_entry(seg_alloc, real_size);
    if (selector == 0) {
        VirtualFree(seg_alloc, 0, MEM_RELEASE);
        return 8;
    }

    *host_selector_ptr = selector;
    return 0; /* NO_ERROR */
}

/* API OS/2 1.x: DosReallocSeg(USHORT cbNewSize, USHORT selector) -> Total 4 Bytes */
uint16_t os2_Dos16ReAllocseg(CPU286_Context* ctx) {
    uint16_t cbNewSize       = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t target_selector = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint16_t ldt_index = target_selector >> 3;

    printf("[DOSCALLS] Dos16ReAllocseg: Selector #: 0x%04X | Requested New Size: %u bytes\n",
           target_selector, cbNewSize);
    fflush(stdout);

    if (ldt_index == 0 || ldt_index >= 8192 || !virtual_ldt[ldt_index].present) {
        printf("[DOSCALLS] Dos16ReAllocseg: Invalid LDT selector: 0x%04X\n", target_selector);
        fflush(stdout);
        return 5; /* ERROR_ACCESS_DENIED */
    }

    ULONG new_size = (cbNewSize == 0) ? 65536 : cbNewSize;

    if (!virtual_ldt[ldt_index].base) {
        void* new_mem = VirtualAlloc(NULL, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!new_mem) return 8;
        memset(new_mem, 0, 0x10000);
        virtual_ldt[ldt_index].base = (uint32_t)(uintptr_t)new_mem;
    }

    /* Update segment limit without invalidating existing base address */
    virtual_ldt[ldt_index].limit = (uint32_t)(new_size - 1);

    return 0; /* NO_ERROR */
}

/* Dos16FreeSeg (#39) - Pascal: (SEL sel) -> 2 bytes */
uint16_t os2_Dos16FreeSeg(CPU286_Context* ctx) {
    uint16_t sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t idx = sel >> 3;
    if (virtual_ldt && idx > 0 && idx < LDT_MAX_ENTRIES && virtual_ldt[idx].present) {
        if (virtual_ldt[idx].base) {
            VirtualFree((void*)(uintptr_t)virtual_ldt[idx].base, 0, MEM_RELEASE);
        }
        memset(&virtual_ldt[idx], 0, sizeof(OS2_LDT_ENTRY));
    }
    return 0; /* NO_ERROR */
}


/* Dos16MemAvail (#127) - Pascal: (PULONG pcbFree) -> 4 bytes */
uint16_t os2_Dos16MemAvail(CPU286_Context* ctx) {
    uint16_t sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint32_t* pFree = (uint32_t*)mode16to32(sel, off);
    if (!pFree) return 87; /* ERROR_INVALID_PARAMETER */

        MEMORYSTATUSEX mem_status;
    mem_status.dwLength = sizeof(mem_status);
    if (GlobalMemoryStatusEx(&mem_status)) {
        /* Limit to 16 MB (0x01000000) to respect real 286 limits, however it can still allocate up to 512 Mb virtually */
        *pFree = (mem_status.ullAvailPhys > 0x01000000ULL)
        ? 0x01000000U
        : (uint32_t)mem_status.ullAvailPhys;
    } else {
        *pFree = 0x01000000U; /* Fallback: 16 MB */
    }
    return 0; /* NO_ERROR */
}


