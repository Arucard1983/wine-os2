/*
 *  pmwin_msg.c - OS/2 32-bit PM Anchor Block & Message Queue Core
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

#pragma pack(push, 1)
typedef struct _OS2_POINTL {
    LONG x;
    LONG y;
} OS2_POINTL;

typedef struct _OS2_QMSG {
    ULONG      hwnd;
    ULONG      msg;
    ULONG      mp1;
    ULONG      mp2;
    ULONG      time;
    OS2_POINTL ptl;
    ULONG      reserved;
} OS2_QMSG, *POS2_QMSG;
#pragma pack(pop)

#define OS2_WM_QUIT 0x002A

static ULONG g_next_hab = 0x00010001U;
static ULONG g_next_hmq = 0x00020001U;

/* Win32Initialize (#763) */
ULONG CDECL os2_WinInitialize(ULONG flOptions) {
    return g_next_hab++;
}

/* Win32Terminate (#888) */
BOOL32 CDECL os2_WinTerminate(ULONG hab) {
    return (hab != 0) ? TRUE : FALSE;
}

/* Win32CreateMsgQueue (#716) */
ULONG CDECL os2_WinCreateMsgQueue(ULONG hab, LONG cmsg) {
    MSG msg;
    if (hab == 0) return 0;
    /* Força o USER32 a criar a message queue nativa nesta thread */
    PeekMessageA(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE);
    return g_next_hmq++;
}

/* Win32DestroyMsgQueue (#726) */
BOOL32 CDECL os2_WinDestroyMsgQueue(ULONG hmq) {
    return (hmq != 0) ? TRUE : FALSE;
}

/* Win32SetCp (#857) */
BOOL32 CDECL os2_WinSetCp(ULONG hmq, ULONG idCodePage) {
    return (hmq != 0) ? TRUE : FALSE;
}

/* Win32GetMsg (#915) */
BOOL32 CDECL os2_WinGetMsg(ULONG hab, POS2_QMSG pqmsg, ULONG hwndFilter,
                           ULONG msgFilterFirst, ULONG msgFilterLast) {
    MSG msg;
    BOOL ret;

    if (!pqmsg) return FALSE;
    memset(pqmsg, 0, sizeof(*pqmsg));

    ret = GetMessageA(&msg, (HWND)(uintptr_t)hwndFilter,
                      (UINT)msgFilterFirst, (UINT)msgFilterLast);
    if (ret <= 0) {
        pqmsg->msg = OS2_WM_QUIT;
        return FALSE;
    }

    pqmsg->hwnd  = (ULONG)(uintptr_t)msg.hwnd;
    pqmsg->msg   = (ULONG)msg.message;
    pqmsg->mp1   = (ULONG)msg.wParam;
    pqmsg->mp2   = (ULONG)msg.lParam;
    pqmsg->time  = (ULONG)msg.time;
    pqmsg->ptl.x = msg.pt.x;
    pqmsg->ptl.y = msg.pt.y;
    return TRUE;
}

/* Win32DispatchMsg (#912) */
ULONG CDECL os2_WinDispatchMsg(ULONG hab, POS2_QMSG pqmsg) {
    MSG msg;
    if (!pqmsg) return 0;

    memset(&msg, 0, sizeof(msg));
    msg.hwnd    = (HWND)(uintptr_t)pqmsg->hwnd;
    msg.message = (UINT)pqmsg->msg;
    msg.wParam  = (WPARAM)pqmsg->mp1;
    msg.lParam  = (LPARAM)pqmsg->mp2;
    msg.time    = (DWORD)pqmsg->time;
    msg.pt.x    = pqmsg->ptl.x;
    msg.pt.y    = pqmsg->ptl.y;

    return (ULONG)DispatchMessageA(&msg);
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32Initialize(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinInitialize(args[0]);
}

uint32_t CDECL os2_Win32Terminate(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinTerminate(args[0]);
}

uint32_t CDECL os2_Win32CreateMsgQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinCreateMsgQueue(args[0], (LONG)args[1]);
}

uint32_t CDECL os2_Win32DestroyMsgQueue(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDestroyMsgQueue(args[0]);
}

uint32_t CDECL os2_Win32SetCp(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinSetCp(args[0], args[1]);
}

uint32_t CDECL os2_Win32GetMsg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinGetMsg(
        args[0],
        (POS2_QMSG)(uintptr_t)args[1],
        args[2],
        args[3],
        args[4]
    );
}

uint32_t CDECL os2_Win32DispatchMsg(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinDispatchMsg(args[0], (POS2_QMSG)(uintptr_t)args[1]);
}

