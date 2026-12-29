/*
 *  kbdcalls_main.c - OS/2 16/32-bit Keyboard Subsystem Simulation
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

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
 * 32-BIT NATIVE CORES (LX Subsystem - Routes directly to Win32 Console API)
 * ========================================================================= */

APIRET CDECL os2_KbdCharIn(PKBDKEYINFO pkbci, ULONG fWait, HKBD hkbd) {
    HANDLE hInput = GetStdHandle(STD_INPUT_HANDLE);
    INPUT_RECORD ir;
    DWORD read = 0;

    if (hkbd != 0) return 439; /* ERROR_KBD_INVALID_HANDLE */
    if (!pkbci) return 87;     /* ERROR_INVALID_PARAMETER */

    memset(pkbci, 0, sizeof(KBDKEYINFO));

    /* Garante modo raw (sem buffer de linha nem eco automático) para leitura tecla a tecla */
    DWORD orig_mode = 0;
    if (GetConsoleMode(hInput, &orig_mode) && (orig_mode & (ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT))) {
        SetConsoleMode(hInput, orig_mode & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT));
    }

    while (1) {
        /* OS/2 KbdCharIn: IO_WAIT = 0 (bloqueante), IO_NOWAIT = 1 (não bloqueante) */
        if (fWait == 1) {
            DWORD events = 0;
            while (PeekConsoleInputA(hInput, &ir, 1, &events) && events > 0) {
                if (ir.EventType == KEY_EVENT && ir.Event.KeyEvent.bKeyDown &&
                    ir.Event.KeyEvent.wVirtualKeyCode != VK_SHIFT &&
                    ir.Event.KeyEvent.wVirtualKeyCode != VK_CONTROL &&
                    ir.Event.KeyEvent.wVirtualKeyCode != VK_MENU) {
                    break; /* Há uma tecla real à espera */
                }
                /* Descarta eventos KeyUp / modificadores isolados / foco para não entupir */
                ReadConsoleInputA(hInput, &ir, 1, &read);
                events = 0;
            }
            if (events == 0) return NO_ERROR;
        }

        if (!ReadConsoleInputA(hInput, &ir, 1, &read) || read == 0) break;

        if (ir.EventType == KEY_EVENT && ir.Event.KeyEvent.bKeyDown) {
            WORD vk = ir.Event.KeyEvent.wVirtualKeyCode;
            /* Ignora teclas modificadoras isoladas (Shift, Ctrl, Alt sozinhos) */
            if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_CAPITAL) {
                continue;
            }

            UCHAR ch   = (UCHAR)ir.Event.KeyEvent.uChar.AsciiChar;
            UCHAR scan = (UCHAR)ir.Event.KeyEvent.wVirtualScanCode;
            DWORD ctrl = ir.Event.KeyEvent.dwControlKeyState;

            pkbci->chChar   = ch;
            pkbci->chScan   = scan;
            pkbci->fbStatus = (ch == 0) ? 0x42 : 0x40; /* 0x40 = FINAL_CHAR_IN, 0x02 = EXTENDED */
            pkbci->time     = GetTickCount();

            /* Mapeia modificadores Win32 para fsState do OS/2 */
            if (ctrl & SHIFT_PRESSED)                          pkbci->fsState |= 0x0002; /* Shift */
            if (ctrl & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) pkbci->fsState |= 0x0004; /* Ctrl */
            if (ctrl & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED))   pkbci->fsState |= 0x0008; /* Alt */
            if (ctrl & SCROLLLOCK_ON)                          pkbci->fsState |= 0x0010;
            if (ctrl & NUMLOCK_ON)                             pkbci->fsState |= 0x0020;
            if (ctrl & CAPSLOCK_ON)                            pkbci->fsState |= 0x0040;

            return NO_ERROR;
        }
    }
    return NO_ERROR;
}

APIRET CDECL os2_KbdStringIn(PCH pchBuffer, PSTRINGINBUF pStringInBuf, ULONG fWait, HKBD hkbd) {
    HANDLE hInput = GetStdHandle(STD_INPUT_HANDLE);
    DWORD read = 0;

    if (hkbd != 0) return 439;
    if (!pchBuffer || !pStringInBuf || pStringInBuf->cb == 0) return 87;

    /* Restaura modo de linha + eco para entrada de strings completas (CCP prompt) */
    DWORD orig_mode = 0;
    if (GetConsoleMode(hInput, &orig_mode)) {
        SetConsoleMode(hInput, orig_mode | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT);
    }

    if (fWait == 1) { /* IO_NOWAIT = 1 on OS/2 */
        DWORD events = 0;
        GetNumberOfConsoleInputEvents(hInput, &events);
        if (events == 0) {
            pStringInBuf->cchIn = 0;
            return NO_ERROR;
        }
    }

    if (ReadConsoleA(hInput, pchBuffer, pStringInBuf->cb, &read, NULL)) {
        while (read > 0 && (pchBuffer[read - 1] == '\r' || pchBuffer[read - 1] == '\n')) {
            read--;
        }
        if (read < pStringInBuf->cb) {
            pchBuffer[read] = '\r'; /* OS/2 add CR at the end of string without count it at cchIn */
        }
        pStringInBuf->cchIn = (USHORT)read;
        return NO_ERROR;
    }
    return 444; /* ERROR_KBD_CANNOT_READ */
}


APIRET CDECL os2_KbdSetStatus(PKBDSTATUS pkbdst, HKBD hkbd) {
    if (hkbd != 0) return 439;
    if (!pkbdst) return 87;
    /* Default init is always true */
    return NO_ERROR;
}

APIRET CDECL os2_KbdGetStatus(PKBDSTATUS pkbdst, HKBD hkbd) {
    if (hkbd != 0) return 439;
    if (!pkbdst) return 87;

    memset(pkbdst, 0, sizeof(KBDSTATUS));
    pkbdst->cb = sizeof(KBDSTATUS);
    pkbdst->fsMask = 0x0001; /* Echo on */
    return NO_ERROR;
}

APIRET CDECL os2_KbdFlushBuffer(HKBD hkbd) {
    if (hkbd != 0) return 439;
    if (FlushConsoleInputBuffer(GetStdHandle(STD_INPUT_HANDLE))) {
        return NO_ERROR;
    }
    return 444;
}

/* KbdPeek (#22) - Non-destructive keyboard buffer peek */
APIRET CDECL os2_KbdPeek(PKBDKEYINFO pkbci, HKBD hkbd) {
    HANDLE hInput = GetStdHandle(STD_INPUT_HANDLE);
    INPUT_RECORD ir[16];
    DWORD events_read = 0;

    if (hkbd != 0) return 439; /* ERROR_KBD_INVALID_HANDLE */
        if (!pkbci) return 87;     /* ERROR_INVALID_PARAMETER */

            memset(pkbci, 0, sizeof(KBDKEYINFO));

    if (!PeekConsoleInputA(hInput, ir, 16, &events_read) || events_read == 0) {
        return NO_ERROR; /* fbStatus = 0x00 (no character available) */
    }

    for (DWORD i = 0; i < events_read; i++) {
        if (ir[i].EventType == KEY_EVENT && ir[i].Event.KeyEvent.bKeyDown) {
            pkbci->chChar   = ir[i].Event.KeyEvent.uChar.AsciiChar;
            pkbci->chScan   = ir[i].Event.KeyEvent.wVirtualScanCode;
            pkbci->fbStatus = 0x40; /* KBDTRF_FINAL_CHAR_IN */
            pkbci->time     = GetTickCount();
            if (ir[i].Event.KeyEvent.dwControlKeyState & SHIFT_PRESSED) pkbci->fsState |= 0x0002;
            break;
        }
    }
    return NO_ERROR;
}

/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - Corrected Stack Offsets & Pascal Cleanup)
 * ========================================================================= */

uint16_t os2_Kbd16CharIn(CPU286_Context* ctx) {
    uint16_t pInfo_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pInfo_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t fWait     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    KBDKEYINFO* host_info = (KBDKEYINFO*)mode16to32(pInfo_sel, pInfo_off);
    if (!host_info) return 87;

    APIRET rc = os2_KbdCharIn(host_info, (ULONG)fWait, (HKBD)hkbd);
    return (uint16_t)rc;
}

uint16_t os2_Kbd16StringIn(CPU286_Context* ctx) {
    uint16_t pStr_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t pStr_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t pBuf_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pBuf_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t fWait     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    char* host_str = (char*)mode16to32(pStr_sel, pStr_off);
    STRINGINBUF* host_buf = (STRINGINBUF*)mode16to32(pBuf_sel, pBuf_off);
    if (!host_str || !host_buf) return 87;

    APIRET rc = os2_KbdStringIn(host_str, host_buf, (ULONG)fWait, (HKBD)hkbd);
    return (uint16_t)rc;
}

uint16_t os2_Kbd16SetStatus(CPU286_Context* ctx) {
    uint16_t pStat_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pStat_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    KBDSTATUS* host_stat = (KBDSTATUS*)mode16to32(pStat_sel, pStat_off);
    if (!host_stat) return 87;

    APIRET rc = os2_KbdSetStatus(host_stat, (HKBD)hkbd);
    return (uint16_t)rc;
}

uint16_t os2_Kbd16GetStatus(CPU286_Context* ctx) {
    uint16_t pStat_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pStat_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    KBDSTATUS* host_stat = (KBDSTATUS*)mode16to32(pStat_sel, pStat_off);
    if (!host_stat) return 87;

    APIRET rc = os2_KbdGetStatus(host_stat, (HKBD)hkbd);
    return (uint16_t)rc;
}

uint16_t os2_Kbd16FlushBuffer(CPU286_Context* ctx) {
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    APIRET rc = os2_KbdFlushBuffer((HKBD)hkbd);
    return (uint16_t)rc;
}

uint16_t os2_Kbd16Peek(CPU286_Context* ctx) {
    uint16_t pInfo_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pInfo_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hkbd      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    KBDKEYINFO* host_info = (KBDKEYINFO*)mode16to32(pInfo_sel, pInfo_off);
    if (!host_info) return 87;

    return (uint16_t)os2_KbdPeek(host_info, (HKBD)hkbd);
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Marshalling)
 * ========================================================================= */

uint32_t os2_Kbd32CharIn(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdCharIn((PKBDKEYINFO)(uintptr_t)args[0], args[1], (HKBD)args[2]);
}

uint32_t os2_Kbd32StringIn(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdStringIn((PCH)(uintptr_t)args[0], (PSTRINGINBUF)(uintptr_t)args[1], args[2], (HKBD)args[3]);
}

uint32_t os2_Kbd32SetStatus(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdSetStatus((PKBDSTATUS)(uintptr_t)args[0], (HKBD)args[1]);
}

uint32_t os2_Kbd32GetStatus(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdGetStatus((PKBDSTATUS)(uintptr_t)args[0], (HKBD)args[1]);
}

uint32_t os2_Kbd32FlushBuffer(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdFlushBuffer((HKBD)args[0]);
}

uint32_t os2_Kbd32Peek(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_KbdPeek((PKBDKEYINFO)(uintptr_t)args[0], (HKBD)args[1]);
}

/* =========================================================================
 * SUBSYSTEM INITIALIZATION
 * ========================================================================= */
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

        /* 16-bit NE Callgates */
        pfnRegister("KBDCALLS", 4,  "KBDCHARIN",      8,  os2_Kbd16CharIn);
        pfnRegister("KBDCALLS", 9,  "KBDSTRINGIN",    12, os2_Kbd16StringIn);
        pfnRegister("KBDCALLS", 10, "KBDGETSTATUS",   6,  os2_Kbd16GetStatus);
        pfnRegister("KBDCALLS", 11, "KBDSETSTATUS",   6,  os2_Kbd16SetStatus);
        pfnRegister("KBDCALLS", 13, "KBDFLUSHBUFFER", 2,  os2_Kbd16FlushBuffer);
        pfnRegister("KBDCALLS", 22, "KBDPEEK",        6,  os2_Kbd16Peek);

        /* 32-bit LX Syscalls (Official OS/2 KBDCALLS Ordinals) */
        pfnRegister32("KBDCALLS", 4,  "KBDCHARIN",      os2_Kbd32CharIn);
        pfnRegister32("KBDCALLS", 9,  "KBDSTRINGIN",    os2_Kbd32StringIn);
        pfnRegister32("KBDCALLS", 10, "KBDGETSTATUS",   os2_Kbd32GetStatus);
        pfnRegister32("KBDCALLS", 11, "KBDSETSTATUS",   os2_Kbd32SetStatus);
        pfnRegister32("KBDCALLS", 13, "KBDFLUSHBUFFER", os2_Kbd32FlushBuffer);
        pfnRegister32("KBDCALLS", 22, "KBDPEEK",        os2_Kbd32Peek);
    }
    return TRUE;
}
