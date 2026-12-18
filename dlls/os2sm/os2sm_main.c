/*
 *  os2sm.c - OS/2 Session Manager & Window List Subsystem (OS2SM.DLL)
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

#define MAX_SWITCH_ENTRIES 128
#define MAXNAMEL           60

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void*    (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void*    (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

OS2_LDT_ENTRY*       virtual_ldt       = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

/* =========================================================================
 * ESTRUTURAS OFICIAIS OS/2 (16-BIT NE vs 32-BIT LX)
 * ========================================================================= */
#pragma pack(push, 1)

/* OS/2 1.x (16-bit): handles e PIDs são de 16 bits, exceto HWND/HICON que são 32 bits */
typedef struct _OS2_SWCNTRL16 {
    uint32_t hwnd;
    uint32_t hwndIcon;
    uint16_t hprog;
    uint16_t idProcess;
    uint16_t idSession;
    uint8_t  uchVisibility;
    uint8_t  fbJump;
    char     szSwtitle[MAXNAMEL + 1];
    uint8_t  bProgType;
} OS2_SWCNTRL16, *POS2_SWCNTRL16;

/* OS/2 2.x/Warp (32-bit): alinhamento de 32 bits (ULONG) */
typedef struct _OS2_SWCNTRL32 {
    ULONG hwnd;
    ULONG hwndIcon;
    ULONG hprog;
    ULONG idProcess;
    ULONG idSession;
    ULONG uchVisibility;
    ULONG fbJump;
    char  szSwtitle[MAXNAMEL + 4];
    ULONG bProgType;
} OS2_SWCNTRL32, *POS2_SWCNTRL32;

#pragma pack(pop)

typedef struct {
    BOOL          in_use;
    ULONG         hswitch;
    OS2_SWCNTRL32 data;
} SWITCH_SLOT;

static SWITCH_SLOT g_switch_table[MAX_SWITCH_ENTRIES];
static ULONG       g_next_hswitch = 0x00010001U;

/* =========================================================================
 * NÚCLEO NATIVO (32-BIT LX & LÓGICA PARTILHADA)
 * ========================================================================= */

static SWITCH_SLOT *find_switch_by_handle(ULONG hswitch) {
    if (hswitch == 0) return NULL;
    for (int i = 0; i < MAX_SWITCH_ENTRIES; i++) {
        if (g_switch_table[i].in_use && g_switch_table[i].hswitch == hswitch) {
            return &g_switch_table[i];
        }
    }
    return NULL;
}

/* WinAddSwitchEntry (32-bit Core / PMWIN #950 / PMSHAPI #129) */
ULONG CDECL os2_WinAddSwitchEntry(POS2_SWCNTRL32 pswcntrl) {
    if (!pswcntrl) return 0;

    for (int i = 0; i < MAX_SWITCH_ENTRIES; i++) {
        if (!g_switch_table[i].in_use) {
            memset(&g_switch_table[i], 0, sizeof(SWITCH_SLOT));
            g_switch_table[i].in_use  = TRUE;
            g_switch_table[i].hswitch = g_next_hswitch++;
            g_switch_table[i].data    = *pswcntrl;
            g_switch_table[i].data.szSwtitle[MAXNAMEL] = '\0';

            /* Sincroniza o título da janela nativa se o HWND for válido e tiver texto */
            if (pswcntrl->hwnd > 2 && pswcntrl->szSwtitle[0] != '\0') {
                HWND hwndNative = (HWND)(uintptr_t)pswcntrl->hwnd;
                if (IsWindow(hwndNative)) {
                    SetWindowTextA(hwndNative, g_switch_table[i].data.szSwtitle);
                }
            }

            printf("[OS2SM] WinAddSwitchEntry -> hswitch=0x%08X hwnd=0x%08X pid=%u title='%s'\n",
                   g_switch_table[i].hswitch,
                   pswcntrl->hwnd,
                   pswcntrl->idProcess,
                   g_switch_table[i].data.szSwtitle);
            fflush(stdout);

            return g_switch_table[i].hswitch;
        }
    }
    return 0;
}

/* WinRemoveSwitchEntry */
ULONG CDECL os2_WinRemoveSwitchEntry(ULONG hswitch) {
    SWITCH_SLOT *slot = find_switch_by_handle(hswitch);
    if (!slot) return 1; /* Erro: handle inválido */

        printf("[OS2SM] WinRemoveSwitchEntry -> hswitch=0x%08X ('%s')\n",
               hswitch, slot->data.szSwtitle);
        fflush(stdout);

    memset(slot, 0, sizeof(SWITCH_SLOT));
    return 0; /* NO_ERROR */
}

/* WinChangeSwitchEntry */
ULONG CDECL os2_WinChangeSwitchEntry(ULONG hswitch, POS2_SWCNTRL32 pswcntrl) {
    SWITCH_SLOT *slot = find_switch_by_handle(hswitch);
    if (!slot || !pswcntrl) return 1;

    slot->data = *pswcntrl;
    slot->data.szSwtitle[MAXNAMEL] = '\0';

    if (pswcntrl->hwnd > 2 && pswcntrl->szSwtitle[0] != '\0') {
        HWND hwndNative = (HWND)(uintptr_t)pswcntrl->hwnd;
        if (IsWindow(hwndNative)) {
            SetWindowTextA(hwndNative, slot->data.szSwtitle);
        }
    }
    return 0;
}

/* WinQuerySwitchHandle */
ULONG CDECL os2_WinQuerySwitchHandle(ULONG hwnd, ULONG idProcess) {
    for (int i = 0; i < MAX_SWITCH_ENTRIES; i++) {
        if (!g_switch_table[i].in_use) continue;
        if (hwnd != 0 && g_switch_table[i].data.hwnd == hwnd) {
            return g_switch_table[i].hswitch;
        }
        if (idProcess != 0 && g_switch_table[i].data.idProcess == idProcess) {
            return g_switch_table[i].hswitch;
        }
    }
    return 0;
}

/* WinQuerySwitchEntry */
ULONG CDECL os2_WinQuerySwitchEntry(ULONG hswitch, POS2_SWCNTRL32 pswcntrl) {
    SWITCH_SLOT *slot = find_switch_by_handle(hswitch);
    if (!slot || !pswcntrl) return 1;

    *pswcntrl = slot->data;
    return 0;
}

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */

uint32_t CDECL os2_Win32AddSwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinAddSwitchEntry((POS2_SWCNTRL32)(uintptr_t)args[0]);
}

uint32_t CDECL os2_Win32RemoveSwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinRemoveSwitchEntry(args[0]);
}

uint32_t CDECL os2_Win32ChangeSwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinChangeSwitchEntry(args[0], (POS2_SWCNTRL32)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Win32QuerySwitchHandle(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQuerySwitchHandle(args[0], args[1]);
}

uint32_t CDECL os2_Win32QuerySwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinQuerySwitchEntry(args[0], (POS2_SWCNTRL32)(uintptr_t)args[1]);
}

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

static void swcntrl16_to_32(const OS2_SWCNTRL16 *src, OS2_SWCNTRL32 *dst) {
    memset(dst, 0, sizeof(*dst));
    dst->hwnd          = src->hwnd;
    dst->hwndIcon      = src->hwndIcon;
    dst->hprog         = src->hprog;
    dst->idProcess     = src->idProcess;
    dst->idSession     = src->idSession;
    dst->uchVisibility = src->uchVisibility;
    dst->fbJump        = src->fbJump;
    dst->bProgType     = src->bProgType;
    memcpy(dst->szSwtitle, src->szSwtitle, MAXNAMEL);
    dst->szSwtitle[MAXNAMEL] = '\0';
}

static void swcntrl32_to_16(const OS2_SWCNTRL32 *src, OS2_SWCNTRL16 *dst) {
    memset(dst, 0, sizeof(*dst));
    dst->hwnd          = src->hwnd;
    dst->hwndIcon      = src->hwndIcon;
    dst->hprog         = (uint16_t)src->hprog;
    dst->idProcess     = (uint16_t)src->idProcess;
    dst->idSession     = (uint16_t)src->idSession;
    dst->uchVisibility = (uint8_t)src->uchVisibility;
    dst->fbJump        = (uint8_t)src->fbJump;
    dst->bProgType     = (uint8_t)src->bProgType;
    memcpy(dst->szSwtitle, src->szSwtitle, MAXNAMEL);
    dst->szSwtitle[MAXNAMEL] = '\0';
}

/* OS2SM Ord #9: HSWITCH APIENTRY WinAddSwitchEntry(PSWCNTRL pswcntrl) -> 4 bytes */
uint16_t CDECL os2_Win16AddSwitchEntry(CPU286_Context *ctx) {
    uint16_t sw_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t sw_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_SWCNTRL16 psw16 = (sw_sel || sw_off) ? (POS2_SWCNTRL16)mode16to32(sw_sel, sw_off) : NULL;
    if (!psw16) return cpu286_ret32(ctx, 0);

    OS2_SWCNTRL32 sw32;
    swcntrl16_to_32(psw16, &sw32);

    ULONG hswitch = os2_WinAddSwitchEntry(&sw32);
    return cpu286_ret32(ctx, (uint32_t)hswitch);
}

/* OS2SM Ord #10: USHORT APIENTRY WinRemoveSwitchEntry(HSWITCH hswitch) -> 4 bytes */
uint16_t CDECL os2_Win16RemoveSwitchEntry(CPU286_Context *ctx) {
    uint32_t hswitch = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_WinRemoveSwitchEntry(hswitch);
}

/* OS2SM Ord #11: USHORT APIENTRY WinChangeSwitchEntry(HSWITCH hswitch, PSWCNTRL pswcntrl) -> 8 bytes */
uint16_t CDECL os2_Win16ChangeSwitchEntry(CPU286_Context *ctx) {
    uint32_t hswitch = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t sw_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t sw_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    POS2_SWCNTRL16 psw16 = (sw_sel || sw_off) ? (POS2_SWCNTRL16)mode16to32(sw_sel, sw_off) : NULL;
    if (!psw16) return 1;

    OS2_SWCNTRL32 sw32;
    swcntrl16_to_32(psw16, &sw32);
    return (uint16_t)os2_WinChangeSwitchEntry(hswitch, &sw32);
}

/* OS2SM Ord #12: HSWITCH APIENTRY WinQuerySwitchHandle(HWND hwnd, PID idProcess) -> 6 bytes */
uint16_t CDECL os2_Win16QuerySwitchHandle(CPU286_Context *ctx) {
    uint32_t hwnd      = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t idProcess = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    ULONG hswitch = os2_WinQuerySwitchHandle(hwnd, (ULONG)idProcess);
    return cpu286_ret32(ctx, (uint32_t)hswitch);
}

/* OS2SM Ord #13: USHORT APIENTRY WinQuerySwitchEntry(HSWITCH hswitch, PSWCNTRL pswcntrl) -> 8 bytes */
uint16_t CDECL os2_Win16QuerySwitchEntry(CPU286_Context *ctx) {
    uint32_t hswitch = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t sw_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t sw_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    POS2_SWCNTRL16 psw16 = (sw_sel || sw_off) ? (POS2_SWCNTRL16)mode16to32(sw_sel, sw_off) : NULL;
    if (!psw16) return 1;
    OS2_SWCNTRL32 sw32;
    ULONG rc = os2_WinQuerySwitchEntry(hswitch, &sw32);
    if (rc == 0) {
        swcntrl32_to_16(&sw32, psw16);
    }
    return (uint16_t)rc;
}

/* =========================================================================
 * SUBSYSTEM INITIALIZATION
 * ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_register_callgate pfnRegister;
        PFN_wineos2_register_syscall32 pfnRegister32;
        PFN_wineos2_get_ldt_ptr pfnGetLdt;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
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
        memset(g_switch_table, 0, sizeof(g_switch_table));
        /* 16-bit NE Ordinals (OS2SM.DLL) */
        pfnRegister("OS2SM", 9,  "WINADDSWITCHENTRY",    4, os2_Win16AddSwitchEntry);
        pfnRegister("OS2SM", 10, "WINREMOVESWITCHENTRY", 4, os2_Win16RemoveSwitchEntry);
        pfnRegister("OS2SM", 11, "WINCHANGESWITCHENTRY", 8, os2_Win16ChangeSwitchEntry);
        pfnRegister("OS2SM", 12, "WINQUERYSWITCHHANDLE", 6, os2_Win16QuerySwitchHandle);
        pfnRegister("OS2SM", 13, "WINQUERYSWITCHENTRY",  8, os2_Win16QuerySwitchEntry);
        /* 32-bit LX Ordinals (OS2SM / PMSHAPI) */
        pfnRegister32("OS2SM", 129, "WINADDSWITCHENTRY",    os2_Win32AddSwitchEntry);
        pfnRegister32("OS2SM", 130, "WINREMOVESWITCHENTRY", os2_Win32RemoveSwitchEntry);
        pfnRegister32("OS2SM", 131, "WINCHANGESWITCHENTRY", os2_Win32ChangeSwitchEntry);
        pfnRegister32("OS2SM", 132, "WINQUERYSWITCHHANDLE", os2_Win32QuerySwitchHandle);
        pfnRegister32("OS2SM", 133, "WINQUERYSWITCHENTRY",  os2_Win32QuerySwitchEntry);
        printf("[Os2Sm] Autonomous 16/32-bit Session Manager & Window List initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
