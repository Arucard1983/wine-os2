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
#include "wineos2_286cpu.h"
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

typedef struct _OS2_QMSG16 {
    ULONG      hwnd;
    uint16_t   msg;
    ULONG      mp1;
    ULONG      mp2;
    ULONG      time;
    OS2_POINTL ptl;
} OS2_QMSG16, *POS2_QMSG16;
#pragma pack(pop)

#define OS2_WM_QUIT 0x002A

static ULONG g_next_hab = 0x00010001U;
static ULONG g_next_hmq = 0x00020001U;

static DWORD g_tls_cpu286 = TLS_OUT_OF_INDEXES;

/*16-bit helpers */

static inline uint16_t ret32_to_286(CPU286_Context *ctx, uint32_t val) {
    ctx->dx = (uint16_t)((val >> 16) & 0xFFFF);
    return (uint16_t)(val & 0xFFFF);
}

void pmwin_bind_cpu286(CPU286_Context *ctx) {
    if (g_tls_cpu286 == TLS_OUT_OF_INDEXES) {
        g_tls_cpu286 = TlsAlloc();
    }
    if (g_tls_cpu286 != TLS_OUT_OF_INDEXES && ctx) {
        TlsSetValue(g_tls_cpu286, ctx);
    }
}

CPU286_Context *pmwin_get_cpu286(void) {
    if (g_tls_cpu286 == TLS_OUT_OF_INDEXES) return NULL;
    return (CPU286_Context *)TlsGetValue(g_tls_cpu286);
}

/* Translate native MSG from Win32 to OS2_QMSG (coordinates and IDs OS/2 PM) */
void pmwin_translate_win32_to_os2(const MSG *wmsg, POS2_QMSG pqmsg) {
    RECT rcClient;
    int client_h = 0;

    if (wmsg->hwnd && GetClientRect(wmsg->hwnd, &rcClient)) {
        client_h = rcClient.bottom - rcClient.top;
    }

    pqmsg->hwnd  = (ULONG)(uintptr_t)wmsg->hwnd;
    pqmsg->time  = (ULONG)wmsg->time;
    pqmsg->ptl.x = wmsg->pt.x;
    pqmsg->ptl.y = GetSystemMetrics(SM_CYSCREEN) - wmsg->pt.y - 1;
    pqmsg->mp1   = (ULONG)wmsg->wParam;
    pqmsg->mp2   = (ULONG)wmsg->lParam;

    /* Convert mouse local coordinates  (Win32 top->bottom to OS/2 bottom->top) */
    ULONG mouse_mp1 = 0;
    if (wmsg->message >= WM_MOUSEFIRST && wmsg->message <= WM_MOUSELAST) {
        int16_t mx = (int16_t)(LOWORD(wmsg->lParam));
        int16_t my = (int16_t)(client_h - HIWORD(wmsg->lParam));
        mouse_mp1 = ((ULONG)(uint16_t)my << 16) | (uint16_t)mx;
    }

        switch (wmsg->message) {
        case WM_PAINT:        pqmsg->msg = 0x0023U; pqmsg->mp1 = 0; pqmsg->mp2 = 0; break; /* OS2_WM_PAINT */
        case WM_CLOSE:        pqmsg->msg = 0x0029U; pqmsg->mp1 = 0; pqmsg->mp2 = 0; break; /* OS2_WM_CLOSE */
        case WM_DESTROY:      pqmsg->msg = 0x002BU; pqmsg->mp1 = 0; pqmsg->mp2 = 0; break; /* OS2_WM_DESTROY */
        case WM_QUIT:         pqmsg->msg = 0x002AU; break;                                 /* OS2_WM_QUIT */
        case WM_TIMER:        pqmsg->msg = 0x0024U; break;                                 /* OS2_WM_TIMER */
        case WM_COMMAND:      pqmsg->msg = 0x0020U; pqmsg->mp1 = LOWORD(wmsg->wParam); break;
        case WM_SYSCOMMAND:   pqmsg->msg = 0x0021U; pqmsg->mp1 = LOWORD(wmsg->wParam); break;
        case WM_SETFOCUS:     pqmsg->msg = 0x0008U; pqmsg->mp1 = (ULONG)wmsg->wParam; pqmsg->mp2 = TRUE; break;  /* OS2_WM_SETFOCUS */
        case WM_KILLFOCUS:    pqmsg->msg = 0x0008U; pqmsg->mp1 = (ULONG)wmsg->wParam; pqmsg->mp2 = FALSE; break; /* OS2_WM_SETFOCUS (lose) */
        case WM_ACTIVATE:     pqmsg->msg = 0x000DU; pqmsg->mp1 = (LOWORD(wmsg->wParam) != WA_INACTIVE); pqmsg->mp2 = (ULONG)wmsg->lParam; break; /* OS2_WM_ACTIVATE */
        case WM_SIZE: {
            ULONG sz = ((ULONG)HIWORD(wmsg->lParam) << 16) | LOWORD(wmsg->lParam);
            pqmsg->msg = 0x0007U; /* OS2_WM_SIZE */
            pqmsg->mp1 = sz;
            pqmsg->mp2 = sz;
            break;
        }
        case WM_MOUSEMOVE:    pqmsg->msg = 0x0070U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_LBUTTONDOWN:  pqmsg->msg = 0x0071U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_LBUTTONUP:    pqmsg->msg = 0x0072U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_LBUTTONDBLCLK:pqmsg->msg = 0x0073U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_RBUTTONDOWN:  pqmsg->msg = 0x0074U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_RBUTTONUP:    pqmsg->msg = 0x0075U; pqmsg->mp1 = mouse_mp1; pqmsg->mp2 = 0; break;
        case WM_CHAR:
            pqmsg->msg = 0x007AU; /* OS2_WM_CHAR */
            pqmsg->mp1 = 0x0001U; /* KC_CHAR */
            pqmsg->mp2 = (ULONG)(wmsg->wParam & 0xFFFFU);
            break;
        default:
            /* Mensagens WM_USER+ (>= 0x0400) passam intactas; mensagens Win32 internas (< 0x0400) viram WM_NULL */
            pqmsg->msg = (wmsg->message >= 0x0400U) ? (ULONG)wmsg->message : 0x0000U;
            break;
    }

}

/* Translate OS2_QMSG (already converter to OS/2 IDs/coordinates) back to MSG Win32 */
static void pmwin_translate_os2_to_win32(POS2_QMSG pqmsg, MSG *wmsg) {
    RECT rcClient;
    int client_h = 0;
    HWND hwnd = (HWND)(uintptr_t)pqmsg->hwnd;

    if (hwnd && GetClientRect(hwnd, &rcClient)) {
        client_h = rcClient.bottom - rcClient.top;
    }

    memset(wmsg, 0, sizeof(*wmsg));
    wmsg->hwnd    = hwnd;
    wmsg->time    = (DWORD)pqmsg->time;
    wmsg->pt.x    = pqmsg->ptl.x;
    wmsg->pt.y    = GetSystemMetrics(SM_CYSCREEN) - pqmsg->ptl.y - 1;
    wmsg->wParam  = (WPARAM)pqmsg->mp1;
    wmsg->lParam  = (LPARAM)pqmsg->mp2;

    /* Rebuild lParam of Win32 mouse (Y top->bottom) from OS/2 mp1 (Y bottom->top) */
    LPARAM win_mouse_lp = 0;
    if (pqmsg->msg >= 0x0070U && pqmsg->msg <= 0x0075U) {
        int16_t mx = (int16_t)(pqmsg->mp1 & 0xFFFFU);
        int16_t my_os2 = (int16_t)((pqmsg->mp1 >> 16) & 0xFFFFU);
        int16_t my_win = (int16_t)(client_h - my_os2);
        win_mouse_lp = MAKELPARAM((uint16_t)mx, (uint16_t)my_win);
    }

    switch (pqmsg->msg) {
        case 0x0023U: /* OS2_WM_PAINT */
            wmsg->message = WM_PAINT;
            wmsg->wParam  = 0;
            wmsg->lParam  = 0;
            break;
        case 0x0029U: /* OS2_WM_CLOSE */
            wmsg->message = WM_CLOSE;
            wmsg->wParam  = 0;
            wmsg->lParam  = 0;
            break;
        case 0x002BU: /* OS2_WM_DESTROY */
            wmsg->message = WM_DESTROY;
            wmsg->wParam  = 0;
            wmsg->lParam  = 0;
            break;
        case 0x002AU: /* OS2_WM_QUIT */
            wmsg->message = WM_QUIT;
            break;
        case 0x0024U: /* OS2_WM_TIMER */
            wmsg->message = WM_TIMER;
            break;
        case 0x0020U: /* OS2_WM_COMMAND */
            wmsg->message = WM_COMMAND;
            wmsg->wParam  = MAKEWPARAM((uint16_t)(pqmsg->mp1 & 0xFFFFU), 0);
            wmsg->lParam  = (pqmsg->mp2 == 0x0001U) ? (LPARAM)hwnd : 0;
            break;
        case 0x0021U: /* OS2_WM_SYSCOMMAND */
            wmsg->message = WM_SYSCOMMAND;
            wmsg->wParam  = (WPARAM)(pqmsg->mp1 & 0xFFFFU);
            break;
        case 0x0070U: wmsg->message = WM_MOUSEMOVE;     wmsg->wParam = 0; wmsg->lParam = win_mouse_lp; break;
        case 0x0071U: wmsg->message = WM_LBUTTONDOWN;   wmsg->wParam = MK_LBUTTON; wmsg->lParam = win_mouse_lp; break;
        case 0x0072U: wmsg->message = WM_LBUTTONUP;     wmsg->wParam = 0; wmsg->lParam = win_mouse_lp; break;
        case 0x0073U: wmsg->message = WM_LBUTTONDBLCLK; wmsg->wParam = MK_LBUTTON; wmsg->lParam = win_mouse_lp; break;
        case 0x0074U: wmsg->message = WM_RBUTTONDOWN;   wmsg->wParam = MK_RBUTTON; wmsg->lParam = win_mouse_lp; break;
        case 0x0075U: wmsg->message = WM_RBUTTONUP;     wmsg->wParam = 0; wmsg->lParam = win_mouse_lp; break;
        case 0x007AU: /* OS2_WM_CHAR */
            wmsg->message = WM_CHAR;
            wmsg->wParam  = (WPARAM)(pqmsg->mp2 & 0xFFFFU);
            wmsg->lParam  = 1;
            break;
        default:
            wmsg->message = (UINT)pqmsg->msg;
            break;
    }
}

extern ULONG CDECL os2_WinDefWindowProc(ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2);
ULONG pmwin_call_wndproc16(uint16_t wp_sel, uint16_t wp_off,
                           ULONG hwnd, ULONG msg, ULONG mp1, ULONG mp2) {

    printf("[PMWIN] WndProc16 CALL %04X:%04X hwnd=0x%X msg=0x%04X mp1=0x%X mp2=0x%X\n",
           wp_sel, wp_off, hwnd, msg, mp1, mp2);
    fflush(stdout);

    CPU286_Context *ctx = pmwin_get_cpu286();
    if (!ctx || (!wp_sel && !wp_off)) {
        return os2_WinDefWindowProc(hwnd, msg, mp1, mp2);
    }

    /* 1. Store current context (Enbale reentrance during SendMsg/GetMsg) */
    CPU286_Context saved_ctx = *ctx;

    /* 2. Stack sentined return (CS=0xFFFF, IP=0xFFFF) */
    cpu286_push16(ctx, 0xFFFF);
    cpu286_push16(ctx, 0xFFFF);

    /* 3. Stack Pascal arguments from WndProc of OS/2 1.x (14 bytes total):
     *    MRESULT EXPENTRY WndProc(HWND hwnd, USHORT msg, MPARAM mp1, MPARAM mp2)
     *    Order from left to tight -> mp2 left in the middle (SP+0) */
    cpu286_push16(ctx, (uint16_t)(hwnd >> 16));
    cpu286_push16(ctx, (uint16_t)(hwnd & 0xFFFF));
    cpu286_push16(ctx, (uint16_t)(msg & 0xFFFF));
    cpu286_push16(ctx, (uint16_t)(mp1 >> 16));
    cpu286_push16(ctx, (uint16_t)(mp1 & 0xFFFF));
    cpu286_push16(ctx, (uint16_t)(mp2 >> 16));
    cpu286_push16(ctx, (uint16_t)(mp2 & 0xFFFF));

    /* 4. Configure CS:IP to the 16-bit window procedure */
    ctx->cs = wp_sel;
    ctx->ip = wp_off;
    ctx->rep_prefix   = 0;
    ctx->seg_override = 0;
    ctx->lock_prefix  = 0;

    /* 5. Execute 286 instructions until RETF 14 reaches 0xFFFF:0xFFFF sentinel */
    uint32_t step_guard = 0;
    while (!(ctx->cs == 0xFFFF && ctx->ip == 0xFFFF)) {
        cpu286_execute_opcode(ctx);
        if (++step_guard > 2000000U) {
            printf("[PMWIN CRITICAL] Infinite loop detected on WndProc16 %04X:%04X\n", wp_sel, wp_off);
            break;
        }
    }

    /* 6. Capture 32-bits MRESULT (DX:AX) and restore previous context */
    ULONG mresult = ((ULONG)ctx->dx << 16) | (ULONG)ctx->ax;
    *ctx = saved_ctx;

    return mresult;
}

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

    (void)hab;
    if (!pqmsg) return FALSE;
    memset(pqmsg, 0, sizeof(*pqmsg));

    HWND hFilter = (hwndFilter <= 2) ? NULL : (HWND)(uintptr_t)hwndFilter;
    if (hFilter && !IsWindow(hFilter)) {
        hFilter = NULL;
    }

    for (;;) {
        ret = GetMessageA(&msg, hFilter, 0, 0);
        if (ret <= 0) {
            pqmsg->msg = OS2_WM_QUIT;
            return FALSE;
        }

        TranslateMessage(&msg);
        pmwin_translate_win32_to_os2(&msg, pqmsg);

        if (pqmsg->msg == 0x0000U && msg.message != WM_NULL) {
            DispatchMessageA(&msg);
            continue;
        }

        if (msgFilterFirst == 0 && msgFilterLast == 0) {
            return TRUE;
        }
        if (pqmsg->msg >= msgFilterFirst && pqmsg->msg <= msgFilterLast) {
            return TRUE;
        }

        DispatchMessageA(&msg);
    }
}

/* Win32DispatchMsg (#912) */
ULONG CDECL os2_WinDispatchMsg(ULONG hab, POS2_QMSG pqmsg) {
    MSG msg;
    (void)hab;
    if (!pqmsg) return 0;

    pmwin_translate_os2_to_win32(pqmsg, &msg);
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

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/* Win16Initialize (Ord 1) - HAB APIENTRY WinInitialize(USHORT fsOptions) -> 2 bytes */
uint32_t CDECL os2_Win16Initialize(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint16_t fsOptions = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinInitialize((ULONG)fsOptions);
}

/* Win16Terminate (Ord 2) - BOOL APIENTRY WinTerminate(HAB hab) -> 4 bytes */
uint16_t CDECL os2_Win16Terminate(CPU286_Context *ctx) {
    uint32_t hab = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinTerminate(hab) ? 1 : 0;
}

/* Win16CreateMsgQueue (Ord 3) - HMQ APIENTRY WinCreateMsgQueue(HAB hab, SHORT cmsg) -> 6 bytes */
uint32_t CDECL os2_Win16CreateMsgQueue(CPU286_Context *ctx) {
    uint32_t hab  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  cmsg = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint32_t)os2_WinCreateMsgQueue(hab, (LONG)cmsg);
}

/* Win16DestroyMsgQueue (Ord 4) - BOOL APIENTRY WinDestroyMsgQueue(HMQ hmq) -> 4 bytes */
uint16_t CDECL os2_Win16DestroyMsgQueue(CPU286_Context *ctx) {
    uint32_t hmq = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinDestroyMsgQueue(hmq) ? 1 : 0;
}

/* Win16SetCp (Ord 198) - BOOL APIENTRY WinSetCp(HMQ hmq, USHORT idCodePage) -> 6 bytes */
uint16_t CDECL os2_Win16SetCp(CPU286_Context *ctx) {
    uint32_t hmq        = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t idCodePage = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_WinSetCp(hmq, (ULONG)idCodePage) ? 1 : 0;
}

/* Win16GetMsg (Ord 65) - BOOL APIENTRY WinGetMsg(HAB hab, PQMSG pqmsg, HWND hwndFilter, USHORT msgFirst, USHORT msgLast) -> 16 bytes */
uint16_t CDECL os2_Win16GetMsg(CPU286_Context *ctx) {
    pmwin_bind_cpu286(ctx);
    uint32_t hab      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t qmsg_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t qmsg_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint32_t hwndFlt  = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t msgFirst = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t msgLast  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    printf("[PMWIN] Win16GetMsg ENTER hab=0x%X flt=0x%X first=0x%X last=0x%X\n",
           hab, hwndFlt, msgFirst, msgLast);
    fflush(stdout);

    POS2_QMSG16 pq16 = (qmsg_sel || qmsg_off) ? (POS2_QMSG16)mode16to32(qmsg_sel, qmsg_off) : NULL;
    OS2_QMSG q32;
    BOOL32 rc;

    if (!pq16) return 0;

    rc = os2_WinGetMsg(hab, &q32, hwndFlt, (ULONG)msgFirst, (ULONG)msgLast);

    /* Re-bind após GetMessageA pois callbacks internos podem ter alterado TLS */
    pmwin_bind_cpu286(ctx);

    pq16->hwnd = q32.hwnd;
    pq16->msg  = (uint16_t)q32.msg;
    pq16->mp1  = q32.mp1;
    pq16->mp2  = q32.mp2;
    pq16->time = q32.time;
    pq16->ptl  = q32.ptl;

    printf("[PMWIN] Win16GetMsg EXIT rc=%d hwnd=0x%X msg=0x%04X mp1=0x%X mp2=0x%X\n",
           rc, q32.hwnd, q32.msg, q32.mp1, q32.mp2);
    fflush(stdout);

    return rc ? 1 : 0;
}

/* Win16DispatchMsg (Ord 68) - MRESULT APIENTRY WinDispatchMsg(HAB hab, PQMSG pqmsg) -> 8 bytes */
uint32_t CDECL os2_Win16DispatchMsg(CPU286_Context *ctx) {
    uint32_t hab      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t qmsg_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t qmsg_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_QMSG16 pq16 = (qmsg_sel || qmsg_off) ? (POS2_QMSG16)mode16to32(qmsg_sel, qmsg_off) : NULL;
    OS2_QMSG q32;

    if (!pq16) return 0;

    memset(&q32, 0, sizeof(q32));
    q32.hwnd = pq16->hwnd;
    q32.msg  = (ULONG)pq16->msg;
    q32.mp1  = pq16->mp1;
    q32.mp2  = pq16->mp2;
    q32.time = pq16->time;
    q32.ptl  = pq16->ptl;

    return (uint32_t)os2_WinDispatchMsg(hab, &q32);
}
