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
#include <ctype.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

typedef uint32_t (CDECL *PFN_wineos2_query_module_name)(uint32_t hmod, uint32_t cbName, char *pch);
typedef uint32_t (CDECL *PFN_wineos2_dyn_query_module_handle)(const char* mod_name, uint32_t* out_hmod);

/* =========================================================================
 * OS/2 SESSION MANAGEMENT STRUCTURES & CONSTANTS
 * ========================================================================= */
#define ERROR_SMG_SESSION_NOT_FOUND  369
#define ERROR_SMG_NOT_BOUND          372
#define ERROR_SMG_INVALID_SESSION_ID 455
#define ERROR_SMG_INVALID_STOP_OPT   458

#define SSF_RELATED_INDEPENDENT      0
#define SSF_RELATED_CHILD            1

#define SSF_FGBG_FORE                0
#define SSF_FGBG_BACK                1

#define STOP_SESSION_SPECIFIED       0
#define STOP_SESSION_ALL             1

#pragma pack(push, 1)
typedef struct _OS2_STARTDATA32 {
    USHORT Length;
    USHORT Related;
    USHORT FgBg;
    USHORT TraceOpt;
    PSZ    PgmTitle;
    PSZ    PgmName;
    PBYTE  PgmInputs;
    PBYTE  TermQ;
    PBYTE  Environment;
    USHORT InheritOpt;
    USHORT SessionType;
    PSZ    IconFile;
    ULONG  PgmHandle;
    USHORT PgmControl;
    USHORT InitXPos;
    USHORT InitYPos;
    USHORT InitXSize;
    USHORT InitYSize;
    USHORT Reserved;
    PSZ    ObjectBuffer;
    ULONG  ObjectBuffLen;
} OS2_STARTDATA32, *POS2_STARTDATA32;

typedef struct _OS2_STARTDATA16 {
    USHORT   Length;
    USHORT   Related;
    USHORT   FgBg;
    USHORT   TraceOpt;
    uint32_t PgmTitle;      /* Far Ptr 16:16 */
    uint32_t PgmName;       /* Far Ptr 16:16 */
    uint32_t PgmInputs;     /* Far Ptr 16:16 */
    uint32_t TermQ;         /* Far Ptr 16:16 */
    uint32_t Environment;   /* Far Ptr 16:16 */
    USHORT   InheritOpt;
    USHORT   SessionType;
    uint32_t IconFile;      /* Far Ptr 16:16 */
    ULONG    PgmHandle;
    USHORT   PgmControl;
    USHORT   InitXPos;
    USHORT   InitYPos;
    USHORT   InitXSize;
    USHORT   InitYSize;
} OS2_STARTDATA16, *POS2_STARTDATA16;

typedef struct _OS2_STATUSDATA {
    USHORT Length;
    USHORT SelectInd;
    USHORT BondInd;
} OS2_STATUSDATA, *POS2_STATUSDATA;
#pragma pack(pop)

#define MAX_OS2_SESSIONS 64

typedef struct {
    bool   in_use;
    ULONG  sess_id;
    HANDLE hProcess;
    DWORD  dwProcessId;
    USHORT session_type;
    BOOL   related;
    USHORT select_ind;
    USHORT bond_ind;
} OS2_SESSION_ENTRY;

static OS2_SESSION_ENTRY g_session_table[MAX_OS2_SESSIONS];
static ULONG g_next_session_id = 1;

/* =========================================================================
 * BINARY & BUILTIN ROUTING HELPER (Wine Win32 vs Wine-OS/2 LX/NE)
 * ========================================================================= */
static BOOL should_use_native_wine(const char* pgm_path) {
    if (!pgm_path || pgm_path[0] == '\0') return TRUE;

    /* 1. Extract base filename (strip directory path) */
    const char* base = pgm_path;
    const char* p1 = strrchr(pgm_path, '\\');
    const char* p2 = strrchr(pgm_path, '/');
    if (p1 && p1 + 1 > base) base = p1 + 1;
    if (p2 && p2 + 1 > base) base = p2 + 1;

    /* 2. Mandatory Win32 Wine builtins (CMD, PMSHELL, REXX) */
    if (_stricmp(base, "cmd.exe")     == 0 || _stricmp(base, "cmd")     == 0 ||
        _stricmp(base, "pmshell.exe") == 0 || _stricmp(base, "pmshell") == 0 ||
        _stricmp(base, "rexx.exe")    == 0 || _stricmp(base, "rexx")    == 0) {
        return TRUE;
    }

    /* 3. Basic header inspection to avoid launching PE/Win16 binaries in wineos2.exe */
    char resolved[MAX_PATH] = { 0 };
    if (SearchPathA(NULL, pgm_path, ".exe", sizeof(resolved), resolved, NULL) == 0) {
        lstrcpynA(resolved, pgm_path, sizeof(resolved));
    }

    HANDLE hFile = CreateFileA(resolved, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        return TRUE; /* Let CreateProcessA handle resolution/errors */
    }

    BYTE hdr[64] = { 0 };
    DWORD read = 0;
    BOOL is_win_or_dos = TRUE;

    if (ReadFile(hFile, hdr, sizeof(hdr), &read, NULL) && read >= 2) {
        /* Pure LX/LE without MZ stub */
        if ((hdr[0] == 'L' && hdr[1] == 'X') || (hdr[0] == 'L' && hdr[1] == 'E')) {
            is_win_or_dos = FALSE;
        }
        /* MZ stub -> check e_lfanew at 0x3C */
        else if (hdr[0] == 'M' && hdr[1] == 'Z' && read >= 64) {
            DWORD ext_off = *(DWORD*)&hdr[0x3C];
            if (ext_off > 0 && ext_off < 0x100000 &&
                SetFilePointer(hFile, (LONG)ext_off, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER) {
                BYTE ext[64] = { 0 };
                if (ReadFile(hFile, ext, sizeof(ext), &read, NULL) && read >= 2) {
                    if ((ext[0] == 'L' && ext[1] == 'X') || (ext[0] == 'L' && ext[1] == 'E')) {
                        is_win_or_dos = FALSE; /* 32-bit OS/2 */
                    } else if (ext[0] == 'N' && ext[1] == 'E' && read >= 0x37) {
                        /* NE Target OS byte at offset 0x36: 0x01 = OS/2, 0x02 = Windows */
                        if (ext[0x36] == 0x01) {
                            is_win_or_dos = FALSE; /* 16-bit OS/2 */
                        }
                    }
                }
            }
        }
    }

    CloseHandle(hFile);
    return is_win_or_dos;
}

/* =========================================================================
 * TERMQ (OS/2 SESSION TERMINATION QUEUE) WATCHER VIA NT NAMED PIPES
 * ========================================================================= */
#pragma pack(push, 1)
typedef struct _OS2_TERMQ_PIPE_PKT {
    ULONG  pid;
    ULONG  event_code;   /* 0 = Session termination event */
    ULONG  priority;
    ULONG  cb_data;      /* 4 bytes (idSession + usReturnCode) */
    USHORT idSession;
    USHORT usReturnCode;
} OS2_TERMQ_PIPE_PKT;
#pragma pack(pop)

typedef struct {
    HANDLE hProcess;
    ULONG  sess_id;
    char   term_queue[MAX_PATH];
} OS2_TERMQ_WATCH_CTX;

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

static void WINAPI os2_termq_watcher_thread(LPVOID lpParam) {
    OS2_TERMQ_WATCH_CTX* ctx = (OS2_TERMQ_WATCH_CTX*)lpParam;
    if (!ctx) RtlExitUserThread(0);

    NtWaitForSingleObject(ctx->hProcess, FALSE, NULL);

    DWORD exit_code = 0;
    GetExitCodeProcess(ctx->hProcess, &exit_code);
    NtClose(ctx->hProcess);

    if (ctx->term_queue[0] != '\0') {
        char pipe_name[MAX_PATH * 2];
        build_os2_queue_pipe_name(ctx->term_queue, pipe_name, sizeof(pipe_name));

        HANDLE hPipe = CreateFileA(pipe_name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) {
            DWORD pipe_mode = PIPE_READMODE_MESSAGE;
            SetNamedPipeHandleState(hPipe, &pipe_mode, NULL, NULL);

            OS2_TERMQ_PIPE_PKT pkt;
            pkt.pid          = GetCurrentProcessId();
            pkt.event_code   = 0; /* Event 0: Session terminated */
            pkt.priority     = 0;
            pkt.cb_data      = sizeof(USHORT) * 2;
            pkt.idSession    = (USHORT)(ctx->sess_id & 0xFFFF);
            pkt.usReturnCode = (USHORT)(exit_code & 0xFFFF);

            DWORD written = 0;
            WriteFile(hPipe, &pkt, sizeof(pkt), &written, NULL);
            CloseHandle(hPipe);

            printf("[DOSCALLS-SESS] TermQ '%s' notified -> SessID=%u | RC=%u\n",
                   ctx->term_queue, pkt.idSession, pkt.usReturnCode);
            fflush(stdout);
        }
    }

    free(ctx);
    RtlExitUserThread(0);
}

/* Helper to handle arguments to secundary programs */
static void format_os2_args_to_cmdline(const char* pPgmname, const char* pArg, char* out_cmd, size_t max_len) {
    if (!pArg || pArg[0] == '\0') {
        snprintf(out_cmd, max_len, "\"%s\"", pPgmname);
        return;
    }

    size_t argv0_len = strlen(pArg);
    const char* real_args = pArg + argv0_len + 1;

    if (real_args[0] != '\0') {
        snprintf(out_cmd, max_len, "\"%s\" %s", pPgmname, real_args);
    } else {
        snprintf(out_cmd, max_len, "\"%s\"", pPgmname);
    }
}

/* =========================================================================
 * UPDATED DosExecPgm (#283)
 * ========================================================================= */
APIRET CDECL os2_DosExecPgm(char* pObjname, ULONG cbObjname, ULONG execFlags,
                            const char* pArg, const char* pEnv, PVOID pResult, const char* pPgmname) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd_line[MAX_PATH * 4];
    char args_only[MAX_PATH * 2];
    BOOL success = FALSE;
    DWORD exit_code = 0;

    if (!pPgmname || !pResult) return 87; /* ERROR_INVALID_PARAMETER */

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    /* Extrai os argumentos após o argv[0]\0 do OS/2 */
    args_only[0] = '\0';
    if (pArg && pArg[0] != '\0') {
        const char* sub = pArg + strlen(pArg) + 1;
        if (sub[0] != '\0') {
            lstrcpynA(args_only, sub, sizeof(args_only));
        }
    }

    BOOL force_wine = should_use_native_wine(pPgmname);

    /* --- STEP 1: OS/2 LX/NE Interpreter Loader --- */
    if (!force_wine) {
        if (args_only[0] != '\0') {
            snprintf(cmd_line, sizeof(cmd_line), "wineos2.exe \"%s\" %s", pPgmname, args_only);
        } else {
            snprintf(cmd_line, sizeof(cmd_line), "wineos2.exe \"%s\"", pPgmname);
        }

        success = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, 0, (LPVOID)pEnv, NULL, &si, &pi);

        if (success) {
            if (execFlags == 0) { /* EXEC_SYNC */
                WaitForSingleObject(pi.hProcess, INFINITE);
                GetExitCodeProcess(pi.hProcess, &exit_code);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                *(PULONG)pResult = exit_code;
                return NO_ERROR;
            } else { /* EXEC_ASYNC / EXEC_ASYNCRESULT */
                *(PULONG)pResult = pi.dwProcessId;
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                return NO_ERROR;
            }
        }
    }

    /* --- STEP 2: Native Wine Win32/Win16/DOS Execution (CMD, PMSHELL, REXX, PE) --- */
    format_os2_args_to_cmdline(pPgmname, pArg, cmd_line, sizeof(cmd_line));
    success = CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, 0, (LPVOID)pEnv, NULL, &si, &pi);

    if (success) {
        if (execFlags == 0) { /* EXEC_SYNC */
            WaitForSingleObject(pi.hProcess, INFINITE);
            GetExitCodeProcess(pi.hProcess, &exit_code);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            *(PULONG)pResult = exit_code;
            return NO_ERROR;
        } else { /* EXEC_ASYNC */
            *(PULONG)pResult = pi.dwProcessId;
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
            return NO_ERROR;
        }
    }

    if (pObjname && cbObjname > 0) {
        size_t fail_len = min(cbObjname - 1, 11);
        memcpy(pObjname, "LAUNCH_FAIL", fail_len);
        pObjname[fail_len] = '\0';
    }

    return 2; /* ERROR_FILE_NOT_FOUND */
}

/* =========================================================================
 * 32-BIT SESSION MANAGEMENT CORES (#669, #670, #671, #672)
 * ========================================================================= */

/* DosStartSession (#669) */
APIRET CDECL os2_DosStartSession(POS2_STARTDATA32 psd, PULONG pidSession, PULONG pidProcess) {
    if (!psd || psd->Length < 24 || !psd->PgmName) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    int slot = -1;
    for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
        if (g_session_table[i].in_use &&
            WaitForSingleObject(g_session_table[i].hProcess, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_session_table[i].hProcess);
            g_session_table[i].in_use = false;
        }
        if (!g_session_table[i].in_use && slot < 0) {
            slot = i;
        }
    }

    if (slot < 0) return 8; /* ERROR_NOT_ENOUGH_MEMORY */

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char cmd_line[MAX_PATH * 2];

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (psd->Length >= 18 && psd->PgmTitle) {
        si.lpTitle = psd->PgmTitle;
    }
    if (psd->FgBg == SSF_FGBG_BACK) {
        si.dwFlags |= STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_SHOWMINNOACTIVE;
    }

    const char* args = (psd->Length >= 26 && psd->PgmInputs) ? (const char*)psd->PgmInputs : "";
    LPVOID env_ptr   = (psd->Length >= 34) ? (LPVOID)psd->Environment : NULL;

    /* SessionType 4/5 = Win-OS/2, or builtin/PE -> run directly via Wine */
    BOOL use_wine = (psd->Length >= 38 && (psd->SessionType == 4 || psd->SessionType == 5)) ||
                    should_use_native_wine(psd->PgmName);

    if (use_wine) {
        snprintf(cmd_line, sizeof(cmd_line), "\"%s\" %s", psd->PgmName, args);
    } else {
        snprintf(cmd_line, sizeof(cmd_line), "wineos2.exe \"%s\" %s", psd->PgmName, args);
    }

    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE, CREATE_NEW_CONSOLE, env_ptr, NULL, &si, &pi)) {
        return 2; /* ERROR_FILE_NOT_FOUND */
    }

    CloseHandle(pi.hThread);

    ULONG assigned_sess = g_next_session_id++;
    g_session_table[slot].in_use       = true;
    g_session_table[slot].sess_id      = assigned_sess;
    g_session_table[slot].hProcess     = pi.hProcess;
    g_session_table[slot].dwProcessId  = pi.dwProcessId;
    g_session_table[slot].session_type = (psd->Length >= 38) ? psd->SessionType : 0;
    g_session_table[slot].related      = (psd->Related == SSF_RELATED_CHILD) ? TRUE : FALSE;
    g_session_table[slot].select_ind   = 0;
    g_session_table[slot].bond_ind     = 0;

    if (psd->Length >= 30 && psd->TermQ && ((const char*)psd->TermQ)[0] != '\0') {
        HANDLE hWatchProc = NULL;
        if (DuplicateHandle(GetCurrentProcess(), pi.hProcess,
                            GetCurrentProcess(), &hWatchProc,
                            SYNCHRONIZE | PROCESS_QUERY_INFORMATION, FALSE, 0)) {
            OS2_TERMQ_WATCH_CTX* wctx = (OS2_TERMQ_WATCH_CTX*)calloc(1, sizeof(OS2_TERMQ_WATCH_CTX));
            if (wctx) {
                wctx->hProcess = hWatchProc;
                wctx->sess_id  = assigned_sess;
                lstrcpynA(wctx->term_queue, (const char*)psd->TermQ, sizeof(wctx->term_queue));

                HANDLE hWatchThread = NULL;
                CLIENT_ID cid = {0};
                if (RtlCreateUserThread(GetCurrentProcess(), NULL, FALSE, 0, 0, 0,
                                        os2_termq_watcher_thread, wctx, &hWatchThread, &cid) == STATUS_SUCCESS) {
                    NtClose(hWatchThread);
                } else {
                    NtClose(hWatchProc);
                    free(wctx);
                }
            } else {
                NtClose(hWatchProc);
            }
        }
    }

    if (pidSession) *pidSession = assigned_sess;
    if (pidProcess) *pidProcess = pi.dwProcessId;

    printf("[DOSCALLS-SESS] DosStartSession -> SessID=%lu | PID=%lu | Pgm='%s' (%s)\n",
           assigned_sess, pi.dwProcessId, psd->PgmName, use_wine ? "Wine-Win32" : "Wine-OS2");
    fflush(stdout);

    return NO_ERROR;
}

static BOOL CALLBACK enum_focus_session_wnd(HWND hwnd, LPARAM lParam) {
DWORD target_pid = (DWORD)lParam;
DWORD wnd_pid = 0;
GetWindowThreadProcessId(hwnd, &wnd_pid);
if (wnd_pid == target_pid && IsWindowVisible(hwnd)) {
if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
SetForegroundWindow(hwnd);
return FALSE;
}
return TRUE;
}

/* DosSelectSession (#670) */
APIRET CDECL os2_DosSelectSession(ULONG idSession) {
if (idSession == 0) {
EnumWindows(enum_focus_session_wnd, (LPARAM)GetCurrentProcessId());
return NO_ERROR;
}
for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
if (g_session_table[i].in_use && g_session_table[i].sess_id == idSession) {
EnumWindows(enum_focus_session_wnd, (LPARAM)g_session_table[i].dwProcessId);
return NO_ERROR;
}
}
return ERROR_SMG_SESSION_NOT_FOUND;
}

/* DosSetSession (#671) */
APIRET CDECL os2_DosSetSession(ULONG idSession, POS2_STATUSDATA psd) {
    if (!psd || psd->Length < sizeof(OS2_STATUSDATA)) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
        if (g_session_table[i].in_use && g_session_table[i].sess_id == idSession) {
            if (!g_session_table[i].related) {
                return ERROR_SMG_NOT_BOUND;
            }
            if (psd->SelectInd != 0) g_session_table[i].select_ind = psd->SelectInd;
            if (psd->BondInd   != 0) g_session_table[i].bond_ind   = psd->BondInd;
            return NO_ERROR;
        }
    }

    return ERROR_SMG_SESSION_NOT_FOUND;
}

/* DosStopSession (#672) */
APIRET CDECL os2_DosStopSession(ULONG scope, ULONG idSession) {
if (scope == STOP_SESSION_SPECIFIED) {
for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
if (g_session_table[i].in_use && g_session_table[i].sess_id == idSession) {
TerminateProcess(g_session_table[i].hProcess, 0);
CloseHandle(g_session_table[i].hProcess);
g_session_table[i].in_use = false;
return NO_ERROR;
}
}
return ERROR_SMG_SESSION_NOT_FOUND;
} else if (scope == STOP_SESSION_ALL) {
for (int i = 0; i < MAX_OS2_SESSIONS; i++) {
if (g_session_table[i].in_use && g_session_table[i].related) {
TerminateProcess(g_session_table[i].hProcess, 0);
CloseHandle(g_session_table[i].hProcess);
g_session_table[i].in_use = false;
}
}
return NO_ERROR;
}
return ERROR_SMG_INVALID_STOP_OPT;
}

/* =========================================================================
 * 32-BIT OTHER PROC FUNCTIONS
 * ========================================================================= */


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

    /* Fallback to Win32 modules already loaded in process */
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

/* Dos16ExecPgm (#144) - Pascal 16-bit (24 bytes total):
 * [SP+22..20] = pObjname  (Far Ptr 16:16)
 * [SP+18]     = cbObjname (SHORT)
 * [SP+16]     = execFlags (USHORT)
 * [SP+14..12] = pArg      (Far Ptr 16:16)
 * [SP+10..8]  = pEnv      (Far Ptr 16:16)
 * [SP+6..4]   = pResult   (Far Ptr 16:16)
 * [SP+2..0]   = pPgmname  (Far Ptr 16:16) */
uint16_t os2_Dos16ExecPgm(CPU286_Context* ctx) {
    uint16_t obj_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
    uint16_t obj_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
    uint16_t cbObjName = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t execFlags = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t arg_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t arg_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t env_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t env_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t res_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t res_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pgm_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pgm_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    char* host_objname    = (obj_sel != 0) ? (char*)mode16to32(obj_sel, obj_off) : NULL;
    const char* host_arg  = (arg_sel != 0) ? (const char*)mode16to32(arg_sel, arg_off) : NULL;
    const char* host_env  = (env_sel != 0) ? (const char*)mode16to32(env_sel, env_off) : NULL;
    uint16_t* host_result = (res_sel != 0) ? (uint16_t*)mode16to32(res_sel, res_off) : NULL;
    const char* host_pgm  = (pgm_sel != 0) ? (const char*)mode16to32(pgm_sel, pgm_off) : NULL;

    if (!host_pgm || !host_result) return 87; /* ERROR_INVALID_PARAMETER */

    ULONG result32 = 0;
    APIRET rc = os2_DosExecPgm(host_objname, (ULONG)cbObjName, (ULONG)execFlags,
                               host_arg, host_env, &result32, host_pgm);

    if (rc == NO_ERROR) {
        host_result[0] = 0; /* TC_EXIT */
        host_result[1] = (uint16_t)(result32 & 0xFFFF);
    }

    return (uint16_t)rc;
}


static void* resolve_far16(uint32_t far_ptr) {
if (far_ptr == 0) return NULL;
uint16_t sel = (uint16_t)(far_ptr >> 16);
uint16_t off = (uint16_t)(far_ptr & 0xFFFF);
if ((sel >> 3) == 0) return NULL;
return mode16to32(sel, off);
}

/* Dos16StartSession (#702) - Pascal: (PSTARTDATA pStartData, PUSHORT pidSession, PUSHORT pidProcess) -> 12 bytes */
uint16_t os2_Dos16StartSession(CPU286_Context* ctx) {
uint16_t sd_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
uint16_t sd_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
uint16_t sess_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
uint16_t sess_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t pid_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t pid_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
POS2_STARTDATA16 sd16 = (POS2_STARTDATA16)mode16to32(sd_sel, sd_off);
uint16_t* host_sess   = (uint16_t*)mode16to32(sess_sel, sess_off);
uint16_t* host_pid    = (uint16_t*)mode16to32(pid_sel, pid_off);
if (!sd16 || sd16->Length < 16) return 87;
OS2_STARTDATA32 sd32;
memset(&sd32, 0, sizeof(sd32));
sd32.Length      = sizeof(OS2_STARTDATA32);
sd32.Related     = sd16->Related;
sd32.FgBg        = sd16->FgBg;
sd32.TraceOpt    = sd16->TraceOpt;
sd32.PgmTitle    = (PSZ)resolve_far16(sd16->PgmTitle);
sd32.PgmName     = (PSZ)resolve_far16(sd16->PgmName);
sd32.PgmInputs   = (PBYTE)resolve_far16(sd16->PgmInputs);
sd32.TermQ       = (PBYTE)resolve_far16(sd16->TermQ);
if (sd16->Length >= 32) sd32.Environment = (PBYTE)resolve_far16(sd16->Environment);
if (sd16->Length >= 34) sd32.InheritOpt  = sd16->InheritOpt;
if (sd16->Length >= 36) sd32.SessionType = sd16->SessionType;
ULONG sess32 = 0, pid32 = 0;
APIRET rc = os2_DosStartSession(&sd32, &sess32, &pid32);
if (rc == NO_ERROR) {
if (host_sess) *host_sess = (uint16_t)sess32;
if (host_pid)  *host_pid  = (uint16_t)pid32;
}
return (uint16_t)rc;
}

/* Dos16SelectSession (#694) - Pascal: (USHORT idSession, ULONG ulReserved) -> 6 bytes */
uint16_t os2_Dos16SelectSession(CPU286_Context* ctx) {
uint16_t idSession = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
uint32_t reserved  = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
if (reserved != 0) return 87;
return (uint16_t)os2_DosSelectSession((ULONG)idSession);
}

/* Dos16SetSession (#699) - Pascal: (USHORT idSession, PSTATUSDATA pStatusData) -> 6 bytes */
uint16_t os2_Dos16SetSession(CPU286_Context* ctx) {
uint16_t idSession = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t st_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t st_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
POS2_STATUSDATA psd = (POS2_STATUSDATA)mode16to32(st_sel, st_off);
return (uint16_t)os2_DosSetSession((ULONG)idSession, psd);
}

/* Dos16StopSession (#693) - Pascal: (USHORT fScope, USHORT idSession, ULONG ulReserved) -> 8 bytes */
uint16_t os2_Dos16StopSession(CPU286_Context* ctx) {
uint16_t fScope    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
uint16_t idSession = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
uint32_t reserved  = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
if (reserved != 0) return 87;
return (uint16_t)os2_DosStopSession((ULONG)fScope, (ULONG)idSession);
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

uint32_t os2_Dos32StartSession(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DosStartSession(
(POS2_STARTDATA32)(uintptr_t)args[0],
(PULONG)(uintptr_t)args[1],
(PULONG)(uintptr_t)args[2]
);
}

uint32_t os2_Dos32SelectSession(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DosSelectSession(args[0]);
}

uint32_t os2_Dos32SetSession(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DosSetSession(args[0], (POS2_STATUSDATA)(uintptr_t)args[1]);
}

uint32_t os2_Dos32StopSession(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return os2_DosStopSession(args[0], args[1]);
}
