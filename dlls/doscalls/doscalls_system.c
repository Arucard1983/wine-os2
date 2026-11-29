/*
 *  dos_system.c - OS/2 Environment, Vectors & System Information Subsystem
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

#define WINEOS2_REG_ENV "Software\\Wine\\WineOS2\\Environment"

/* Calling from main the virtual interrupt dispatch table */
extern OS2_IDT_ENTRY* virtual_idt;

/* Internal helper routing method to pull registry settings variables dynamically */
static BOOL read_wineos2_reg_string(const char* value_name, char* out_buf, DWORD buf_size) {
    HKEY hKey;
    DWORD type;
    LONG res;

    res = RegOpenKeyExA(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, 0, KEY_READ, &hKey);
    if (res != ERROR_SUCCESS) return FALSE;

    res = RegQueryValueExA(hKey, value_name, NULL, &type, (LPBYTE)out_buf, &buf_size);
    RegCloseKey(hKey);

    return (res == ERROR_SUCCESS && type == REG_SZ);
}

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem Environment and System Info)
 * ========================================================================= */

APIRET CDECL os2_DosGetVersion(PULONG pVersion) {
    HKEY hKey;
    DWORD type;
    DWORD version_val = 0x0000140A; /* Default fallback value: OS/2 2.1 (Major 20, Minor 10) */
    DWORD size = sizeof(version_val);
    LONG res;

    if (!pVersion) return 87; /* ERROR_INVALID_PARAMETER */

        res = RegOpenKeyExA(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, 0, KEY_READ, &hKey);
    if (res == ERROR_SUCCESS) {
        res = RegQueryValueExA(hKey, "OS2Version", NULL, &type, (LPBYTE)&version_val, &size);
        RegCloseKey(hKey);
    }

    *pVersion = version_val;
    return NO_ERROR;
}

APIRET CDECL os2_DosGetMachineMode(PBYTE pMode) {
    HKEY hKey;
    DWORD type;
    DWORD mode_val = 1; /* 1 = MODE_PROTECTED. Absolutely correct for a Ring 3 environment */
    DWORD size = sizeof(mode_val);
    LONG res;

    if (!pMode) return 87; /* ERROR_INVALID_PARAMETER */

        res = RegOpenKeyExA(HKEY_LOCAL_MACHINE, WINEOS2_REG_ENV, 0, KEY_READ, &hKey);
    if (res == ERROR_SUCCESS) {
        res = RegQueryValueExA(hKey, "OS2MachineMode", NULL, &type, (LPBYTE)&mode_val, &size);
        RegCloseKey(hKey);
    }

    *pMode = (BYTE)mode_val;
    return NO_ERROR;
}

APIRET CDECL os2_DosQuerySysInfo(ULONG iStart, ULONG iLast, PVOID pData, ULONG cbData) {
    ULONG* pulData = (ULONG*)pData;

    if (!pData || cbData < sizeof(ULONG)) return 87;

    /* Loop and populate individual matching property indices over memory data arrays */
    for (ULONG i = iStart; i <= iLast; i++) {
        ULONG idx = i - iStart;
        if ((idx + 1) * sizeof(ULONG) > cbData) break;

        switch (i) {
            case 1:  /* QSV_MAX_PATH_LENGTH limit layout parameter configuration setup mapping */
                pulData[idx] = 260;
                break;
            case 2:  /* QSV_NUMPROCESSORS allocation parameters metric mappings */
                pulData[idx] = 1; /* Default to single core topology templates for stability */
                break;
            case 4:  /* QSV_PROCESS_ID context index tracking */
                pulData[idx] = GetCurrentProcessId();
                break;
            case 5:  /* QSV_THREAD_ID tracking index context */
                pulData[idx] = GetCurrentThreadId();
                break;
            default:
                pulData[idx] = 0;
                break;
        }
    }
    return NO_ERROR;
}

APIRET CDECL os2_DosSearchPath(ULONG flags, const char* pszPathRef, const char* pszFilename, PBYTE pBuf, ULONG cbBuf) {
    /* FIX: Restored to a valid 2KB string buffer array to prevent stack corruption */
    char path_env[2048] = { 0 };

    if (!pszFilename || !pBuf || cbBuf == 0) return 87;

    /* Execute system lookups referencing OS2LibPath global variables maps */
    if (flags & 0x02) { /* SEARCH_CUR_DIRECTORY / LibPath reference parameters flag */
        if (!read_wineos2_reg_string("OS2LibPath", path_env, sizeof(path_env))) {
            /* FIX: Replaced banned strncpy with safe canonical snprintf */
            snprintf(path_env, sizeof(path_env), "C:\\OS2\\DLL;.");
        }
    } else if (pszPathRef) {
        /* Extract environment array targets directly off arbitrary named string variables */
        /* FIX: Replaced banned strncpy with safe canonical snprintf */
        snprintf(path_env, sizeof(path_env), "%s", pszPathRef);
    }

    /* Offload actual processing operations back to Win32 search engines layers */
    DWORD res = SearchPathA(path_env[0] ? path_env : NULL, pszFilename, NULL, cbBuf, (char*)pBuf, NULL);
    return (res > 0 && res < cbBuf) ? NO_ERROR : 2; /* ERROR_FILE_NOT_FOUND */
}

APIRET CDECL os2_DosSetVec(ULONG vecNum, PVOID pHandler, PVOID pPrevHandler) {
    printf("[DOSCALLS] DosSetVec with %u interrupt.\n",vecNum);
    fflush(stdout);

    if (!virtual_idt || vecNum >= IDT_MAX_ENTRIES) { /* Check domain*/
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    if (pPrevHandler) { /* Previous handler*/
        OS2_IDT_ENTRY* prev_out = (OS2_IDT_ENTRY*)pPrevHandler;
        *prev_out = virtual_idt[vecNum];
    }

    if (pHandler) {  /*Register new handler*/
        virtual_idt[vecNum].wine_int_thunk = (uint16_t (*)(CPU286_Context*))pHandler;
        virtual_idt[vecNum].present = 1;
        virtual_idt[vecNum].type = IDT_TYPE_INTGATE;
        virtual_idt[vecNum].dpl = 3;
    } else {
        memset(&virtual_idt[vecNum], 0, sizeof(OS2_IDT_ENTRY));
    }

    return NO_ERROR;
}

/* DosGetInfoBlocks (#312) - Return PTIB and PPIB directly to CPU context */
APIRET CDECL os2_DosGetInfoBlocks(POS2_TIB *pptib, POS2_PIB *pppib) {
    if (!pptib && !pppib) return 87;
    return NO_ERROR;
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem Environment Marshalling)
 * ========================================================================= */

uint16_t os2_Dos16GetVersion(CPU286_Context* ctx) {
    uint16_t pVer_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pVer_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t* host_ver = (uint16_t*)mode16to32(pVer_sel, pVer_off);

    ULONG ver32 = 0;
    APIRET rc = os2_DosGetVersion(&ver32);

    uint8_t check = (!host_ver) ? 0 : 1;
    printf("[DOSCALLS 16-BIT] Dos16GetVersion called with return %i and version %i where the host is working ? %i\n",rc,ver32,check);
    fflush(stdout);

    if (rc == NO_ERROR && host_ver) {
        /*
         * OS/2 1.x version layout constraints mapping rule specifications:
         * Major byte value maps to AL (lower component range)
         * Minor byte component maps onto AH (upper bit properties)
         * Example: OS/2 1.3 reports 0x0D0A back into the execution loop
         */
        uint8_t major = (uint8_t)(ver32 >> 8);
        uint8_t minor = (uint8_t)(ver32 & 0xFF);
        *host_ver = (uint16_t)((minor << 8) | major);
        printf("[DOSCALLS 16-BIT] Dos16GetVersion 0x%04X\n",*host_ver);
        fflush(stdout);
    }
    return (uint16_t)rc;
}

uint16_t os2_Dos16GetMachineMode(CPU286_Context* ctx) {
    uint16_t pMode_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pMode_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint8_t* host_mode = (uint8_t*)mode16to32(pMode_sel, pMode_off);

    BYTE mode32 = 0;
    APIRET rc = os2_DosGetMachineMode(&mode32);

    uint8_t check = (!host_mode) ? 0 : 1;
    printf("[DOSCALLS 16-BIT] Dos16MachineMode called with return %i and mode %i where the host is working ? %i\n",rc,mode32,check);
    fflush(stdout);

    if (!host_mode) return 87;

    if (rc == NO_ERROR) {
        *host_mode = mode32;
        printf("[DOSCALLS 16-BIT] Dos16MachineMode is: 0x%04X\n",*host_mode);
        fflush(stdout);
    }
    return (uint16_t)rc;
}

uint16_t os2_Dos16SearchPath(CPU286_Context* ctx) {
    uint16_t flags       = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 14);
    uint16_t pref_sel    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 12);
    uint16_t pref_off    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 10);
    uint16_t name_sel    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 8);
    uint16_t name_off    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 6);
    uint16_t buf_sel     = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 4);
    uint16_t buf_off     = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 2);
    uint16_t cbBuf       = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 0);

    const char* host_ref  = (const char*)mode16to32(pref_sel, pref_off);
    const char* host_name = (const char*)mode16to32(name_sel, name_off);
    BYTE* host_buf        = (BYTE*)mode16to32(buf_sel, buf_off);

    if (!host_name || !host_buf) return 87;

    APIRET rc = os2_DosSearchPath((ULONG)flags, host_ref, host_name, host_buf, (ULONG)cbBuf);
    return (uint16_t)rc;
}

uint16_t os2_Dos16SetVec(CPU286_Context* ctx) {
    /* New Pascal Reading that should be placed to all other functions!*/
    uint16_t prev_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t prev_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hand_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t hand_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t vecNum   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);

    printf("[DOSCALLS 16-BIT] Dos16SetVec Called:\n");
    printf("  -> Interruption Vector: %u (0x%02X)\n", vecNum, vecNum);
    printf("  -> New handler (R3): %04X:%04X\n", hand_sel, hand_off);
    printf("  -> Previous Return Pointer: %04X:%04X\n", prev_sel, prev_off);
    fflush(stdout);

    if (!virtual_idt || vecNum >= IDT_MAX_ENTRIES) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    /* Retiurn the 16-bit far pointer (Offset first, Selector later) */
        if (prev_sel != 0 || prev_off != 0) {
            uint16_t* host_prev = (uint16_t*)mode16to32(prev_sel, prev_off);
            if (!host_prev) return 87;

            host_prev[0] = virtual_idt[vecNum].offset;
            host_prev[1] = virtual_idt[vecNum].selector;
        } else {
            printf("[DOSCALLS 16-BIT] Previous handler is NULL. Blocked against random write\n");
            fflush(stdout);
        }

        /* Register the new 16-bit handler on shared virtual_idt */
        if (hand_sel == 0 && hand_off == 0) {
            virtual_idt[vecNum].selector = 0;
            virtual_idt[vecNum].offset   = 0;
            virtual_idt[vecNum].present  = 0;
        } else {
            virtual_idt[vecNum].selector = hand_sel;
            virtual_idt[vecNum].offset   = hand_off;
            virtual_idt[vecNum].present  = 1;
            virtual_idt[vecNum].type     = IDT_TYPE_INTGATE;
            virtual_idt[vecNum].dpl      = 3;
        }

        return 0; /* NO_ERROR */
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Environment Marshalling)
 * ========================================================================= */

uint32_t os2_Dos32GetVersion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetVersion((PULONG)(uintptr_t)args[0]);
}

uint32_t os2_Dos32GetMachineMode(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetMachineMode((PBYTE)(uintptr_t)args[0]);
}

uint32_t os2_Dos32QuerySysInfo(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQuerySysInfo(args[0], args[1], (PVOID)(uintptr_t)args[2], args[3]);
}

uint32_t os2_Dos32SearchPath(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSearchPath(
        args[0],                          /* flags */
        (const char *)(uintptr_t)args[1], /* pszPathRef */
                             (const char *)(uintptr_t)args[2], /* pszFilename */
                             (PBYTE)(uintptr_t)args[3],        /* pBuf */
                             args[4]                           /* cbBuf */
    );
}

uint32_t os2_Dos32SetVec(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetVec(args[0], (PVOID)(uintptr_t)args[1], (PVOID)(uintptr_t)args[2]);
}


uint32_t os2_Dos32GetInfoBlocks(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    POS2_TIB *pptib = (POS2_TIB *)(uintptr_t)args[0];
    POS2_PIB *pppib = (POS2_PIB *)(uintptr_t)args[1];

    if (pptib) *pptib = cpu->tib;
    if (pppib) *pppib = cpu->pib;
    return NO_ERROR;
}

