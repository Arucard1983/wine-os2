/*
 *  viocalls_main.c - OS/2 16/32-bit Video Subsystem Simulation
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

#define OS2_LVB_COLS 80
#define OS2_LVB_ROWS 25
#define OS2_LVB_SIZE (OS2_LVB_COLS * OS2_LVB_ROWS * 2) /* 4000 bytes */

static uint8_t* g_lvb_buffer = NULL;
static uint16_t g_lvb_sel16  = 0;

static void vio_ensure_lvb(void) {
    if (!g_lvb_buffer) {
        g_lvb_buffer = (uint8_t*)VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (g_lvb_buffer) {
            /* Inicializa com espaços (0x20) e atributo branco sobre preto (0x07) */
            for (int i = 0; i < OS2_LVB_SIZE; i += 2) {
                g_lvb_buffer[i]     = 0x20;
                g_lvb_buffer[i + 1] = 0x07;
            }
        }
    }
}



/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem - Routes directly to Win32 Console API)
 * ========================================================================= */

APIRET CDECL os2_VioWrtTTY(PCH pchString, ULONG cbString, HVIO hvio) {
    DWORD bytesWritten;
    if (!pchString || cbString == 0) return NO_ERROR;

    if (WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), pchString, cbString, &bytesWritten, NULL)) {
        return NO_ERROR;
    }
    return ERROR_VIO_INVALID_HANDLE;
}

APIRET CDECL os2_VioGetMode(PVIOMODEINFO pvioModeInfo, HVIO hvio) {
    if (hvio != 0) return 1; /* ERROR_VIO_INVALID_HANDLE */
    if (!pvioModeInfo) return 160; /* ERROR_VIO_INVALID_PARMS */

    /* Set compatibility flags by program demand */
    if (pvioModeInfo->cb >= 2)  pvioModeInfo->fbType = 1; /* VGMT_TEXT (Text Code) */
    if (pvioModeInfo->cb >= 3)  pvioModeInfo->color  = 4; /* 16 colors (2^4) */
    if (pvioModeInfo->cb >= 5)  pvioModeInfo->col    = 80;
    if (pvioModeInfo->cb >= 7)  pvioModeInfo->row    = 25;
    
    /* Optional features demanded by cb using LX standards */
    if (pvioModeInfo->cb >= 9)  pvioModeInfo->hres   = 720;
    if (pvioModeInfo->cb >= 11) pvioModeInfo->vres   = 400;

    return NO_ERROR;
}

APIRET CDECL os2_VioQueryFonts(PULONG plRemfonts, PVIOFONTCELLSIZE pMetrics, ULONG lMetricsLength, PULONG plFonts, PSZ pszFacename, ULONG flOptions, HVPS hvps) {
    /* On AVIO, hvps can be a valid handle for != 0; for simple VIO, 0 is default */
    if (hvps != 0) {
        return ERROR_VIO_INVALID_HANDLE;
    }

    /* Case 1: Program is asking how many fonts exists (pMetrics == NULL ou *plFonts == 0) */
    if (pMetrics == NULL || plFonts == NULL || *plFonts == 0 || lMetricsLength < sizeof(VIOFONTCELLSIZE)) {
        if (plRemfonts) {
            *plRemfonts = 1; /* Report a single standard font (8x16) */
        }
        if (plFonts) {
            *plFonts = 0;    /* No standard font copied over */
        }
        return NO_ERROR;
    }

    /* Case 2: Program gets a buffer to receive the matrix cell size. */
    pMetrics[0].cx = 8;   /* Largura da célula: 8 píxeis */
    pMetrics[0].cy = 16;  /* Altura da célula: 16 píxeis */

    if (plFonts) {
        *plFonts = 1;     /* 1 struct filled */
    }
    if (plRemfonts) {
        *plRemfonts = 0;  /* No more fonts to read */
    }

    return NO_ERROR;
}

/* VioGetBuf (#31) */
APIRET CDECL os2_VioGetBuf(PULONG pLVB, PUSHORT pcbLVB, HVIO hvio) {
    if (hvio != 0) return ERROR_VIO_INVALID_HANDLE;
    if (!pLVB || !pcbLVB) return ERROR_VIO_INVALID_PARAMS;

    vio_ensure_lvb();
    if (!g_lvb_buffer) return 8; /* ERROR_NOT_ENOUGH_MEMORY */

    *pLVB   = (ULONG)(uintptr_t)g_lvb_buffer;
    *pcbLVB = OS2_LVB_SIZE;
    return NO_ERROR;
}

/* VioShowBuf (#43) */
APIRET CDECL os2_VioShowBuf(USHORT offLVB, USHORT cbLVB, HVIO hvio) {
    if (hvio != 0) return ERROR_VIO_INVALID_HANDLE;
    if (!g_lvb_buffer || offLVB >= OS2_LVB_SIZE) return NO_ERROR;

    ULONG max_bytes = OS2_LVB_SIZE - offLVB;
    ULONG len = (cbLVB > max_bytes) ? max_bytes : cbLVB;
    if (len < 2) return NO_ERROR;

    CHAR_INFO cells[OS2_LVB_COLS * OS2_LVB_ROWS];
    int total_cells = OS2_LVB_COLS * OS2_LVB_ROWS;

    for (int i = 0; i < total_cells; i++) {
        cells[i].Char.AsciiChar = (CHAR)g_lvb_buffer[i * 2];
        cells[i].Attributes     = (WORD)g_lvb_buffer[i * 2 + 1];
    }

    SHORT start_row = (SHORT)((offLVB / 2) / OS2_LVB_COLS);
    SHORT end_row   = (SHORT)(((offLVB + len - 1) / 2) / OS2_LVB_COLS);
    if (end_row >= OS2_LVB_ROWS) end_row = OS2_LVB_ROWS - 1;

    COORD buf_size  = { OS2_LVB_COLS, OS2_LVB_ROWS };
    COORD buf_coord = { 0, start_row };
    SMALL_RECT rect = { 0, start_row, OS2_LVB_COLS - 1, end_row };

    WriteConsoleOutputA(GetStdHandle(STD_OUTPUT_HANDLE), cells, buf_size, buf_coord, &rect);
    return NO_ERROR;
}



/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem - Corrected Stack Offsets & Pascal Cleanup)
 * ========================================================================= */

uint16_t os2_Vio16WrtTTY(CPU286_Context* ctx) {
    uint16_t cbString;
    uint16_t pStr_sel;
    uint16_t pStr_off;
    uint16_t hvio_val;
    char* host_string;
    APIRET rc;
    
    pStr_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    pStr_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    cbString  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    hvio_val  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    host_string = (char*)mode16to32(pStr_sel, pStr_off);
    if (!host_string) return 87; /* ERROR_INVALID_PARAMETER */

    rc = os2_VioWrtTTY(host_string, (ULONG)cbString, (HVIO)hvio_val);
    
    return (uint16_t)rc;
}

uint16_t os2_Vio16GetMode(CPU286_Context* ctx) {
    uint16_t pMode_sel, pMode_off;
    uint16_t hvio_val;
    void* host_struct;
    VIOMODEINFO mode32;
    APIRET rc;

    pMode_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    pMode_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    hvio_val  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4); /* Pascal order */

    host_struct = mode16to32(pMode_sel, pMode_off);
    if (!host_struct) return 160; /* ERROR_VIO_INVALID_PARMS */

    /* Read cb defined by the 16-bit application */
    mode32.cb = *(uint16_t*)host_struct;
    
    rc = os2_VioGetMode(&mode32, (HVIO)hvio_val);
    if (rc == NO_ERROR) {
        /* Make Marshalling back from 32-bits to 16-bits */
        memcpy(host_struct, &mode32, mode32.cb > 14 ? 14 : mode32.cb); 
    }

    return (uint16_t)rc;
}

uint16_t os2_Vio16QueryFonts(CPU286_Context* ctx) {
   
    /* Using Pascal mapping, the first argument (pcbMetrics) is at higher offset */
    /* Total number of bytes by this calls = 22 bytes */
    uint16_t plRemfonts_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
    uint16_t plRemfonts_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 24);

    uint16_t pMetrics_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t pMetrics_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);

    uint32_t lMetricsLength = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 14);

    uint16_t plFonts_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t plFonts_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);

    uint16_t pszFace_off    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t pszFace_sel    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);

    uint32_t flOptions      = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hvps           = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);


    ULONG*            host_plRemfonts = plRemfonts_sel ? (ULONG*)mode16to32(plRemfonts_sel, plRemfonts_off) : NULL;
    PVIOFONTCELLSIZE  host_pMetrics   = (pMetrics_sel && lMetricsLength > 0) ? (PVIOFONTCELLSIZE)mode16to32(pMetrics_sel, pMetrics_off) : NULL;
    ULONG*            host_plFonts    = plFonts_sel ? (ULONG*)mode16to32(plFonts_sel, plFonts_off) : NULL;
    PSZ               host_pszFace    = pszFace_sel ? (PSZ)mode16to32(pszFace_sel, pszFace_off) : NULL;

    ULONG remFonts32 = 0;
    ULONG numFonts32 = host_plFonts ? *host_plFonts : 0;

    APIRET rc = os2_VioQueryFonts(
        host_plRemfonts ? &remFonts32 : NULL,
        host_pMetrics,
        lMetricsLength,
        host_plFonts ? &numFonts32 : NULL,
        host_pszFace,
        flOptions,
        (HVPS)hvps
    );

    if (rc == NO_ERROR) {
        if (host_plRemfonts) *host_plRemfonts = remFonts32;
        if (host_plFonts)    *host_plFonts    = numFonts32;
    }

    return (uint16_t)rc;
}

/* Vio16GetBuf (#31) - Pascal: (PULONG pLVB, PUSHORT pcbLVB, HVIO hvio) -> 10 bytes */
uint16_t os2_Vio16GetBuf(CPU286_Context* ctx) {
    uint16_t lvb_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t lvb_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t cb_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cb_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hvio_val = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint32_t* host_pLVB = (uint32_t*)mode16to32(lvb_sel, lvb_off);
    uint16_t* host_pcb  = (uint16_t*)mode16to32(cb_sel, cb_off);
    if (!host_pLVB || !host_pcb) return ERROR_VIO_INVALID_PARAMS;

    ULONG flat32 = 0;
    USHORT cb16 = 0;
    APIRET rc = os2_VioGetBuf(&flat32, &cb16, (HVIO)hvio_val);
    if (rc == NO_ERROR) {
        if (g_lvb_sel16 == 0 && virtual_ldt) {
            for (int i = 16; i < 8192; i++) {
                if (!virtual_ldt[i].present && virtual_ldt[i].base == 0) {
                    virtual_ldt[i].base    = (uint32_t)(uintptr_t)g_lvb_buffer;
                    virtual_ldt[i].limit   = OS2_LVB_SIZE - 1;
                    virtual_ldt[i].present = 1;
                    virtual_ldt[i].type    = LDT_TYPE_SEGMENT;
                    g_lvb_sel16 = (uint16_t)((i << 3) | 0x0007);
                    break;
                }
            }
        }
        *host_pLVB = ((uint32_t)g_lvb_sel16 << 16); /* Far Ptr 16:16 (sel:0000) */
        *host_pcb  = cb16;
    }
    return (uint16_t)rc;
}

/* Vio16ShowBuf (#43) - Pascal: (USHORT offLVB, USHORT cbLVB, HVIO hvio) -> 6 bytes */
uint16_t os2_Vio16ShowBuf(CPU286_Context* ctx) {
    uint16_t offLVB   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cbLVB    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hvio_val = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_VioShowBuf(offLVB, cbLVB, (HVIO)hvio_val);
}


/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Marshalling)
 * ========================================================================= */

uint32_t os2_Vio32WrtTTY(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_VioWrtTTY((PCH)(uintptr_t)args[0], args[1], (HVIO)args[2]);
}

uint32_t os2_Vio32GetMode(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_VioGetMode((PVIOMODEINFO)(uintptr_t)args[0], (HVIO)args[1]);
}

uint32_t os2_Vio32QueryFonts(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_VioQueryFonts(
        (PULONG)(uintptr_t)args[0],
                             (PVIOFONTCELLSIZE)(uintptr_t)args[1],
                             args[2],
                             (PULONG)(uintptr_t)args[3],
                             (PSZ)(uintptr_t)args[4],
                             args[5],
                             (HVPS)args[6]
    );
}

/* 32-bit LX Wrappers */
uint32_t os2_Vio32GetBuf(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_VioGetBuf((PULONG)(uintptr_t)args[0], (PUSHORT)(uintptr_t)args[1], (HVIO)args[2]);
}

uint32_t os2_Vio32ShowBuf(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_VioShowBuf((USHORT)args[0], (USHORT)args[1], (HVIO)args[2]);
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
        pfnRegister("VIOCALLS", 19, "VIOWRTTTY",     8,  os2_Vio16WrtTTY);
        pfnRegister("VIOCALLS", 21, "VIOGETMODE",    6,  os2_Vio16GetMode);
        pfnRegister("VIOCALLS", 31, "VIOGETBUF",     10, os2_Vio16GetBuf);
        pfnRegister("VIOCALLS", 43, "VIOSHOWBUF",    6,  os2_Vio16ShowBuf);
        pfnRegister("VIOCALLS", 64, "VIOQUERYFONTS", 26, os2_Vio16QueryFonts);
       

        /* 32-bit LX Syscalls */
        pfnRegister32("VIOCALLS", 19, "VIOWRTTTY",     os2_Vio32WrtTTY);
        pfnRegister32("VIOCALLS", 21, "VIOGETMODE",    os2_Vio32GetMode);
        pfnRegister32("VIOCALLS", 31, "VIOGETBUF",     os2_Vio32GetBuf);
        pfnRegister32("VIOCALLS", 43, "VIOSHOWBUF",    os2_Vio32ShowBuf);
        pfnRegister32("VIOCALLS", 64, "VIOQUERYFONTS", os2_Vio32QueryFonts);

        printf("[Viocalls] Autonomous 16/32-bit registration completed via runtime linking.\n");
        fflush(stdout);
    }
    return TRUE;
}
