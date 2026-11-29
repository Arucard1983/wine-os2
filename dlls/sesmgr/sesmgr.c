/*
 *  sesmgr_main.c - OS/2 16/32-bit Session Manager Subsystem Simulation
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

OS2_LDT_ENTRY* virtual_ldt = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* =========================================================================
 * OS/2 SESSION MANAGER STRUCTURES (STARTDATA 32-bit & 16-bit)
 * ========================================================================= */
#pragma pack(push, 1)

typedef struct _STARTDATA32 {
    USHORT Length;        /* Structure length (24, 30, 32, 50, or 60 bytes) */
    USHORT Related;       /* 0 = Independent, 1 = Child session */
    USHORT FgBg;          /* 0 = Foreground, 1 = Background */
    USHORT TraceOpt;      /* 0 = No trace, 1 = Trace */
    PSZ    PgmTitle;      /* Program title string pointer */
    PSZ    PgmName;       /* Program path/filename pointer */
    PBYTE  PgmInputs;     /* Command line arguments pointer */
    PBYTE  TermQ;         /* Termination queue name pointer */
    PBYTE  Environment;   /* Environment block pointer */
    USHORT InheritOpt;    /* 0 = Inherit from Shell, 1 = Inherit from Parent */
    USHORT SessionType;   /* 0 = Default, 1 = FS, 2 = VIO, 3 = PM, 4 = VDM */
    PSZ    IconFile;      /* Icon filename pointer */
    ULONG  PgmHandle;     /* Program handle */
    USHORT PgmControl;    /* Initial window state flags */
    USHORT InitXPos;      /* Initial X coordinate */
    USHORT InitYPos;      /* Initial Y coordinate */
    USHORT InitXSize;     /* Initial width */
    USHORT InitYSize;     /* Initial height */
    USHORT Reserved;      /* Reserved (0) */
    PSZ    ObjectBuffer;  /* Buffer for failing module name */
    ULONG  ObjectBuffLen; /* Length of ObjectBuffer */
} STARTDATA32, *PSTARTDATA32;

typedef struct _STARTDATA16 {
    USHORT     Length;
    USHORT     Related;
    USHORT     FgBg;
    USHORT     TraceOpt;
    OS2_SEGPTR PgmTitle;
    OS2_SEGPTR PgmName;
    OS2_SEGPTR PgmInputs;
    OS2_SEGPTR TermQ;
    OS2_SEGPTR Environment;
    USHORT     InheritOpt;
    USHORT     SessionType;
    OS2_SEGPTR IconFile;
    ULONG      PgmHandle;
    USHORT     PgmControl;
    USHORT     InitXPos;
    USHORT     InitYPos;
    USHORT     InitXSize;
    USHORT     InitYSize;
} STARTDATA16, *PSTARTDATA16;

#pragma pack(pop)

/* =========================================================================
 * INTERNAL SESSION TRACKING TABLE
 * ========================================================================= */
#define MAX_OS2_SESSIONS 64

typedef struct {
    bool   in_use;
    ULONG  sid;
    ULONG  pid;
    HANDLE hProcess;
} OS2_SESSION_RECORD;

static OS2_SESSION_RECORD g_sessions[MAX_OS2_SESSIONS];
static ULONG g_next_sid = 2; /* SID 1 is the current root session */

static ULONG sesmgr_register_session(HANDLE hProc, DWORD pid) {
    for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
        if (!g_sessions[i].in_use) {
            g_sessions[i].in_use   = true;
            g_sessions[i].sid      = g_next_sid++;
            g_sessions[i].pid      = pid;
            g_sessions[i].hProcess = hProc;
            return g_sessions[i].sid;
        }
    }
    return 0;
}

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem - Session Manager APIs)
 * ========================================================================= */

/* DosStartSession (#17) */
APIRET CDECL os2_DosStartSession(PSTARTDATA32 psd, PULONG pidSession, PULONG ppid) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd_line[MAX_PATH * 2];

    if (!psd || psd->Length < 24 || !psd->PgmName) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    const char* pgm_name  = psd->PgmName;
    const char* pgm_args  = (psd->Length >= 28 && psd->PgmInputs) ? (const char*)psd->PgmInputs : "";
    LPVOID env_block      = (psd->Length >= 36 && psd->Environment) ? (LPVOID)psd->Environment : NULL;

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (psd->Length >= 32 && psd->PgmTitle) {
        si.lpTitle = psd->PgmTitle;
    }
    memset(&pi, 0, sizeof(pi));

    /* Launch target through wineos2.exe executive loader first */
    snprintf(cmd_line, sizeof(cmd_line), "wineos2.exe \"%s\" %s", pgm_name, pgm_args);

    DWORD creation_flags = CREATE_NEW_CONSOLE;
    if (psd->FgBg == 1) { /* Background session */
        creation_flags |= CREATE_NO_WINDOW;
    }

    BOOL ok = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, creation_flags, env_block, NULL, &si, &pi);
    if (!ok) {
        /* Fallback: direct Win32/Wine execution */
        snprintf(cmd_line, sizeof(cmd_line), "\"%s\" %s", pgm_name, pgm_args);
        ok = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, creation_flags, env_block, NULL, &si, &pi);
    }

    if (!ok) {
        if (psd->Length >= 60 && psd->ObjectBuffer && psd->ObjectBuffLen > 0) {
            snprintf(psd->ObjectBuffer, psd->ObjectBuffLen, "%s", pgm_name);
        }
        return 2; /* ERROR_FILE_NOT_FOUND */
    }

    ULONG sid = sesmgr_register_session(pi.hProcess, pi.dwProcessId);
    CloseHandle(pi.hThread);

    if (pidSession) *pidSession = sid;
    if (ppid)       *ppid       = pi.dwProcessId;

    printf("[SESMGR] DosStartSession -> Pgm='%s' | SID=%lu | PID=%lu\n",
           pgm_name, sid, pi.dwProcessId);
    fflush(stdout);

    return NO_ERROR;
}

/* DosSelectSession (#14) */
APIRET CDECL os2_DosSelectSession(ULONG idSession) {
    /* In Wine/Win32 console subsystem, foreground switching is handled by the window manager */
    printf("[SESMGR] DosSelectSession -> SID=%lu\n", idSession);
    fflush(stdout);
    return NO_ERROR;
}

/* DosStopSession (#15) */
APIRET CDECL os2_DosStopSession(ULONG scope, ULONG idSession) {
    /* scope: 0 = STOP_SESSION_SPECIFIED, 1 = STOP_SESSION_ALL */
    for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
        if (g_sessions[i].in_use && (scope == 1 || g_sessions[i].sid == idSession)) {
            if (g_sessions[i].hProcess) {
                TerminateProcess(g_sessions[i].hProcess, 0);
                CloseHandle(g_sessions[i].hProcess);
            }
            g_sessions[i].in_use   = false;
            g_sessions[i].sid      = 0;
            g_sessions[i].pid      = 0;
            g_sessions[i].hProcess = NULL;
            if (scope == 0) return NO_ERROR;
        }
    }
    return (scope == 1) ? NO_ERROR : 369; /* ERROR_SMG_INVALID_SESSION_ID */
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - Pascal Stack Marshalling)
 * ========================================================================= */

/* Dos16StartSession (#17) - Pascal: (PSTARTDATA psd, PUSHORT pidSession, PUSHORT ppid) -> 12 bytes */
uint16_t os2_Dos16StartSession(CPU286_Context* ctx) {
    uint16_t psd_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t psd_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t sid_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t sid_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pid_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pid_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    PSTARTDATA16 sd16   = (PSTARTDATA16)mode16to32(psd_sel, psd_off);
    uint16_t* host_sid  = (uint16_t*)mode16to32(sid_sel, sid_off);
    uint16_t* host_pid  = (uint16_t*)mode16to32(pid_sel, pid_off);

    if (!sd16 || sd16->Length < 18) return 87;

    STARTDATA32 sd32;
    memset(&sd32, 0, sizeof(sd32));
    sd32.Length   = sizeof(STARTDATA32);
    sd32.Related  = sd16->Related;
    sd32.FgBg     = sd16->FgBg;
    sd32.TraceOpt = sd16->TraceOpt;

    if (sd16->PgmTitle) {
        sd32.PgmTitle = (PSZ)mode16to32((uint16_t)(sd16->PgmTitle >> 16), (uint16_t)(sd16->PgmTitle & 0xFFFF));
    }
    if (sd16->PgmName) {
        sd32.PgmName = (PSZ)mode16to32((uint16_t)(sd16->PgmName >> 16), (uint16_t)(sd16->PgmName & 0xFFFF));
    }
    if (sd16->Length >= 24 && sd16->PgmInputs) {
        sd32.PgmInputs = (PBYTE)mode16to32((uint16_t)(sd16->PgmInputs >> 16), (uint16_t)(sd16->PgmInputs & 0xFFFF));
    }
    if (sd16->Length >= 32 && sd16->Environment) {
        sd32.Environment = (PBYTE)mode16to32((uint16_t)(sd16->Environment >> 16), (uint16_t)(sd16->Environment & 0xFFFF));
    }
    if (sd16->Length >= 36) {
        sd32.InheritOpt  = sd16->InheritOpt;
        sd32.SessionType = sd16->SessionType;
    }

    ULONG sid32 = 0, pid32 = 0;
    APIRET rc = os2_DosStartSession(&sd32, &sid32, &pid32);
    if (rc == NO_ERROR) {
        if (host_sid) *host_sid = (uint16_t)sid32;
        if (host_pid) *host_pid = (uint16_t)pid32;
    }
    return (uint16_t)rc;
}

/* Dos16SelectSession (#14) - Pascal: (USHORT idSession, ULONG ulReserved) -> 6 bytes */
uint16_t os2_Dos16SelectSession(CPU286_Context* ctx) {
    uint16_t sid = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    return (uint16_t)os2_DosSelectSession((ULONG)sid);
}

/* Dos16StopSession (#15) - Pascal: (USHORT fScope, USHORT idSession, ULONG ulReserved) -> 8 bytes */
uint16_t os2_Dos16StopSession(CPU286_Context* ctx) {
    uint16_t scope = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t sid   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    return (uint16_t)os2_DosStopSession((ULONG)scope, (ULONG)sid);
}

/* =========================================================================
 • * 32-BIT EMULATED CORES (LX Subsystem - _System Stack Marshalling)
 • ========================================================================= */
uint32_t os2_Dos32StartSession(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosStartSession(
        (PSTARTDATA32)(uintptr_t)args,
                               (PULONG)(uintptr_t)args,
                               (PULONG)(uintptr_t)args
    );
}
uint32_t os2_Dos32SelectSession(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSelectSession(args);
}
uint32_t os2_Dos32StopSession(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosStopSession(args, args);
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
        /* 16-bit NE Callgates (Official SESMGR Ordinals) */
        pfnRegister("SESMGR", 14, "DOSSELECTSESSION", 6,  os2_Dos16SelectSession);
        pfnRegister("SESMGR", 15, "DOSSTOPSESSION",   8,  os2_Dos16StopSession);
        pfnRegister("SESMGR", 17, "DOSSTARTSESSION",  12, os2_Dos16StartSession);
        /* 32-bit LX Syscalls (Official SESMGR Ordinals) */
        pfnRegister32("SESMGR", 14, "DOSSELECTSESSION", os2_Dos32SelectSession);
        pfnRegister32("SESMGR", 15, "DOSSTOPSESSION",   os2_Dos32StopSession);
        pfnRegister32("SESMGR", 17, "DOSSTARTSESSION",  os2_Dos32StartSession);
        printf("[Sesmgr] Autonomous 16/32-bit Session Manager registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}
