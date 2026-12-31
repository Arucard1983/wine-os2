/*
 *  doscalls_dir.c - OS/2 16/32-bit Disk, Directory & Device Management
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem Disk & Directory Operations)
 * ========================================================================= */

/* DosQueryCurrentDisk (#275) */
APIRET CDECL os2_DosQueryCurrentDisk(PULONG pdisknum, PULONG plogical) {
    char cur_dir[MAX_PATH] = { 0 };

    if (!pdisknum || !plogical) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    DWORD len = GetCurrentDirectoryA(sizeof(cur_dir), cur_dir);
    if (len >= 2 && cur_dir[1] == ':') {
        char drv = (char)toupper((unsigned char)cur_dir[0]);
        *pdisknum = (ULONG)(drv - 'A') + 1;
    } else {
        *pdisknum = 3; /* Default fallback: Drive C: */
    }

    ULONG drives = GetLogicalDrives();
    /* Check current drive C: (bit 2) have the same logical mask */
    drives |= (1U << 2);
    if (*pdisknum >= 1 && *pdisknum <= 26) {
        drives |= (1U << (*pdisknum - 1));
    }
    *plogical = drives;

    return NO_ERROR;
}


/* DosSetDefaultDisk (#271) */
APIRET CDECL os2_DosSetDefaultDisk(ULONG disknum) {
    if (disknum < 1 || disknum > 26) {
        return 15; /* ERROR_INVALID_DRIVE */
    }

    char drive_root[4] = { (char)('A' + (disknum - 1)), ':', '\\', '\0' };
    if (!SetCurrentDirectoryA(drive_root)) {
        return 15; /* ERROR_INVALID_DRIVE */
    }

    return NO_ERROR;
}

/* DosSetCurrentDir (#270) */
APIRET CDECL os2_DosSetCurrentDir(const char* pszDir) {
    if (!pszDir) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    if (!SetCurrentDirectoryA(pszDir)) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED) return 5; /* ERROR_ACCESS_DENIED */
        return 3; /* ERROR_PATH_NOT_FOUND */
    }

    return NO_ERROR;
}

/* DosQueryCurrentDir (#274) */
APIRET CDECL os2_DosQueryCurrentDir(ULONG disknum, PBYTE pBuf, PULONG pcbBuf) {
    char full_dir[MAX_PATH] = { 0 };
    char target_drive[4] = { 0 };

    if (!pcbBuf) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    if (disknum == 0) {
        if (GetCurrentDirectoryA(sizeof(full_dir), full_dir) == 0) {
            return 3; /* ERROR_PATH_NOT_FOUND */
        }
    } else if (disknum >= 1 && disknum <= 26) {
        target_drive[0] = (char)('A' + (disknum - 1));
        target_drive[1] = ':';
        target_drive[2] = '.';
        target_drive[3] = '\0';
        if (GetFullPathNameA(target_drive, sizeof(full_dir), full_dir, NULL) == 0) {
            return 15; /* ERROR_INVALID_DRIVE */
        }
    } else {
        return 15; /* ERROR_INVALID_DRIVE */
    }

    /* Normaliza barras '/' para '\' */
    for (size_t i = 0; full_dir[i]; i++) {
        if (full_dir[i] == '/') full_dir[i] = '\\';
    }

    /* OS/2 specification: DosQueryCurrentDir returns the path WITHOUT drive letter
     * and WITHOUT leading backslash (e.g., "OS2\DLL" instead of "C:\OS2\DLL"). */
    const char* rel_path = full_dir;
    if (strlen(full_dir) >= 3 && full_dir[1] == ':' && full_dir[2] == '\\') {
        rel_path = &full_dir[3];
    }

    ULONG required_len = (ULONG)strlen(rel_path) + 1;

    if (!pBuf || *pcbBuf < required_len) {
        *pcbBuf = required_len;
        return 111; /* ERROR_BUFFER_OVERFLOW */
    }

    memcpy(pBuf, rel_path, required_len);
    *pcbBuf = required_len;
    return NO_ERROR;
}


/* DosCreateDir (#270 in 16-bit is #56, 32-bit is #270? No, 32-bit DosCreateDir is #270 in some docs, actually #270 is DosSetCurrentDir and #271 is DosSetDefaultDisk; DosCreateDir is #270? Wait: Official OS/2 32-bit Ordinals:
 * #263 DosQueryCurrentDisk
 * #270 DosSetCurrentDir
 * #271 DosSetDefaultDisk
 * #274 DosQueryCurrentDir
 * #225 DosCreateDir / #226 DosDeleteDir (or #270/#271 depending on Warp toolkit)
 */
APIRET CDECL os2_DosCreateDir(const char* pszDirName, PVOID peaop2) {
    (void)peaop2;
    if (!pszDirName || pszDirName[0] == '\0') return 87; /* ERROR_INVALID_PARAMETER */

    char norm_path[MAX_PATH] = {0};
    lstrcpynA(norm_path, pszDirName, sizeof(norm_path));
    size_t len = strlen(norm_path);
    for (size_t i = 0; i < len; i++) {
        if (norm_path[i] == '/') norm_path[i] = '\\';
    }
    while (len > 3 && norm_path[len - 1] == '\\') {
        norm_path[--len] = '\0';
    }

    if (!CreateDirectoryA(norm_path, NULL)) {
        DWORD err = GetLastError();
        if (err == ERROR_ALREADY_EXISTS) return 5; /* ERROR_ACCESS_DENIED */
        return 3; /* ERROR_PATH_NOT_FOUND */
    }
    return NO_ERROR;
}


APIRET CDECL os2_DosDeleteDir(const char* pszDir) {
    if (!pszDir) return 87;
    if (!RemoveDirectoryA(pszDir)) {
        DWORD err = GetLastError();
        if (err == ERROR_DIR_NOT_EMPTY || err == ERROR_ACCESS_DENIED) return 5;
        return 3; /* ERROR_PATH_NOT_FOUND */
    }
    return NO_ERROR;
}

/* DosDevConfig (#230) */
APIRET CDECL os2_DosDevConfig(PVOID pDevInfo, ULONG item) {
    BYTE* out_byte = (BYTE*)pDevInfo;
    if (!out_byte) return 87; /* ERROR_INVALID_PARAMETER */

    switch (item) {
        case 0: /* DEVINFO_PRINTER */
            *out_byte = 1;
            break;
        case 1: /* DEVINFO_RS232 */
            *out_byte = 2;
            break;
        case 2: /* DEVINFO_FLOPPY */
            *out_byte = 1;
            break;
        case 3: /* DEVINFO_COPROCESSOR (80387 present) */
            *out_byte = 1;
            break;
        case 4: /* DEVINFO_SUBMODEL */
            *out_byte = 0x00;
            break;
        case 5: /* DEVINFO_MODEL (PS/2 / AT 386) */
            *out_byte = 0xF8;
            break;
        case 6: /* DEVINFO_ADAPTER (VGA/Color) */
            *out_byte = 1;
            break;
        default:
            return 87; /* ERROR_INVALID_PARAMETER */
    }

    return NO_ERROR;
}

/* DosQueryVerify (#275) */
APIRET CDECL os2_DosQueryVerify(PBOOL32 pfVerify) {
    if (!pfVerify) return 87;
    *pfVerify = FALSE;
    return NO_ERROR;
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Marshalling - _System Convention)
 * ========================================================================= */

uint32_t os2_Dos32QueryCurrentDisk(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCurrentDisk(
        (PULONG)(uintptr_t)args[0], /* pdisknum */
        (PULONG)(uintptr_t)args[1]  /* plogical */
    );
}

uint32_t os2_Dos32SetDefaultDisk(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetDefaultDisk(args[0]); /* disknum */
}

uint32_t os2_Dos32SetCurrentDir(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetCurrentDir((const char *)(uintptr_t)args[0]); /* pszDir */
}

uint32_t os2_Dos32QueryCurrentDir(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCurrentDir(
        args[0],                    /* disknum */
        (PBYTE)(uintptr_t)args[1],  /* pBuf */
        (PULONG)(uintptr_t)args[2]  /* pcbBuf */
    );
}

uint32_t os2_Dos32DevConfig(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosDevConfig(
        (PVOID)(uintptr_t)args[0],  /* pDevInfo */
        args[1]                     /* item */
    );
}

uint32_t os2_Dos32QueryVerify(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryVerify((PBOOL32)(uintptr_t)args[0]);
}

uint32_t os2_Dos32CreateDir(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosCreateDir(
        (const char *)(uintptr_t)args[0], /* pszDirName */
                            (PVOID)(uintptr_t)args[1]         /* peaop2 */
    );
}

uint32_t os2_Dos32DeleteDir(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosDeleteDir((const char *)(uintptr_t)args[0]); /* pszDir */
}


/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem Marshalling - Pascal Convention)
 * ========================================================================= */

/* Dos16MkDir (#66) - Pascal: (PSZ pszDirName, ULONG ulReserved) -> 8 bytes */
uint16_t os2_Dos16MkDir(CPU286_Context* ctx) {
    uint16_t dir_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t dir_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    const char* host_dir = (const char*)mode16to32(dir_sel, dir_off);
    if (!host_dir) return 87;
    return (uint16_t)os2_DosCreateDir(host_dir, NULL);
}

/* Dos16RmDir (#67) - Pascal: (PSZ pszDirName, ULONG ulReserved) -> 8 bytes */
uint16_t os2_Dos16RmDir(CPU286_Context* ctx) {
    uint16_t dir_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t dir_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    const char* host_dir = (const char*)mode16to32(dir_sel, dir_off);
    if (!host_dir) return 87;
    return (uint16_t)os2_DosDeleteDir(host_dir);
}

/* Dos16QCurDisk (#71) - Pascal: (PUSHORT pDiskNum, PULONG pLogical) -> 8 bytes */
uint16_t os2_Dos16QCurDisk(CPU286_Context* ctx) {
    uint16_t disk_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t disk_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t log_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t log_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint16_t* host_disk    = (uint16_t*)mode16to32(disk_sel, disk_off);
    uint32_t* host_logical = (uint32_t*)mode16to32(log_sel, log_off);
    if (!host_disk || !host_logical) return 87;

    ULONG disk32 = 0;
    ULONG logical32 = 0;
    APIRET rc = os2_DosQueryCurrentDisk(&disk32, &logical32);
    if (rc == NO_ERROR) {
        *host_disk    = (uint16_t)disk32;
        *host_logical = (uint32_t)logical32;
    }
    return (uint16_t)rc;
}

/* Dos16SelectDisk (#96) - Pascal: (USHORT usDiskNum) -> 2 bytes */
uint16_t os2_Dos16SelectDisk(CPU286_Context* ctx) {
    uint16_t disknum = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_DosSetDefaultDisk((ULONG)disknum);
}

/* Dos16ChDir (#57) - Pascal: (PSZ pszDir, ULONG ulReserved) -> 8 bytes */
uint16_t os2_Dos16ChDir(CPU286_Context* ctx) {
    uint16_t dir_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t dir_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    const char* host_dir = (const char*)mode16to32(dir_sel, dir_off);
    if (!host_dir) return 87;

    return (uint16_t)os2_DosSetCurrentDir(host_dir);
}

/* Dos16QCurDir (#70 / #53) - Pascal: (USHORT usDiskNum, PBYTE pBuf, PUSHORT pcbBuf) -> 10 bytes */
uint16_t os2_Dos16QCurDir(CPU286_Context* ctx) {
    uint16_t disknum = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t buf_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t buf_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cb_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cb_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    BYTE* host_buf = (buf_sel != 0) ? (BYTE*)mode16to32(buf_sel, buf_off) : NULL;
    uint16_t* host_cb  = (uint16_t*)mode16to32(cb_sel, cb_off);
    if (!host_cb) return 87;

    ULONG cb32 = (ULONG)*host_cb;
    APIRET rc = os2_DosQueryCurrentDir((ULONG)disknum, host_buf, &cb32);
    *host_cb = (uint16_t)cb32;
    return (uint16_t)rc;
}

uint16_t os2_Dos16DevConfig(CPU286_Context* ctx) {
    uint16_t reserved = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t item     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t info_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t info_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);

    if (reserved != 0) return 87; /* ERROR_INVALID_PARAMETER (Requested by OS/2 1.x) */

    void* host_info = mode16to32(info_sel, info_off);
    if (!host_info) return 87;

    return (uint16_t)os2_DosDevConfig(host_info, (ULONG)item);
}

