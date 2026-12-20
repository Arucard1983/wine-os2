/*
 *  dos_proc.c - OS/2 Process Management & Cascading Execution Core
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

typedef uint32_t (CDECL *PFN_wineos2_query_module_name)(uint32_t hmod, uint32_t cbName, char *pch);
typedef uint32_t (CDECL *PFN_wineos2_dyn_query_module_handle)(const char* mod_name, uint32_t* out_hmod);

/* =========================================================================
 * 32-BIT NATIVE CORES (Subsystem Process APIs - KERNEL32 acceptable wrapper)
 * ========================================================================= */

APIRET CDECL os2_DosExecPgm(char* pObjname, ULONG cbObjname, ULONG execFlags,
                            const char* pArg, const char* pEnv, PVOID pResult, const char* pPgmname) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd_line[MAX_PATH * 2];
    BOOL success;
    DWORD exit_code;

    if (!pPgmname || !pResult) return 87; /* ERROR_INVALID_PARAMETER */

        memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    /* --- STEP 1: Attempt loading through the custom OS/2 interpreter loader binary (wineos2) --- */
    snprintf(cmd_line, sizeof(cmd_line), "wineos2.exe \"%s\" %s", pPgmname, pArg ? pArg : "");

    success = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, 0, (LPVOID)pEnv, NULL, &si, &pi);

    if (success) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);

        /* Return exit success tracking status instantly if interpreter processed the file correctly */
        if (exit_code == 0) {
            *(PULONG)pResult = 0;
            return NO_ERROR;
        }

        printf("[DOSCALLS] wineos2 failed with code %d. Trying native wine fallback...\n", (int)exit_code);
        fflush(stdout);
    }

    /* --- STEP 2: Standard native Wine execution path fallback (Win16/Win32/Win64/DOS binaries) --- */
    snprintf(cmd_line, sizeof(cmd_line), "\"%s\" %s", pPgmname, pArg ? pArg : "");

    success = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, 0, (LPVOID)pEnv, NULL, &si, &pi);

    if (success) {
        if (execFlags == 0) { /* EXEC_SYNC execution rules tracking path */
            WaitForSingleObject(pi.hProcess, INFINITE);
            GetExitCodeProcess(pi.hProcess, &exit_code);
            *(PULONG)pResult = exit_code;
            return NO_ERROR;
        } else { /* EXEC_ASYNC background execution decoupling */
            *(PULONG)pResult = pi.dwProcessId; /* Pass target PID parameters back safely */
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return NO_ERROR;
        }
    }

    /* If execution fails, safely write the faulting module name into pObjname buffer if provided */
    if (pObjname && cbObjname > 0) {
        /* FIX: Replaced banned strncpy with a safe, bounded memcpy for Wine compile compliance */
        size_t fail_len = min(cbObjname - 1, 11);
        memcpy(pObjname, "LAUNCH_FAIL", fail_len);
        pObjname[fail_len] = '\0';
    }

    return 2; /* ERROR_FILE_NOT_FOUND */
}

/* DosQueryAppType (#323) */
APIRET CDECL os2_DosQueryAppType(const char* pszName, PULONG pFlags) {
    if (!pszName || !pFlags) return 87; /* ERROR_INVALID_PARAMETER */
        /* 0x0002 = FAPPTYP_WINDOWCOMPAT (can happen on VIO window) */
        *pFlags = 0x0002;
    return NO_ERROR;
}

typedef uint32_t (CDECL *PFN_wineos2_dyn_load_module)(const char* mod_name, uint32_t* out_hmod);
typedef uint32_t (CDECL *PFN_wineos2_dyn_query_proc_addr)(uint32_t hmod, uint32_t ordinal, const char* proc_name, uint32_t* out_addr);

/* DosLoadModule (#318) */
APIRET CDECL os2_DosLoadModule(char* pszName, ULONG cbName, const char* pszModname, PULONG phmod) {
    HMODULE hCore;
    PFN_wineos2_dyn_load_module pfnDynLoad;
    uint32_t loaded_hmod = 0;
    uint32_t rc;

    if (!pszModname || !phmod) return 87; /* ERROR_INVALID_PARAMETER */

        hCore = GetModuleHandleA(NULL);
    pfnDynLoad = hCore ? (PFN_wineos2_dyn_load_module)GetProcAddress(hCore, "wineos2_dyn_load_module") : NULL;
    if (!pfnDynLoad) return 2; /* ERROR_FILE_NOT_FOUND */

        rc = pfnDynLoad(pszModname, &loaded_hmod);
    if (rc == 0) {
        *phmod = (ULONG)loaded_hmod;
        return NO_ERROR;
    }

    if (pszName && cbName > 0) {
        size_t len = strlen(pszModname);
        if (len >= cbName) len = cbName - 1;
        memcpy(pszName, pszModname, len);
        pszName[len] = '\0';
    }
    return (APIRET)rc;
}

/* DosQueryProcAddr (#321) */
APIRET CDECL os2_DosQueryProcAddr(ULONG hmod, ULONG ordinal, const char* pszName, PVOID* ppfn) {
    HMODULE hCore;
    PFN_wineos2_dyn_query_proc_addr pfnDynQuery;
    uint32_t resolved_addr = 0;
    uint32_t rc;

    if (!ppfn || hmod == 0) return 87; /* ERROR_INVALID_PARAMETER */

        hCore = GetModuleHandleA(NULL);
    pfnDynQuery = hCore ? (PFN_wineos2_dyn_query_proc_addr)GetProcAddress(hCore, "wineos2_dyn_query_proc_addr") : NULL;
    if (!pfnDynQuery) return 127; /* ERROR_PROC_NOT_FOUND */

        rc = pfnDynQuery((uint32_t)hmod, (uint32_t)ordinal, pszName, &resolved_addr);
    if (rc == 0) {
        *ppfn = (PVOID)(uintptr_t)resolved_addr;
        return NO_ERROR;
    }
    return (APIRET)rc;
}

/* DosFreeModule (#322) */
APIRET CDECL os2_DosFreeModule(ULONG hmod) {
    if (hmod == 0) return 6; /* ERROR_INVALID_HANDLE */

        /* Win32 subsystem DLLs have handles below 0x80000000; native OS/2 DLLs stay cached until exit */
        if (hmod < 0x80000000U) {
            FreeLibrary((HMODULE)(uintptr_t)hmod);
        }
        return NO_ERROR;
}

/* DosQueryModuleName (#320) */
APIRET CDECL os2_DosQueryModuleName(ULONG hmod, ULONG cbName, PCHAR pch) {
    if (!pch || cbName == 0) return 87; /* ERROR_INVALID_PARAMETER */

        HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_query_module_name pfnQueryName = hCore
    ? (PFN_wineos2_query_module_name)GetProcAddress(hCore, "wineos2_query_module_name")
    : NULL;

    if (pfnQueryName) {
        return (APIRET)pfnQueryName((uint32_t)hmod, (uint32_t)cbName, pch);
    }

    lstrcpynA(pch, "C:\\OS2APP.EXE", cbName);
    return NO_ERROR;
}

/* DosQueryModFromEIP (#418) */
APIRET CDECL os2_DosQueryModFromEIP(PULONG phMod, PULONG pObjNum, ULONG BuffLen,
                                    PCHAR pBuff, PULONG pOffset, ULONG Address) {
    if (phMod)   *phMod   = 0;
    if (pObjNum) *pObjNum = 0;
    if (pOffset) *pOffset = Address;
    if (pBuff && BuffLen > 0) {
        lstrcpynA(pBuff, "APP", BuffLen);
    }
    return NO_ERROR;
}

/* DosQueryModuleHandle (#319) - APIRET APIENTRY DosQueryModuleHandle(PCSZ pszModname, PHMODULE phmod) */
APIRET CDECL os2_DosQueryModuleHandle(const char* pszModname, PULONG phmod) {
    HMODULE hCore;
    PFN_wineos2_dyn_query_module_handle pfnDynHandle;
    uint32_t found_hmod = 0;
    uint32_t rc;

    if (!pszModname || !phmod || pszModname[0] == '\0') {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    hCore = GetModuleHandleA(NULL);
    pfnDynHandle = hCore
    ? (PFN_wineos2_dyn_query_module_handle)GetProcAddress(hCore, "wineos2_dyn_query_module_handle")
    : NULL;

    if (pfnDynHandle) {
        rc = pfnDynHandle(pszModname, &found_hmod);
        if (rc == 0) {
            *phmod = (ULONG)found_hmod;
            return NO_ERROR;
        }
        return (APIRET)rc; /* ex: 126 = ERROR_MOD_NOT_FOUND */
    }

    /* Fallback para módulos Win32 já carregados no processo */
    HMODULE hWinMod = GetModuleHandleA(pszModname);
    if (hWinMod) {
        *phmod = (ULONG)(uintptr_t)hWinMod;
        return NO_ERROR;
    }

    return 126; /* ERROR_MOD_NOT_FOUND */
}

/* ========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem Process Marshalling)
 * ========================================================================= */

uint16_t os2_Dos16ExecPgm(CPU286_Context* ctx) {
                uint16_t obj_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
                uint16_t obj_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                uint16_t cbObjName  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                uint16_t execFlags  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                uint16_t arg_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                uint16_t arg_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                uint16_t env_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                uint16_t env_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                uint16_t res_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                uint16_t res_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                /* FIX: Corrected semantic mapping pointers */
                char* host_objname  = (char*)mode16to32(obj_sel, obj_off);
                const char* host_arg = (const char*)mode16to32(arg_sel, arg_off);
                const char* host_env = (const char*)mode16to32(env_sel, env_off);
                void* host_result   = mode16to32(res_sel, res_off);

                if (!host_result) return 87; /* ERROR_INVALID_PARAMETER */

               /*
                * In OS/2 16-bit, the executable name path is actually passed via the
                * Application Name parameter, which often resides in the environment block
                * or is implicitly deduced. Assuming host_arg or a fallback mechanism provides the path.
                * We pass host_objname purely as the output buffer for failure tracking.
                */

               ULONG result32 = 0;

               /* Safely fallback to arg pointer if target program path isn't separate */
               const char* pgm_path = host_arg ? host_arg : "";

               APIRET rc = os2_DosExecPgm(host_objname, (ULONG)cbObjName, (ULONG)execFlags, host_arg, host_env, &result32, pgm_path);

                if (rc == NO_ERROR) {
                    /* Unpack and bind 32-bit results back onto 16-bit RESULTCODES (TermCode + ResultCode layouts) */
                    *(uint32_t*)host_result = result32;
                    }

                return (uint16_t)rc;
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Process Marshalling)
 * ========================================================================= */

uint32_t os2_Dos32ExecPgm(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosExecPgm(
        (char *)(uintptr_t)args[0],       /* pObjname */
                          args[1],                          /* cbObjname */
                          args[2],                          /* execFlags */
                          (const char *)(uintptr_t)args[3], /* pArg */
                          (const char *)(uintptr_t)args[4], /* pEnv */
                          (PVOID)(uintptr_t)args[5],        /* pResult */
                          (const char *)(uintptr_t)args[6]  /* pPgmname */
    );
}

uint32_t os2_Dos32QueryAppType(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryAppType(
        (const char *)(uintptr_t)args[0], /* pszName */
                               (PULONG)(uintptr_t)args[1]        /* pFlags */
    );
}

uint32_t os2_Dos32LoadModule(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosLoadModule(
        (char *)(uintptr_t)args[0],       /* pszName */
                             args[1],                          /* cbName */
                             (const char *)(uintptr_t)args[2], /* pszModname */
                             (PULONG)(uintptr_t)args[3]        /* phmod */
    );
}

uint32_t os2_Dos32QueryProcAddr(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryProcAddr(
        args[0],                          /* hmod */
        args[1],                          /* ordinal */
        (const char *)(uintptr_t)args[2], /* pszName */
                                (PVOID *)(uintptr_t)args[3]       /* ppfn */
    );
}

uint32_t os2_Dos32FreeModule(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosFreeModule(args[0]);    /* hmod */
}

uint32_t os2_Dos32QueryModuleName(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryModuleName(args[0], args[1], (PCHAR)(uintptr_t)args[2]);
}

uint32_t os2_Dos32QueryModFromEIP(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryModFromEIP(
        (PULONG)(uintptr_t)args[0],
                                  (PULONG)(uintptr_t)args[1],
                                  args[2],
                                  (PCHAR)(uintptr_t)args[3],
                                  (PULONG)(uintptr_t)args[4],
                                  args[5]
    );
}

uint32_t os2_Dos32QueryModuleHandle(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryModuleHandle(
        (const char *)(uintptr_t)args[0], /* pszModname */
                                    (PULONG)(uintptr_t)args[1]        /* phmod */
    );
}
