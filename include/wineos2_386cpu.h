/*
 *  wineos2_386cpu.h - Hybrid Intel 386 Ring 3 Engine for Wine-OS/2 (32-bit Flat LX)
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef WINEOS2_386CPU_H
#define WINEOS2_386CPU_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include "os2types.h"
#include "wineos2_sys3175.h"

/* ============================================================================
 * 1. DYNAMIC 32-BIT SYSCALL TABLE & TRAMPOLINE SETTINGS (Symmetric to NE LDT)
 * ============================================================================ */
#define OS2_TRAMPOLINE_BASE       0xF0000000U
#define OS2_TRAMPOLINE_MASK       0xFF000000U
#define OS2_TRAMPOLINE_INDEX_MASK 0x00FFFFFFU
#define OS2_MAKE_TRAMPOLINE(idx)  (OS2_TRAMPOLINE_BASE | ((uint32_t)(idx) & OS2_TRAMPOLINE_INDEX_MASK))

/* Special return address to gracefully terminate a 32-bit thread */
#define OS2_THREAD_EXIT_SENTINEL  0xFFFFFFFEU

#define SYSCALL32_MAX_ENTRIES     4096

typedef struct CPU386_STATE CPU386_STATE;
typedef uint32_t (*PFN_OS2_THUNK32)(CPU386_STATE *cpu);

typedef struct {
    bool            present;
    char            mod_name[MAX_PATH];
    char            func_name[64];
    uint32_t        ordinal;
    PFN_OS2_THUNK32 wine_thunk;
} OS2_SYSCALL32_ENTRY;


/* Dynamic registration & lookup APIs exported by wineos2_main.c */
uint32_t wineos2_register_syscall32(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);
uint32_t wineos2_get_syscall32_trampoline(const char* mod_name, uint32_t ordinal);
uint32_t wineos2_get_syscall32_trampoline_by_name(const char* mod_name, const char* func_name);

/* Shared table linkage between Loader and DLL modules */
#ifdef WINEOS2_DLL_MODULE
extern OS2_SYSCALL32_ENTRY* virtual_syscall32;
#else
extern OS2_SYSCALL32_ENTRY virtual_syscall32[SYSCALL32_MAX_ENTRIES];
#endif

/* ============================================================================
 * 2. CPU 386 STATE & THREAD STARTUP CONTEXT
 * ============================================================================ */
struct CPU386_STATE {
    union {
        uint32_t reg32[8];
        uint16_t reg16[16];
        uint8_t  reg8[32];
        struct {
            uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
        };
    };

    uint32_t eip;
    uint32_t eflags;

    /* Segment selectors (Flat 0:32, except FS which maps to OS/2 TIB) */
    uint16_t cs, ds, es, ss, fs, gs;
    uint16_t host_fs;   /* Saved Wine/Win32 TEB FS selector for C thunks */
    uint32_t fs_base;   /* Linear address of OS2_TIB */

    /* OS/2 32-bit Process & Thread Environment (from os2types.h) */
    POS2_TIB tib;
    POS2_PIB pib;

    /* Execution Control */
    bool     running;
    uint32_t exit_code;
    bool     exit_process;
    void    *active_callback_frame;

    /* Prefix tracking for current instruction */
    uint8_t  seg_override;
    bool     operand_size_16;
    bool     addr_size_16;

    void    *user_data;
};

typedef struct _OS2_THREAD_START_CTX {
    uint32_t entry_eip;
    uint32_t stack_top;
    uint32_t stack_size;
    uint32_t thread_arg;
    TID      tid;
    bool     is_main_thread;
    POS2_PIB pib;
    void    *user_data;
} OS2_THREAD_START_CTX;

/* ============================================================================
 * 3. STACK, TILING (0:32 <-> 16:16) AND TIB/PIB HELPERS (Pure NTAPI)
 * ============================================================================ */
static inline void cpu386_push32(CPU386_STATE *cpu, uint32_t val) {
    cpu->esp -= 4;
    *(uint32_t *)(uintptr_t)cpu->esp = val;
}

static inline uint32_t cpu386_pop32(CPU386_STATE *cpu) {
    uint32_t val = *(uint32_t *)(uintptr_t)cpu->esp;
    cpu->esp += 4;
    return val;
}

/* Dos32FlatToSel (#425) & Dos32SelToFlat (#426) */
static inline OS2_SEGPTR os2_flat_to_sel(OS2_FLATPTR32 flat_addr) {
    uint16_t sel = (uint16_t)(((flat_addr >> 16) << 3) | 0x0007U);
    uint16_t off = (uint16_t)(flat_addr & 0xFFFFU);
    return ((uint32_t)sel << 16) | off;
}

static inline OS2_FLATPTR32 os2_sel_to_flat(OS2_SEGPTR sel_ptr) {
    uint16_t sel = (uint16_t)(sel_ptr >> 16);
    uint16_t off = (uint16_t)(sel_ptr & 0xFFFFU);
    return (((uint32_t)(sel >> 3)) << 16) | off;
}

static inline void os2_pib_init(POS2_PIB pib, ULONG hmod, PCH cmd_line, PCH env_block) {
    if (!pib) return;
    memset(pib, 0, sizeof(OS2_PIB));
    pib->pib_ulpid  = (ULONG)GetCurrentProcessId();
    pib->pib_ulppid = 0;
    pib->pib_ulhmte = hmod;
    pib->pib_pchcmd = cmd_line;
    pib->pib_pchenv = env_block;
    pib->pib_ultype = 2; /* VIO / Windowed Console */
}

static inline POS2_TIB os2_tib_create(TID tid, uint32_t stack_top, uint32_t stack_limit) {
    PVOID base_addr = NULL;
    /* Allocate 2 pages (8 KB) so EMX/Watcom TIB extension fields above sizeof(OS2_TIB) read cleanly as 0 */
    SIZE_T region_size = 0x2000;

    NTSTATUS status = NtAllocateVirtualMemory(
        GetCurrentProcess(),
                                              &base_addr,
                                              0,
                                              &region_size,
                                              MEM_COMMIT | MEM_RESERVE,
                                              PAGE_READWRITE
    );

    if (status != STATUS_SUCCESS || !base_addr) return NULL;

    POS2_TIB tib = (POS2_TIB)base_addr;
    memset(tib, 0, region_size);

    tib->tib_pexchain    = 0xFFFFFFFFU; /* End of SEH chain */
    tib->tib_pstack      = stack_limit;
    tib->tib_pstacklimit = stack_top;
    tib->tib_version     = 20;
    tib->tib_ordinal     = tid;
    tib->tib_self        = (ULONG)(uintptr_t)tib;
    tib->tib_ptib2       = (ULONG)(uintptr_t)&tib->tib2_inline;

    tib->tib2_inline.tib2_ultid   = tid;
    tib->tib2_inline.tib2_ulpri   = 0x0200; /* Regular priority class */
    tib->tib2_inline.tib2_version = 20;

    return tib;
}


static inline void os2_tib_destroy(POS2_TIB tib) {
    if (tib) {
        PVOID base_addr = (PVOID)tib;
        SIZE_T region_size = 0;
        NtFreeVirtualMemory(GetCurrentProcess(), &base_addr, &region_size, MEM_RELEASE);
    }
}

/* ============================================================================
 * 4. MODR/M & SIB DECODER (32-BIT FLAT + FS: TIB SEGMENT OVERRIDE)
 * ============================================================================ */
typedef struct {
    bool     is_reg;      /* true = register operand (mod == 3), false = memory */
    uint8_t  reg;         /* 'reg' field (bits 5..3) or opcode extension */
    uint8_t  rm_reg;      /* Register index if is_reg == true */
    uint32_t eff_addr;    /* Effective linear address (includes fs_base if FS:) */
    uint8_t  bytes_used;  /* Total bytes consumed (ModR/M + SIB + Displacement) */
} MODRM_DECODED;

static inline uint32_t cpu386_get_seg_base(const CPU386_STATE *cpu) {
    if (cpu->seg_override == 0x64) return cpu->fs_base; /* FS: -> OS2_TIB */
    return 0; /* DS, ES, SS are Flat 0:32 */
}

static inline MODRM_DECODED cpu386_decode_modrm32(const CPU386_STATE *cpu, const uint8_t *p) {
    MODRM_DECODED res;
    memset(&res, 0, sizeof(res));

    uint8_t modrm = p[0];
    uint8_t mod   = (modrm >> 6) & 0x03;
    res.reg       = (modrm >> 3) & 0x07;
    uint8_t rm    = modrm & 0x07;
    uint8_t len   = 1;

    if (mod == 3) {
        res.is_reg     = true;
        res.rm_reg     = rm;
        res.bytes_used = 1;
        return res;
    }

    res.is_reg = false;
    uint32_t addr = 0;

    if (rm == 4) {
        /* SIB byte present */
        uint8_t sib   = p[len++];
        uint8_t scale = (sib >> 6) & 0x03;
        uint8_t index = (sib >> 3) & 0x07;
        uint8_t base  = sib & 0x07;

        if (base == 5 && mod == 0) {
            uint32_t disp32 = 0;
            memcpy(&disp32, &p[len], 4);
            len += 4;
            addr += disp32;
        } else {
            addr += cpu->reg32[base];
        }

        if (index != 4) {
            addr += (cpu->reg32[index] << scale);
        }
    } else if (rm == 5 && mod == 0) {
        /* disp32 only (e.g. FS:[0x18]) */
        uint32_t disp32 = 0;
        memcpy(&disp32, &p[len], 4);
        len += 4;
        addr += disp32;
    } else {
        addr += cpu->reg32[rm];
    }

    if (mod == 1) {
        int8_t disp8 = (int8_t)p[len++];
        addr += (int32_t)disp8;
    } else if (mod == 2) {
        uint32_t disp32 = 0;
        memcpy(&disp32, &p[len], 4);
        len += 4;
        addr += disp32;
    }

    res.eff_addr   = cpu386_get_seg_base(cpu) + addr;
    res.bytes_used = len;
    return res;
}

static inline uint32_t cpu386_read_rm(const CPU386_STATE *cpu, const MODRM_DECODED *m) {
    if (cpu->operand_size_16) {
        return m->is_reg ? cpu->reg16[m->rm_reg * 2] : *(uint16_t *)(uintptr_t)m->eff_addr;
    }
    return m->is_reg ? cpu->reg32[m->rm_reg] : *(uint32_t *)(uintptr_t)m->eff_addr;
}

static inline void cpu386_write_rm(CPU386_STATE *cpu, const MODRM_DECODED *m, uint32_t val) {
    if (cpu->operand_size_16) {
        if (m->is_reg) cpu->reg16[m->rm_reg * 2] = (uint16_t)val;
        else *(uint16_t *)(uintptr_t)m->eff_addr = (uint16_t)val;
    } else {
        if (m->is_reg) cpu->reg32[m->rm_reg] = val;
        else *(uint32_t *)(uintptr_t)m->eff_addr = val;
    }
}

static inline uint32_t cpu386_read_reg(const CPU386_STATE *cpu, uint8_t reg_idx) {
    return cpu->operand_size_16 ? cpu->reg16[reg_idx * 2] : cpu->reg32[reg_idx];
}

static inline void cpu386_write_reg(CPU386_STATE *cpu, uint8_t reg_idx, uint32_t val) {
    if (cpu->operand_size_16) cpu->reg16[reg_idx * 2] = (uint16_t)val;
    else cpu->reg32[reg_idx] = val;
}

static inline uint8_t cpu386_read_reg8(const CPU386_STATE *cpu, uint8_t reg_idx) {
    /* 0=AL, 1=CL, 2=DL, 3=BL, 4=AH, 5=CH, 6=DH, 7=BH */
    uint8_t base = reg_idx & 0x03;
    uint8_t high = (reg_idx >> 2) & 0x01;
    return cpu->reg8[(base * 4) + high];
}

static inline void cpu386_write_reg8(CPU386_STATE *cpu, uint8_t reg_idx, uint8_t val) {
    uint8_t base = reg_idx & 0x03;
    uint8_t high = (reg_idx >> 2) & 0x01;
    cpu->reg8[(base * 4) + high] = val;
}

static inline uint8_t cpu386_read_rm8(const CPU386_STATE *cpu, const MODRM_DECODED *m) {
    return m->is_reg ? cpu386_read_reg8(cpu, m->rm_reg) : *(uint8_t *)(uintptr_t)m->eff_addr;
}

static inline void cpu386_write_rm8(CPU386_STATE *cpu, const MODRM_DECODED *m, uint8_t val) {
    if (m->is_reg) cpu386_write_reg8(cpu, m->rm_reg, val);
    else *(uint8_t *)(uintptr_t)m->eff_addr = val;
}

static inline uint32_t cpu386_calc_parity(uint8_t lsb) {
    lsb ^= lsb >> 4;
    lsb ^= lsb >> 2;
    lsb ^= lsb >> 1;
    return (~lsb & 1U) ? 0x00000004U : 0U; /* PF = bit 2 */
}

static inline void cpu386_update_sub_flags8(CPU386_STATE *cpu, uint8_t dst, uint8_t src) {
    uint32_t res = (uint32_t)dst - (uint32_t)src;
    uint8_t r8 = (uint8_t)res;
    cpu->eflags &= ~0x000008D5U; /* Clear CF, PF, AF, ZF, SF, OF */
    if (dst < src) cpu->eflags |= 0x00000001U; /* CF */
        cpu->eflags |= cpu386_calc_parity(r8);     /* PF */
        if ((dst & 0x0F) < (src & 0x0F)) cpu->eflags |= 0x00000010U; /* AF */
            if (r8 == 0) cpu->eflags |= 0x00000040U;   /* ZF */
                if (r8 & 0x80) cpu->eflags |= 0x00000080U; /* SF */
                    if (((dst ^ src) & 0x80) && ((dst ^ r8) & 0x80)) cpu->eflags |= 0x00000800U; /* OF */
}

static inline void cpu386_update_sub_flags32(CPU386_STATE *cpu, uint32_t dst, uint32_t src) {
    uint32_t res = dst - src;
    cpu->eflags &= ~0x000008D5U;
    if (dst < src) cpu->eflags |= 0x00000001U;
    cpu->eflags |= cpu386_calc_parity((uint8_t)res);
    if ((dst & 0x0F) < (src & 0x0F)) cpu->eflags |= 0x00000010U;
    if (res == 0) cpu->eflags |= 0x00000040U;
    if (res & 0x80000000U) cpu->eflags |= 0x00000080U;
    if (((dst ^ src) & 0x80000000U) && ((dst ^ res) & 0x80000000U)) cpu->eflags |= 0x00000800U;
}

static inline void cpu386_update_add_flags32(CPU386_STATE *cpu, uint32_t dst, uint32_t src) {
    uint64_t res = (uint64_t)dst + (uint64_t)src;
    uint32_t r32 = (uint32_t)res;
    cpu->eflags &= ~0x000008D5U;
    if (res > 0xFFFFFFFFULL) cpu->eflags |= 0x00000001U;
    cpu->eflags |= cpu386_calc_parity((uint8_t)r32);
    if (((dst & 0x0F) + (src & 0x0F)) > 0x0F) cpu->eflags |= 0x00000010U;
    if (r32 == 0) cpu->eflags |= 0x00000040U;
    if (r32 & 0x80000000U) cpu->eflags |= 0x00000080U;
    if (!((dst ^ src) & 0x80000000U) && ((dst ^ r32) & 0x80000000U)) cpu->eflags |= 0x00000800U;
}

static inline void cpu386_update_logic_flags32(CPU386_STATE *cpu, uint32_t res) {
    cpu->eflags &= ~0x000008D5U;
    cpu->eflags |= cpu386_calc_parity((uint8_t)res);
    if (res == 0) cpu->eflags |= 0x00000040U;
    if (res & 0x80000000U) cpu->eflags |= 0x00000080U;
}


/* ============================================================================
 * 5. THREAD INITIALIZATION, EXIT CONTROL & SINGLE-STEP INTERPRETER
 * ============================================================================ */
static inline void cpu386_init_thread_context(CPU386_STATE *cpu, OS2_THREAD_START_CTX *ctx) {
    memset(cpu, 0, sizeof(CPU386_STATE));
    cpu->eip    = ctx->entry_eip;
    cpu->esp    = ctx->stack_top & ~0x3U; /* 4-byte stack alignment */
    cpu->ebp    = 0;
    cpu->eflags = 0x00000202U; /* IF=1 */
    /* Default OS/2 Warp Flat Selectors */
    cpu->cs = 0x005B;
    cpu->ds = 0x0053;
    cpu->es = 0x0053;
    cpu->ss = 0x0053;
    cpu->fs = 0x150B;
    cpu->gs = 0x0000;
    uint32_t effective_stack_sz = (ctx->stack_size < 0x20000) ? 0x20000 : ctx->stack_size;
    uint32_t stack_limit = (ctx->stack_top > effective_stack_sz) ? (ctx->stack_top - effective_stack_sz) : 0x1000;
    cpu->tib = os2_tib_create(ctx->tid, cpu->esp, stack_limit);
    cpu->pib = ctx->pib;
    cpu->fs_base = (uint32_t)(uintptr_t)cpu->tib;
    cpu->user_data = ctx->user_data;
    cpu->running   = true;
    /*Debugging*/
    printf("[CPU386] TIB=%p | ESP=0x%08X | tib_pstack(FS:04)=0x%08X | tib_pstacklimit(FS:08)=0x%08X | stack_sz=0x%X\n",
           cpu->tib, cpu->esp, cpu->tib->tib_pstack, cpu->tib->tib_pstacklimit, ctx->stack_size);
    /* End debugging*/
    if (ctx->is_main_thread && ctx->pib) {
        /* OS/2 32-bit _System Main Entry Stack Layout:
         * [ESP+0]  = Return Address (sentinel)
         * [ESP+4]  = Module Handle (hMod)
         * [ESP+8]  = Reserved (0)
         * [ESP+12] = Environment Pointer
         * [ESP+16] = Command Line Pointer */
         cpu386_push32(cpu, (uint32_t)(uintptr_t)ctx->pib->pib_pchcmd);
         cpu386_push32(cpu, (uint32_t)(uintptr_t)ctx->pib->pib_pchenv);
         cpu386_push32(cpu, 0);
         cpu386_push32(cpu, ctx->pib->pib_ulhmte);
         cpu386_push32(cpu, OS2_THREAD_EXIT_SENTINEL);
    } else {
        /* Secondary Thread created by DosCreateThread(pfn, ulParam):
        * [ESP+0] = Return Address (sentinel -> auto DosExit thread)
        * [ESP+4] = ulParam (thread_arg) */
        cpu386_push32(cpu, ctx->thread_arg);
        cpu386_push32(cpu, OS2_THREAD_EXIT_SENTINEL);
    }
}
static inline void cpu386_request_exit(CPU386_STATE* cpu, ULONG action, ULONG result_code) {
    if (!cpu) return;
    cpu->exit_code    = result_code;
    cpu->exit_process = (action != EXIT_THREAD); /* EXIT_THREAD = 0, EXIT_PROCESS = 1 */
        cpu->running      = false;
}
/* Executes a single 386 instruction (used by VEH on FS: faults & step debugging) */
static inline int cpu386_step(CPU386_STATE *cpu) {
    if (!cpu) return -1;
    /* 1. Thread graceful return via sentinel address */
    if (cpu->eip == OS2_THREAD_EXIT_SENTINEL) {
        cpu386_request_exit(cpu, EXIT_THREAD, cpu->eax);
        return 0;
    }
    /* 2. Dynamic OS/2 32-bit API Trampoline Interception (0xF0xxxxxx) */
    if ((cpu->eip & OS2_TRAMPOLINE_MASK) == OS2_TRAMPOLINE_BASE) {
        uint32_t idx = cpu->eip & OS2_TRAMPOLINE_INDEX_MASK;
        uint32_t ret_eip = cpu386_pop32(cpu);
        if (idx > 0 && idx < SYSCALL32_MAX_ENTRIES && virtual_syscall32[idx].present) {
            OS2_SYSCALL32_ENTRY* entry = &virtual_syscall32[idx];
            if (entry->wine_thunk) {
                printf("[API TRACE: CPU386] Calling Syscall32: %s #%u (%s)\n",
                       entry->mod_name, entry->ordinal, entry->func_name);
                fflush(stdout);
                cpu->eax = entry->wine_thunk(cpu);
            } else {
                fprintf(stderr, "[ERROR: CPU386] Unimplemented Syscall32: %s #%u (%s)\n",
                        entry->mod_name, entry->ordinal, entry->func_name);
                cpu->eax = 1; /* ERROR_INVALID_FUNCTION */
            }
        } else {
            fprintf(stderr, "[CPU386] Invalid Trampoline Index: 0x%08X\n", cpu->eip);
            cpu->eax = 1;
        }
        if (cpu->running) {
            cpu->eip = ret_eip;
        }
        return 0;
    }
    /* 3. Prefix Parsing Loop */
    cpu->seg_override    = 0;
    cpu->operand_size_16 = false;
    cpu->addr_size_16    = false;
    uint8_t *code = (uint8_t *)(uintptr_t)cpu->eip;
    bool parsing_prefixes = true;
    while (parsing_prefixes) {
        switch (*code) {
            case 0x64: /* FS: Segment Override (TIB Access) */
                cpu->seg_override = 0x64;
                cpu->eip++;
                code++;
                break;
            case 0x65: /* GS: Segment Override */
                cpu->seg_override = 0x65;
                cpu->eip++;
                code++;
                break;
            case 0x66: /* Operand-Size Override (16-bit) */
                cpu->operand_size_16 = true;
                cpu->eip++;
                code++;
                break;
            case 0x67: /* Address-Size Override (16-bit) */
    cpu->addr_size_16 = true;
    cpu->eip++;
    code++;
    break;
            default:
                parsing_prefixes = false;
                break;
        }
    }
    uint8_t op = *code;
    switch (op) {
        case 0x90: /* NOP */
            cpu->eip += 1;
            break;
        case 0x50: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x56: case 0x57: /* PUSH reg32 */
            cpu386_push32(cpu, cpu->reg32[op - 0x50]);
            cpu->eip += 1;
            break;
        case 0x58: case 0x59: case 0x5A: case 0x5B:
        case 0x5C: case 0x5D: case 0x5E: case 0x5F: /* POP reg32 */
            cpu->reg32[op - 0x58] = cpu386_pop32(cpu);
            cpu->eip += 1;
            break;
        case 0x68: { /* PUSH imm32 */
            uint32_t imm = 0;
            memcpy(&imm, code + 1, 4);
            cpu386_push32(cpu, imm);
            cpu->eip += 5;
            break;
        }
        case 0x6A: { /* PUSH imm8 (sign-extended) */
            int32_t imm = (int8_t)code[1];
            cpu386_push32(cpu, (uint32_t)imm);
            cpu->eip += 2;
            break;
        }
        case 0x38: { /* CMP r/m8, r8 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            cpu386_update_sub_flags8(cpu, cpu386_read_rm8(cpu, &m), cpu386_read_reg8(cpu, m.reg));
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x39: { /* CMP r/m32, r32 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint32_t dst = cpu386_read_rm(cpu, &m);
            uint32_t src = cpu386_read_reg(cpu, m.reg);
            if (cpu->operand_size_16) cpu386_update_sub_flags32(cpu, (uint32_t)(int16_t)dst, (uint32_t)(int16_t)src);
            else cpu386_update_sub_flags32(cpu, dst, src);
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x3A: { /* CMP r8, r/m8 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            cpu386_update_sub_flags8(cpu, cpu386_read_reg8(cpu, m.reg), cpu386_read_rm8(cpu, &m));
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x3B: { /* CMP r32, r/m32 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint32_t dst = cpu386_read_reg(cpu, m.reg);
            uint32_t src = cpu386_read_rm(cpu, &m);
            if (cpu->operand_size_16) cpu386_update_sub_flags32(cpu, (uint32_t)(int16_t)dst, (uint32_t)(int16_t)src);
            else cpu386_update_sub_flags32(cpu, dst, src);
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x80: { /* GRP1 r/m8, imm8 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint8_t dst = cpu386_read_rm8(cpu, &m);
            uint8_t imm = code[1 + m.bytes_used];
            switch (m.reg) {
                case 0: cpu386_write_rm8(cpu, &m, dst + imm); break;
                case 1: cpu386_write_rm8(cpu, &m, dst | imm); break;
                case 4: cpu386_write_rm8(cpu, &m, dst & imm); break;
                case 5: cpu386_update_sub_flags8(cpu, dst, imm); cpu386_write_rm8(cpu, &m, dst - imm); break;
                case 6: cpu386_write_rm8(cpu, &m, dst ^ imm); break;
                case 7: cpu386_update_sub_flags8(cpu, dst, imm); break; /* CMP */
                default:
                    fprintf(stderr, "[CPU386] Unimplemented 0x80 /%u at EIP=0x%08X\n", m.reg, cpu->eip);
                    cpu->running = false;
                    return -1;
            }
            cpu->eip += 2 + m.bytes_used;
            break;
        }
                case 0x81:   /* GRP1 r/m32, imm32 */
                case 0x83: { /* GRP1 r/m32, imm8 (sign-extended) */
                    MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                    uint32_t dst = cpu386_read_rm(cpu, &m);
                    uint32_t imm = 0;
                    uint8_t imm_len = 0;
                    if (op == 0x83) {
                        imm = (uint32_t)(int32_t)(int8_t)code[1 + m.bytes_used];
                        imm_len = 1;
                    } else if (cpu->operand_size_16) {
                        uint16_t imm16 = 0;
                        memcpy(&imm16, code + 1 + m.bytes_used, 2);
                        imm = (uint32_t)(int32_t)(int16_t)imm16;
                        imm_len = 2;
                    } else {
                        memcpy(&imm, code + 1 + m.bytes_used, 4);
                        imm_len = 4;
                    }
                    switch (m.reg) {
                        case 0: cpu386_update_add_flags32(cpu, dst, imm); cpu386_write_rm(cpu, &m, dst + imm); break;
                        case 1: cpu386_update_logic_flags32(cpu, dst | imm); cpu386_write_rm(cpu, &m, dst | imm); break;
                        case 4: cpu386_update_logic_flags32(cpu, dst & imm); cpu386_write_rm(cpu, &m, dst & imm); break;
                        case 5: cpu386_update_sub_flags32(cpu, dst, imm); cpu386_write_rm(cpu, &m, dst - imm); break;
                        case 6: cpu386_update_logic_flags32(cpu, dst ^ imm); cpu386_write_rm(cpu, &m, dst ^ imm); break;
                        case 7: cpu386_update_sub_flags32(cpu, dst, imm); break; /* CMP */
                        default:
                            fprintf(stderr, "[CPU386] Unimplemented 0x%02X /%u at EIP=0x%08X\n", op, m.reg, cpu->eip);
                            cpu->running = false;
                            return -1;
                    }
                    cpu->eip += 1 + m.bytes_used + imm_len;
                    break;
                }
                        case 0x88: { /* MOV r/m8, r8 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            cpu386_write_rm8(cpu, &m, cpu386_read_reg8(cpu, m.reg));
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x8A: { /* MOV r8, r/m8 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            cpu386_write_reg8(cpu, m.reg, cpu386_read_rm8(cpu, &m));
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x01: { /* ADD r/m32, r32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t dst = cpu386_read_rm(cpu, &m);
                            uint32_t src = cpu386_read_reg(cpu, m.reg);
                            cpu386_update_add_flags32(cpu, dst, src);
                            cpu386_write_rm(cpu, &m, dst + src);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x03: { /* ADD r32, r/m32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t dst = cpu386_read_reg(cpu, m.reg);
                            uint32_t src = cpu386_read_rm(cpu, &m);
                            cpu386_update_add_flags32(cpu, dst, src);
                            cpu386_write_reg(cpu, m.reg, dst + src);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x29: { /* SUB r/m32, r32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t dst = cpu386_read_rm(cpu, &m);
                            uint32_t src = cpu386_read_reg(cpu, m.reg);
                            cpu386_update_sub_flags32(cpu, dst, src);
                            cpu386_write_rm(cpu, &m, dst - src);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x2B: { /* SUB r32, r/m32 (ex: SUB EAX, FS:[0x04] no Watcom __STK!) */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t dst = cpu386_read_reg(cpu, m.reg);
                            uint32_t src = cpu386_read_rm(cpu, &m);
                            cpu386_update_sub_flags32(cpu, dst, src);
                            cpu386_write_reg(cpu, m.reg, dst - src);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x31: { /* XOR r/m32, r32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t res = cpu386_read_rm(cpu, &m) ^ cpu386_read_reg(cpu, m.reg);
                            cpu386_update_logic_flags32(cpu, res);
                            cpu386_write_rm(cpu, &m, res);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x33: { /* XOR r32, r/m32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t res = cpu386_read_reg(cpu, m.reg) ^ cpu386_read_rm(cpu, &m);
                            cpu386_update_logic_flags32(cpu, res);
                            cpu386_write_reg(cpu, m.reg, res);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
                        case 0x85: { /* TEST r/m32, r32 */
                            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
                            uint32_t res = cpu386_read_rm(cpu, &m) & cpu386_read_reg(cpu, m.reg);
                            cpu386_update_logic_flags32(cpu, res);
                            cpu->eip += 1 + m.bytes_used;
                            break;
                        }
        case 0x89: { /* MOV r/m32, reg32 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            cpu386_write_rm(cpu, &m, cpu386_read_reg(cpu, m.reg));
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x8B: { /* MOV reg32, r/m32 (e.g. MOV EAX, FS:[0x18]) */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            cpu386_write_reg(cpu, m.reg, cpu386_read_rm(cpu, &m));
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x8D: { /* LEA reg32, m */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint32_t raw_offset = m.eff_addr - cpu386_get_seg_base(cpu);
            cpu386_write_reg(cpu, m.reg, raw_offset);
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0x8F: { /* POP r/m32 (e.g. POP FS:[0x00]) */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint32_t val = cpu386_pop32(cpu);
            cpu386_write_rm(cpu, &m, val);
            cpu->eip += 1 + m.bytes_used;
            break;
        }
        case 0xA1: { /* MOV EAX, moffs32 (e.g. MOV EAX, FS:[0x18]) */
            uint32_t offset = 0;
            memcpy(&offset, code + 1, 4);
            uint32_t addr = cpu386_get_seg_base(cpu) + offset;
            cpu386_write_reg(cpu, 0, cpu->operand_size_16 ? *(uint16_t*)(uintptr_t)addr : *(uint32_t*)(uintptr_t)addr);
            cpu->eip += 5;
            break;
        }
        case 0xA3: { /* MOV moffs32, EAX (e.g. MOV FS:[0x00], EAX) */
            uint32_t offset = 0;
            memcpy(&offset, code + 1, 4);
            uint32_t addr = cpu386_get_seg_base(cpu) + offset;
            if (cpu->operand_size_16) *(uint16_t*)(uintptr_t)addr = cpu->reg16[0];
            else *(uint32_t*)(uintptr_t)addr = cpu->eax;
            cpu->eip += 5;
            break;
        }
        case 0xB8: case 0xB9: case 0xBA: case 0xBB:
        case 0xBC: case 0xBD: case 0xBE: case 0xBF: { /* MOV reg32, imm32 */
            uint32_t imm = 0;
            memcpy(&imm, code + 1, 4);
            cpu->reg32[op - 0xB8] = imm;
            cpu->eip += 5;
            break;
        }
        case 0xC7: { /* MOV r/m32, imm32 */
            MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
            uint8_t imm_len = cpu->operand_size_16 ? 2 : 4;
            uint32_t imm = 0;
            memcpy(&imm, code + 1 + m.bytes_used, imm_len);
            cpu386_write_rm(cpu, &m, imm);
            cpu->eip += 1 + m.bytes_used + imm_len;
            break;
        }
        case 0xE8: { /* CALL rel32 */
            int32_t rel = 0;
            memcpy(&rel, code + 1, 4);
            uint32_t next_eip = cpu->eip + 5;
            cpu386_push32(cpu, next_eip);
            cpu->eip = next_eip + rel;
            break;
        }
        case 0xE9: { /* JMP rel32 */
            int32_t rel = 0;
            memcpy(&rel, code + 1, 4);
            cpu->eip = (cpu->eip + 5) + rel;
            break;
        }
        case 0xEB: { /* JMP rel8 */
            int8_t rel = (int8_t)code[1];
            cpu->eip = (cpu->eip + 2) + rel;
            break;
        }
        case 0xC3: /* RET near */
            cpu->eip = cpu386_pop32(cpu);
            break;
        case 0xC2: { /* RET imm16 */
            uint16_t pop_bytes = 0;
            memcpy(&pop_bytes, code + 1, 2);
            uint32_t ret_eip = cpu386_pop32(cpu);
            cpu->esp += pop_bytes;
            cpu->eip = ret_eip;
            break;
        }
        case 0xC9: /* LEAVE */
            cpu->esp = cpu->ebp;
            cpu->ebp = cpu386_pop32(cpu);
            cpu->eip += 1;
            break;
        case 0xFF: { /* Group 5: INC / DEC / CALL r/m32 / JMP r/m32 / PUSH r/m32 */
    MODRM_DECODED m = cpu386_decode_modrm32(cpu, code + 1);
    uint32_t val = cpu386_read_rm(cpu, &m);
    uint32_t next_eip = cpu->eip + 1 + m.bytes_used;
    switch (m.reg) {
        case 0: /* INC r/m32 */
            cpu386_write_rm(cpu, &m, val + 1);
            cpu->eip = next_eip;
            break;
        case 1: /* DEC r/m32 */
            cpu386_write_rm(cpu, &m, val - 1);
            cpu->eip = next_eip;
            break;
        case 2: /* CALL r/m32 */
            cpu386_push32(cpu, next_eip);
            cpu->eip = val;
            break;
        case 4: /* JMP r/m32 */
            cpu->eip = val;
            break;
        case 6: /* PUSH r/m32 (e.g. PUSH FS:[0x00]) */
            cpu386_push32(cpu, val);
            cpu->eip = next_eip;
            break;
        default:
            fprintf(stderr, "[CPU386] Unimplemented 0xFF /%u at EIP=0x%08X\n", m.reg, cpu->eip);
            cpu->running = false;
            return -1;
    }
    break;
    }
        case 0xCC: /* INT 3 */
            fprintf(stderr, "[CPU386] INT 3 Trap at EIP=0x%08X\n", cpu->eip);
            cpu->running = false;
            break;
        default:
            fprintf(stderr, "[CPU386] Unimplemented opcode 0x%02X (Prefix=0x%02X) at EIP=0x%08X\n",
                    op, cpu->seg_override, cpu->eip);
            cpu->running = false;
            return -1;
    }
    return 0;
        }
        /* Pure interpreter loop (available for fallback / single-step debugging) */
        static inline int cpu386_run(CPU386_STATE *cpu) {
            if (!cpu) return -1;
            while (cpu->running) {
                if (cpu386_step(cpu) != 0) return -1;
            }
            return (int)cpu->exit_code;
        }




/* ============================================================================
 * 6. HYBRID EXECUTION ENGINE: VECTORED EXCEPTION HANDLER & NtContinue
 * ============================================================================ */
#ifdef WINEOS2_DLL_MODULE
static inline CPU386_STATE* os2_get_current_cpu386(void) {
    typedef CPU386_STATE* (CDECL *PFN_get_cpu)(void);
    static PFN_get_cpu pfn_get = NULL;
    if (!pfn_get) {
        HMODULE hCore = GetModuleHandleA(NULL);
        if (hCore) pfn_get = (PFN_get_cpu)GetProcAddress(hCore, "wineos2_get_current_cpu386");
    }
    return pfn_get ? pfn_get() : NULL;
}

static inline void os2_set_current_cpu386(CPU386_STATE *cpu) {
    typedef void (CDECL *PFN_set_cpu)(CPU386_STATE*);
    static PFN_set_cpu pfn_set = NULL;
    if (!pfn_set) {
        HMODULE hCore = GetModuleHandleA(NULL);
        if (hCore) pfn_set = (PFN_set_cpu)GetProcAddress(hCore, "wineos2_set_current_cpu386");
    }
    if (pfn_set) pfn_set(cpu);
}

static inline void cpu386_ensure_veh_installed(void) {
    typedef void (CDECL *PFN_ensure_veh)(void);
    static PFN_ensure_veh pfn_veh = NULL;
    if (!pfn_veh) {
        HMODULE hCore = GetModuleHandleA(NULL);
        if (hCore) pfn_veh = (PFN_ensure_veh)GetProcAddress(hCore, "wineos2_ensure_veh");
    }
    if (pfn_veh) pfn_veh();
}
#else
__declspec(dllexport) CPU386_STATE* CDECL wineos2_get_current_cpu386(void);
__declspec(dllexport) void CDECL wineos2_set_current_cpu386(CPU386_STATE *cpu);
__declspec(dllexport) void CDECL wineos2_ensure_veh(void);
#define os2_get_current_cpu386      wineos2_get_current_cpu386
#define os2_set_current_cpu386      wineos2_set_current_cpu386
#define cpu386_ensure_veh_installed wineos2_ensure_veh
#endif

#define OS2_CALLBACK_RETURN_SENTINEL 0xFFFFFFFDU

typedef struct _OS2_CALLBACK_FRAME {
    CONTEXT                     return_ctx;
    uint32_t                    return_eax;
    bool                        active;
    bool                        created_temp_cpu;
    CPU386_STATE                temp_cpu;
    CPU386_STATE               *prev_cpu;
    struct _OS2_CALLBACK_FRAME *prev_frame;
} OS2_CALLBACK_FRAME;

static inline void cpu386_sync_from_win_context(CPU386_STATE *cpu, const CONTEXT *ctx) {
    cpu->eax    = ctx->Eax;
    cpu->ecx    = ctx->Ecx;
    cpu->edx    = ctx->Edx;
    cpu->ebx    = ctx->Ebx;
    cpu->esp    = ctx->Esp;
    cpu->ebp    = ctx->Ebp;
    cpu->esi    = ctx->Esi;
    cpu->edi    = ctx->Edi;
    cpu->eip    = ctx->Eip;
    cpu->eflags = ctx->EFlags;
}

static inline void cpu386_sync_to_win_context(const CPU386_STATE *cpu, CONTEXT *ctx) {
    ctx->Eax    = cpu->eax;
    ctx->Ecx    = cpu->ecx;
    ctx->Edx    = cpu->edx;
    ctx->Ebx    = cpu->ebx;
    ctx->Esp    = cpu->esp;
    ctx->Ebp    = cpu->ebp;
    ctx->Esi    = cpu->esi;
    ctx->Edi    = cpu->edi;
    ctx->Eip    = cpu->eip;
    ctx->EFlags = cpu->eflags;
    ctx->SegFs  = 0; /* Keep FS=0 in native mode to intercept TIB accesses */
}

#ifndef WINEOS2_DLL_MODULE
/* Clean exit landing pad when a 32-bit thread returns to OS2_THREAD_EXIT_SENTINEL */
static void os2_386_thread_cleanup_landing(void) {
    CPU386_STATE *cpu = os2_get_current_cpu386();
    ULONG rc = cpu ? cpu->exit_code : 0;
    if (cpu && cpu->tib) {
        os2_tib_destroy(cpu->tib);
        cpu->tib = NULL;
    }
    os2_set_current_cpu386(NULL);
    RtlExitUserThread(rc);
}

static LONG CALLBACK os2_386_vectored_handler(PEXCEPTION_POINTERS ExceptionInfo) {
    CPU386_STATE *cpu = os2_get_current_cpu386();
    if (!cpu || !cpu->running) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    PEXCEPTION_RECORD rec = ExceptionInfo->ExceptionRecord;
    PCONTEXT ctx = ExceptionInfo->ContextRecord;

    /* Restore Wine's native TEB FS selector while inside VEH / C Thunks */
    if (cpu->host_fs != 0) {
        ctx->SegFs = cpu->host_fs;
    }

    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        uint32_t fault_eip = (uint32_t)ctx->Eip;

        /* CASE 1: Thread returned to OS2_THREAD_EXIT_SENTINEL (0xFFFFFFFE) */
        if (fault_eip == OS2_THREAD_EXIT_SENTINEL) {
            cpu386_sync_from_win_context(cpu, ctx);
            cpu386_request_exit(cpu, EXIT_THREAD, cpu->eax);
            ctx->SegFs = cpu->host_fs;
            ctx->Eip   = (DWORD)(uintptr_t)os2_386_thread_cleanup_landing;
            return EXCEPTION_CONTINUE_EXECUTION;
        }

        /* CASE 1B: Guest callback returned to OS2_CALLBACK_RETURN_SENTINEL (0xFFFFFFFD) */
        if (fault_eip == OS2_CALLBACK_RETURN_SENTINEL) {
            OS2_CALLBACK_FRAME *cb = (OS2_CALLBACK_FRAME *)cpu->active_callback_frame;
            if (cb && cb->active) {
                cb->return_eax = (uint32_t)ctx->Eax;
                cb->active     = false;
                NtContinue(&cb->return_ctx, FALSE);
            }
            return EXCEPTION_CONTINUE_SEARCH;
        }

        /* CASE 2: OS/2 32-bit API Trampoline Call (0xF0xxxxxx) */
        if ((fault_eip & OS2_TRAMPOLINE_MASK) == OS2_TRAMPOLINE_BASE) {
            cpu386_sync_from_win_context(cpu, ctx);
            uint32_t idx = fault_eip & OS2_TRAMPOLINE_INDEX_MASK;
            uint32_t ret_eip = cpu386_pop32(cpu);
            if (idx > 0 && idx < SYSCALL32_MAX_ENTRIES && virtual_syscall32[idx].present) {
                OS2_SYSCALL32_ENTRY* entry = &virtual_syscall32[idx];
                if (entry->wine_thunk) {
                    printf("[HYBRID: API TRACE] Calling Syscall32: %s #%u (%s)\n",
                            entry->mod_name, entry->ordinal, entry->func_name);
                    fflush(stdout);
                    cpu->eax = entry->wine_thunk(cpu);
                } else {
                    fprintf(stderr, "[ERROR: HYBRID] Unimplemented Syscall32: %s #%u (%s)\n",
                            entry->mod_name, entry->ordinal, entry->func_name);
                    cpu->eax = 1; /* ERROR_INVALID_FUNCTION */
                }
            } else {
                fprintf(stderr, "[HYBRID] Invalid Trampoline Index: 0x%08X\n", fault_eip);
                cpu->eax = 1;
            }
            /* Check if thunk triggered DosExit */
            if (!cpu->running) {
                if (cpu->tib) {
                    os2_tib_destroy(cpu->tib);
                    cpu->tib = NULL;
                }
                os2_set_current_cpu386(NULL);
                if (cpu->exit_process) {
                    NtTerminateProcess(GetCurrentProcess(), (NTSTATUS)cpu->exit_code);
                }
                RtlExitUserThread((ULONG)cpu->exit_code);
            }
            cpu->eip = ret_eip;
            cpu386_sync_to_win_context(cpu, ctx);
            return EXCEPTION_CONTINUE_EXECUTION;
        }

        /* CASE 3: Instruction with FS: prefix (0x64) -> Emulate single instruction against OS2_TIB */
        uint8_t *code = (uint8_t *)(uintptr_t)fault_eip;
        bool has_fs_prefix = false;
        for (int i = 0; i < 4; i++) {
            if (code[i] == 0x64) { has_fs_prefix = true; break; }
            if (code[i] != 0x65 && code[i] != 0x66 && code[i] != 0x67) break;
        }
        if (has_fs_prefix) {
            cpu386_sync_from_win_context(cpu, ctx);
            if (cpu386_step(cpu) == 0) {
                cpu386_sync_to_win_context(cpu, ctx);
                return EXCEPTION_CONTINUE_EXECUTION;
            }
            fprintf(stderr, "[CPU386 FS: UNHANDLED] EIP=0x%08X Bytes: %02X %02X %02X %02X\n",
                    fault_eip, code[0], code[1], code[2], code[3]);
        }
    }

    /* CASE 4: Privileged Instructions (IN, OUT, CLI, STI, etc.) */
    if (rec->ExceptionCode == EXCEPTION_PRIV_INSTRUCTION) {
        cpu386_sync_from_win_context(cpu, ctx);
        if (cpu386_step(cpu) == 0) {
            cpu386_sync_to_win_context(cpu, ctx);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }

    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
        rec->ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION ||
        rec->ExceptionCode == EXCEPTION_PRIV_INSTRUCTION ||
        rec->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        rec->ExceptionCode == EXCEPTION_INT_OVERFLOW ||
        rec->ExceptionCode == EXCEPTION_ARRAY_BOUNDS_EXCEEDED ||
        rec->ExceptionCode == EXCEPTION_STACK_OVERFLOW) {

        if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
            uint8_t *b = (uint8_t *)(uintptr_t)rec->ExceptionAddress;
            fprintf(stderr, "[VEH UNHANDLED] EIP=0x%08X | FaultAddr=0x%08X (%s) | Bytes: %02X %02X %02X %02X %02X %02X\n",
                    (uint32_t)(uintptr_t)rec->ExceptionAddress,
                    (uint32_t)rec->ExceptionInformation[1],
                    rec->ExceptionInformation[0] == 0 ? "READ" : (rec->ExceptionInformation[0] == 1 ? "WRITE" : "EXEC"),
                    b[0], b[1], b[2], b[3], b[4], b[5]);
            fflush(stderr);
        }

        os2_show_sys3175_dialog(rec, ctx);
    }
    
        if (rec->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        fprintf(stderr, "[VEH OTHER EXCEPTION] Code=0x%08lX EIP=0x%08X\n",
                (unsigned long)rec->ExceptionCode, (uint32_t)(uintptr_t)rec->ExceptionAddress);
        fflush(stderr);
    }

    return EXCEPTION_CONTINUE_SEARCH;
}
#endif /* !WINEOS2_DLL_MODULE */

/* Enters native x86 execution cleanly via NtContinue (zero inline assembly) */
static inline void cpu386_enter_native(CPU386_STATE *cpu) {
    CONTEXT ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.ContextFlags = CONTEXT_FULL | CONTEXT_SEGMENTS | CONTEXT_FLOATING_POINT;
    RtlCaptureContext(&ctx);
    cpu->host_fs = (uint16_t)ctx.SegFs;
    cpu386_sync_to_win_context(cpu, &ctx);
    ctx.SegFs = 0;
    NtContinue(&ctx, FALSE);
}

/*
 * Call a 386 OS/2 function (_System / CDECL, until 4 args) fro native Wine C.
 * 100% NTAPI (RtlCaptureContext + NtContinue): Zero inline assembly (WoW64-safe).
 */
static inline uint32_t os2_386_call_guest(void *guest_fn, int argc,
                                          uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    if (!guest_fn) return 0;

    cpu386_ensure_veh_installed();

    OS2_CALLBACK_FRAME frame;
    memset(&frame, 0, sizeof(frame));
    frame.return_ctx.ContextFlags = CONTEXT_FULL | CONTEXT_SEGMENTS | CONTEXT_FLOATING_POINT;
    frame.active   = true;
    frame.prev_cpu = os2_get_current_cpu386();

    RtlCaptureContext(&frame.return_ctx);

    if (!frame.active) {
        CPU386_STATE *cur = os2_get_current_cpu386();
        if (cur) cur->active_callback_frame = frame.prev_frame;
        if (frame.created_temp_cpu) {
            if (frame.temp_cpu.tib) {
                os2_tib_destroy(frame.temp_cpu.tib);
                frame.temp_cpu.tib = NULL;
            }
           os2_set_current_cpu386(frame.prev_cpu);
}
return frame.return_eax;
}
CPU386_STATE *cpu = os2_get_current_cpu386();
if (!cpu) {
NT_TIB *win_tib = (NT_TIB *)NtCurrentTeb();
uint32_t sp_now = (uint32_t)frame.return_ctx.Esp;
uint32_t sp_limit = (win_tib && win_tib->StackLimit)
? (uint32_t)(uintptr_t)win_tib->StackLimit
: (sp_now > 0x10000 ? sp_now - 0x10000 : 0x1000);
frame.temp_cpu.tib     = os2_tib_create((TID)GetCurrentThreadId(), sp_now, sp_limit);
frame.temp_cpu.fs_base = (uint32_t)(uintptr_t)frame.temp_cpu.tib;
frame.temp_cpu.running = true;
frame.created_temp_cpu = true;
os2_set_current_cpu386(&frame.temp_cpu);
cpu = &frame.temp_cpu;
}
frame.prev_frame = (OS2_CALLBACK_FRAME *)cpu->active_callback_frame;
cpu->active_callback_frame = &frame;
cpu->host_fs = (uint16_t)frame.return_ctx.SegFs;
CONTEXT guest_ctx = frame.return_ctx;
uint32_t *sp = (uint32_t *)((uintptr_t)guest_ctx.Esp & ~0x3U);
if (argc >= 4) *(--sp) = a3;
if (argc >= 3) *(--sp) = a2;
if (argc >= 2) *(--sp) = a1;
if (argc >= 1) *(--sp) = a0;
*(--sp) = OS2_CALLBACK_RETURN_SENTINEL;
guest_ctx.Esp   = (DWORD)(uintptr_t)sp;
guest_ctx.Eip   = (DWORD)(uintptr_t)guest_fn;
guest_ctx.SegFs = 0;
NtContinue(&guest_ctx, FALSE);
return 0;
}


        /* ============================================================================
         •                           *
         7. NTAPI THREAD LAUNCHER (Used by Loader Main Thread)
         • ============================================================================ */

        static void WINAPI os2_386_thread_proc(void *lpParam) {
           cpu386_ensure_veh_installed();
           OS2_THREAD_START_CTX *ctx_in = (OS2_THREAD_START_CTX *)lpParam;
           OS2_THREAD_START_CTX local_ctx = *ctx_in;
            free(ctx_in);CPU386_STATE cpu;
             cpu386_init_thread_context(&cpu, &local_ctx);NT_TIB *win_tib = (NT_TIB *)NtCurrentTeb();
             if (win_tib && cpu.tib) {
              win_tib->ExceptionList = (struct _EXCEPTION_REGISTRATION_RECORD *)(uintptr_t)0xFFFFFFFFU;
              win_tib->StackBase     = (PVOID)(uintptr_t)((cpu.tib->tib_pstacklimit + 0xFFFU) & ~0xFFFU);
               win_tib->StackLimit    = (PVOID)(uintptr_t)(cpu.tib->tib_pstack & ~0xFFFU);
               }os2_set_current_cpu386(&cpu);
             cpu386_enter_native(&cpu);os2_set_current_cpu386(NULL);
             os2_tib_destroy(cpu.tib);
             RtlExitUserThread(0);
            }


        static inline HANDLE os2_create_thread_386(const OS2_THREAD_START_CTX *ctx, DWORD *out_tid) {
            if (!ctx) return NULL;
            OS2_THREAD_START_CTX *heap_ctx = (OS2_THREAD_START_CTX *)malloc(sizeof(OS2_THREAD_START_CTX));
            if (!heap_ctx) return NULL;
            *heap_ctx = *ctx;
            HANDLE hThread = NULL;
            CLIENT_ID cid = {0};
            NTSTATUS status = RtlCreateUserThread(
                GetCurrentProcess(),
                                                  NULL,
                                                  FALSE,
                                                  0,
                                                  0,
                                                  0,
                                                  os2_386_thread_proc,
                                                  heap_ctx,
                                                  &hThread,
                                                  &cid
            );
            if (status != STATUS_SUCCESS || !hThread) {
                free(heap_ctx);
                return NULL;
            }
            if (out_tid) {
                *out_tid = (DWORD)(uintptr_t)cid.UniqueThread;
            }
            return hThread;
        }
#endif /* WINEOS2_386CPU_H */
