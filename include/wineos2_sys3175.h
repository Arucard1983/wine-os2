/*
 *  wineos2_sys3175.h - Native OS/2 Warp Style SYS3175 Exception Dialog & POPUPLOG Formatter
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef WINEOS2_SYS3175_H
#define WINEOS2_SYS3175_H

#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static inline void os2_sys3175_present_ui(const char *title, const char *report) {
    HMODULE hUser32 = LoadLibraryA("user32.dll");
    if (!hUser32) return;

    typedef int (WINAPI *PFN_MessageBoxA)(HWND, LPCSTR, LPCSTR, UINT);
    typedef BOOL (WINAPI *PFN_OpenClipboard)(HWND);
    typedef BOOL (WINAPI *PFN_EmptyClipboard)(void);
    typedef HANDLE (WINAPI *PFN_SetClipboardData)(UINT, HANDLE);
    typedef BOOL (WINAPI *PFN_CloseClipboard)(void);

    PFN_MessageBoxA pMessageBoxA = (PFN_MessageBoxA)GetProcAddress(hUser32, "MessageBoxA");
    if (!pMessageBoxA) return;

    int choice = pMessageBoxA(NULL, report, title, MB_ICONSTOP | MB_OKCANCEL | MB_SYSTEMMODAL);
    if (choice == IDOK) {
        PFN_OpenClipboard pOpen = (PFN_OpenClipboard)GetProcAddress(hUser32, "OpenClipboard");
        PFN_EmptyClipboard pEmpty = (PFN_EmptyClipboard)GetProcAddress(hUser32, "EmptyClipboard");
        PFN_SetClipboardData pSet = (PFN_SetClipboardData)GetProcAddress(hUser32, "SetClipboardData");
        PFN_CloseClipboard pClose = (PFN_CloseClipboard)GetProcAddress(hUser32, "CloseClipboard");

        if (pOpen && pEmpty && pSet && pClose && pOpen(NULL)) {
            pEmpty();
            size_t len = strlen(report) + 1;
            HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, len);
            if (hMem) {
                void *dst = GlobalLock(hMem);
                if (dst) {
                    memcpy(dst, report, len);
                    GlobalUnlock(hMem);
                    pSet(CF_TEXT, hMem);
                }
            }
            pClose();
        }
    }
}

static inline void os2_show_sys3175_dialog(const EXCEPTION_RECORD *rec, const CONTEXT *ctx) {
    static volatile LONG g_in_sys3175 = 0;
    if (InterlockedExchange(&g_in_sys3175, 1) != 0) return;

    char mod_path[MAX_PATH] = "UNKNOWN.EXE";
    GetModuleFileNameA(NULL, mod_path, sizeof(mod_path));

    const uint8_t *b = (const uint8_t *)(uintptr_t)rec->ExceptionAddress;
    char bytes_str[64] = "?? ?? ?? ?? ?? ??";
    if (b && !IsBadReadPtr(b, 6)) {
        snprintf(bytes_str, sizeof(bytes_str), "%02X %02X %02X %02X %02X %02X",
                 b[0], b[1], b[2], b[3], b[4], b[5]);
    }

    const char *access_type = "EXEC";
    uint32_t fault_addr = 0;
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
        access_type = (rec->ExceptionInformation[0] == 0) ? "READ" :
                      (rec->ExceptionInformation[0] == 1) ? "WRITE" : "DEP/EXEC";
        fault_addr = (uint32_t)rec->ExceptionInformation[1];
    }

    char report[2048];
    snprintf(report, sizeof(report),
             "SYS3175: A program in this session encountered a problem and cannot continue.\r\n\r\n"
             "Module: %s\r\n"
             "Exception Code: 0x%08lX (%s at 0x%08X)\r\n"
             "Instruction EIP: 0x%08X  |  Bytes: %s\r\n\r\n"
             "Registers:\r\n"
             "  EAX=%08lX  EBX=%08lX  ECX=%08lX  EDX=%08lX\r\n"
             "  ESI=%08lX  EDI=%08lX  EBP=%08lX  ESP=%08lX\r\n"
             "  CS=%04lX  DS=%04lX  ES=%04lX  FS=%04lX  GS=%04lX  EFLAGS=%08lX\r\n\r\n"
             "Click OK to copy this report to the clipboard and terminate the session,\r\n"
             "or Cancel to terminate immediately.",
             mod_path,
             (unsigned long)rec->ExceptionCode, access_type, fault_addr,
             (uint32_t)(uintptr_t)rec->ExceptionAddress, bytes_str,
             (unsigned long)ctx->Eax, (unsigned long)ctx->Ebx,
             (unsigned long)ctx->Ecx, (unsigned long)ctx->Edx,
             (unsigned long)ctx->Esi, (unsigned long)ctx->Esi,
             (unsigned long)ctx->Ebp, (unsigned long)ctx->Esp,
             (unsigned long)ctx->SegCs, (unsigned long)ctx->SegDs,
             (unsigned long)ctx->SegEs, (unsigned long)ctx->SegFs,
             (unsigned long)ctx->SegGs, (unsigned long)ctx->EFlags);

    fprintf(stderr, "\n============================================================\n%s\n============================================================\n", report);
    fflush(stderr);

    os2_sys3175_present_ui("OS/2 System Error - SYS3175", report);
    NtTerminateProcess(GetCurrentProcess(), (NTSTATUS)rec->ExceptionCode);
}

static inline void os2_show_sys3175_286_dialog(uint8_t vector, const char *reason,
                                               uint16_t cs, uint16_t ip,
                                               uint16_t ax, uint16_t bx, uint16_t cx, uint16_t dx,
                                               uint16_t si, uint16_t di, uint16_t bp, uint16_t sp,
                                               uint16_t ds, uint16_t es, uint16_t ss, uint16_t flags) {
    static volatile LONG g_in_sys3175_286 = 0;
    if (InterlockedExchange(&g_in_sys3175_286, 1) != 0) return;

    char mod_path[MAX_PATH] = "UNKNOWN16.EXE";
    GetModuleFileNameA(NULL, mod_path, sizeof(mod_path));

    char report[2048];
    snprintf(report, sizeof(report),
             "SYS3175: A 16-bit program in this session encountered a problem and cannot continue.\r\n\r\n"
             "Module: %s\r\n"
             "Exception: INT 0x%02X (%s)\r\n"
             "Instruction CS:IP = %04X:%04X\r\n\r\n"
             "286 Registers:\r\n"
             "  AX=%04X  BX=%04X  CX=%04X  DX=%04X\r\n"
             "  SI=%04X  DI=%04X  BP=%04X  SP=%04X\r\n"
             "  CS=%04X  DS=%04X  ES=%04X  SS=%04X  FLAGS=%04X\r\n\r\n"
             "Click OK to copy this report to the clipboard and terminate the session,\r\n"
             "or Cancel to terminate immediately.",
             mod_path,
             vector, reason ? reason : "Protected Mode Fault",
             cs, ip,
             ax, bx, cx, dx,
             si, di, bp, sp,
             cs, ds, es, ss, flags);

    fprintf(stderr, "\n============================================================\n%s\n============================================================\n", report);
    fflush(stderr);

    os2_sys3175_present_ui("OS/2 System Error - SYS3175 (16-bit)", report);
    ExitProcess(139);
}

#endif /* WINEOS2_SYS3175_H */
