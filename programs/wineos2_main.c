/*
 *  wineos2_main.c - Executive NE/LX Loader Engine for Wine-OS/2 (Win32 Target)
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"
#include "wineos2_env.h"
#include "wineos2_nativedll.h"

/* ENFORCED FIX: Centralized global memory allocation instance for the shared virtual LDT and IDT */
OS2_LDT_ENTRY virtual_ldt[LDT_MAX_ENTRIES];
OS2_IDT_ENTRY virtual_idt[IDT_MAX_ENTRIES];
OS2_SYSCALL32_ENTRY virtual_syscall32[SYSCALL32_MAX_ENTRIES];

/* =========================================================================
 * 32-BIT LX DYNAMIC SYSCALL TABLE MANAGEMENT (Symmetric to 16-bit LDT)
 * ========================================================================= */

extern const void* wineos2_find_ne_resource(uint16_t type, uint16_t id, uint32_t *out_size);
extern void wineos2_free_ne_resources(void);

__declspec(dllexport) void* CDECL wineos2_get_syscall32_ptr(void) {
    return (void*)virtual_syscall32;
}

static DWORD g_tls_cpu386_index = TLS_OUT_OF_INDEXES;

__declspec(dllexport) CPU386_STATE* CDECL wineos2_get_current_cpu386(void) {
    if (g_tls_cpu386_index == TLS_OUT_OF_INDEXES) return NULL;
    return (CPU386_STATE*)TlsGetValue(g_tls_cpu386_index);
}

static uint32_t (CDECL *g_pfn_guest_trampoline)(void *guest_fn, const uint32_t *args, int argc) = NULL;

static void wineos2_init_guest_trampoline(void) {
    if (g_pfn_guest_trampoline) return;
    /*
     * uint32_t trampoline(void *guest_fn, const uint32_t *args, int argc)
     *   [ebp+8]  = guest_fn
     *   [ebp+12] = args
     *   [ebp+16] = argc
     */
        static const uint8_t stub[] = {
        0x55,                         /* push ebp */
        0x89, 0xE5,                   /* mov ebp, esp */
        0x53,                         /* push ebx */
        0x56,                         /* push esi */
        0x57,                         /* push edi */
        0x8C, 0xE0,                   /* mov ax, fs */
        0x50,                         /* push eax (salva FS nativo) */
        0x89, 0xE7,                   /* mov edi, esp (SALVA ESP EXATO ANTES DOS ARGS!) */
        0x8B, 0x4D, 0x10,             /* mov ecx, [ebp+16] (argc) */
        0x8B, 0x75, 0x0C,             /* mov esi, [ebp+12] (args) */
        0x85, 0xC9,                   /* test ecx, ecx */
        0x7E, 0x0B,                   /* jle .call_fn */
        /* .push_loop: */
        0x8B, 0x44, 0x8E, 0xFC,       /* mov eax, [esi + ecx*4 - 4] */
        0x50,                         /* push eax */
        0x49,                         /* dec ecx */
        0x75, 0xF8,                   /* jnz .push_loop */
        /* .call_fn: */
        0x31, 0xC0,                   /* xor eax, eax */
        0x8E, 0xE0,                   /* mov fs, ax (FS=0 -> VEH interceta OS2_TIB) */
        0xFF, 0x55, 0x08,             /* call dword ptr [ebp+8] (guest_fn) */
        0x89, 0xFC,                   /* mov esp, edi (RESTAURA ESP EXATO: imune a RET vs RET N!) */
        0x5B,                         /* pop ebx (recupera FS nativo) */
        0x8E, 0xE3,                   /* mov fs, bx */
        0x5F,                         /* pop edi */
        0x5E,                         /* pop esi */
        0x5B,                         /* pop ebx */
        0x5D,                         /* pop ebp */
        0xC3                          /* ret */
    };


    void *mem = VirtualAlloc(NULL, sizeof(stub), MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (mem) {
        memcpy(mem, stub, sizeof(stub));
        g_pfn_guest_trampoline = (uint32_t (CDECL *)(void *, const uint32_t *, int))mem;
    }
}

__declspec(dllexport) uint32_t CDECL wineos2_call_guest_args(void *guest_fn, int argc, const uint32_t *args) {
    if (!guest_fn) return 0;
    wineos2_ensure_veh();
    wineos2_init_guest_trampoline();
    if (!g_pfn_guest_trampoline) return 0;

    bool created_temp = false;
    CPU386_STATE temp_cpu;
    CPU386_STATE *prev_cpu = wineos2_get_current_cpu386();
    CPU386_STATE *cpu = prev_cpu;

    if (!cpu) {
        NT_TIB *win_tib = (NT_TIB *)NtCurrentTeb();
        uint32_t sp_now = (uint32_t)(uintptr_t)&temp_cpu;
        uint32_t sp_limit = (win_tib && win_tib->StackLimit)
            ? (uint32_t)(uintptr_t)win_tib->StackLimit
            : (sp_now > 0x10000 ? sp_now - 0x10000 : 0x1000);
        memset(&temp_cpu, 0, sizeof(temp_cpu));
        temp_cpu.tib     = os2_tib_create((TID)GetCurrentThreadId(), sp_now, sp_limit);
        temp_cpu.fs_base = (uint32_t)(uintptr_t)temp_cpu.tib;
        temp_cpu.running = true;
        wineos2_set_current_cpu386(&temp_cpu);
        cpu = &temp_cpu;
        created_temp = true;
    }

    /* Capture native FS on this thread if VEH required to restaure it */
    if (cpu->host_fs == 0) {
        uint16_t native_fs = 0;
        /* Read current FS safely before VEH make it zero */
        CONTEXT c = { 0 };
        c.ContextFlags = CONTEXT_SEGMENTS;
        if (GetThreadContext(GetCurrentThread(), &c) && c.SegFs != 0) {
            native_fs = (uint16_t)c.SegFs;
        } else {
            native_fs = 0x0063; /* Standard Wine WoW64 fallback */
        }
        cpu->host_fs = native_fs;
    }

    uint32_t ret = g_pfn_guest_trampoline(guest_fn, args, argc);

    if (created_temp) {
        if (temp_cpu.tib) os2_tib_destroy(temp_cpu.tib);
        wineos2_set_current_cpu386(prev_cpu);
    }
    return ret;
}



static PVOID g_os2_veh_handle = NULL;

__declspec(dllexport) void CDECL wineos2_ensure_veh(void) {
    if (!g_os2_veh_handle) {
        g_os2_veh_handle = RtlAddVectoredExceptionHandler(1, os2_386_vectored_handler);
    }
}

__declspec(dllexport) void CDECL wineos2_set_current_cpu386(CPU386_STATE *cpu) {
    if (g_tls_cpu386_index == TLS_OUT_OF_INDEXES) {
        g_tls_cpu386_index = TlsAlloc();
    }
    if (g_tls_cpu386_index != TLS_OUT_OF_INDEXES) {
        TlsSetValue(g_tls_cpu386_index, cpu);
    }
}

__declspec(dllexport) uint32_t CDECL wineos2_register_syscall32(
    const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr)
{
    for (uint32_t i = 1; i < SYSCALL32_MAX_ENTRIES; i++) {
        if (!virtual_syscall32[i].present) {
            virtual_syscall32[i].present    = true;
            virtual_syscall32[i].ordinal    = ordinal;
            virtual_syscall32[i].wine_thunk = (PFN_OS2_THUNK32)(uintptr_t)thunk_ptr;

            if (mod_name) {
                lstrcpynA(virtual_syscall32[i].mod_name, mod_name, sizeof(virtual_syscall32[i].mod_name));
                for (int j = 0; virtual_syscall32[i].mod_name[j]; j++) {
                    virtual_syscall32[i].mod_name[j] = (char)toupper((unsigned char)virtual_syscall32[i].mod_name[j]);
                }
            } else {
                lstrcpynA(virtual_syscall32[i].mod_name, "DOSCALLS", sizeof(virtual_syscall32[i].mod_name));
            }

            if (func_name) {
                lstrcpynA(virtual_syscall32[i].func_name, func_name, sizeof(virtual_syscall32[i].func_name));
                for (int j = 0; virtual_syscall32[i].func_name[j]; j++) {
                    virtual_syscall32[i].func_name[j] = (char)toupper((unsigned char)virtual_syscall32[i].func_name[j]);
                }
            } else {
                virtual_syscall32[i].func_name[0] = '\0';
            }

            return OS2_MAKE_TRAMPOLINE(i);
        }
    }
    return 0;
}


static uint32_t CDECL unimplemented_os2_api32_stub(uint32_t* stack_args) {
    printf("[OS/2 32-bit STUB] Unimplemented API called! Returning 0.\n");
    return 0; /* NO_ERROR */
}

uint32_t wineos2_get_syscall32_trampoline(const char* mod_name, uint32_t ordinal) {
    char upper_mod[MAX_PATH];
    if (!mod_name) return 0;

    lstrcpynA(upper_mod, mod_name, sizeof(upper_mod));
    for (int j = 0; upper_mod[j]; j++) {
        upper_mod[j] = (char)toupper((unsigned char)upper_mod[j]);
    }

    for (uint32_t i = 1; i < SYSCALL32_MAX_ENTRIES; i++) {
        if (virtual_syscall32[i].present && virtual_syscall32[i].ordinal == ordinal) {
            if (strncmp(virtual_syscall32[i].mod_name, upper_mod, sizeof(virtual_syscall32[i].mod_name)) == 0) {
                return OS2_MAKE_TRAMPOLINE(i);
            }
        }
    }
    printf("[LX Auto-Stub] Registering missing syscall: %s.DLL Ordinal #%u\n", upper_mod, ordinal);
    return wineos2_register_syscall32(upper_mod, ordinal, "AUTO_STUB", (void*)unimplemented_os2_api32_stub);
}

uint32_t wineos2_get_syscall32_trampoline_by_name(const char* mod_name, const char* func_name) {
    char upper_mod[MAX_PATH];
    char upper_func[64];
    if (!mod_name || !func_name) return 0;

    lstrcpynA(upper_mod, mod_name, sizeof(upper_mod));
    for (int j = 0; upper_mod[j]; j++) {
        upper_mod[j] = (char)toupper((unsigned char)upper_mod[j]);
    }

    lstrcpynA(upper_func, func_name, sizeof(upper_func));
    for (int j = 0; upper_func[j]; j++) {
        upper_func[j] = (char)toupper((unsigned char)upper_func[j]);
    }

    for (uint32_t i = 1; i < SYSCALL32_MAX_ENTRIES; i++) {
        if (virtual_syscall32[i].present) {
            if (strncmp(virtual_syscall32[i].mod_name, upper_mod, sizeof(virtual_syscall32[i].mod_name)) == 0 &&
                strncmp(virtual_syscall32[i].func_name, upper_func, sizeof(virtual_syscall32[i].func_name)) == 0) {
                return OS2_MAKE_TRAMPOLINE(i);
                }
        }
    }
    return 0;
}

__declspec(dllexport) uint32_t CDECL wineos2_dyn_load_module(const char* mod_name, uint32_t* out_hmod) {
    if (!mod_name || !out_hmod) return 87; /* ERROR_INVALID_PARAMETER */

        /* 1. Tenta carregar como DLL nativa OS/2 (LX/NE) ou subsistema Wine via LIBPATH */
        HMODULE hWinMod = wineos2_load_os2_module(mod_name, 0);

    OS2_NATIVE_MODULE* nat = wineos2_native_find_module(mod_name);
    if (nat) {
        *out_hmod = nat->hmod;
        return 0; /* NO_ERROR */
    }
    if (hWinMod) {
        *out_hmod = (uint32_t)(uintptr_t)hWinMod;
        return 0; /* NO_ERROR */
    }
    return 2; /* ERROR_FILE_NOT_FOUND */
}

__declspec(dllexport) uint32_t CDECL wineos2_dyn_query_proc_addr(
    uint32_t hmod, uint32_t ordinal, const char* proc_name, uint32_t* out_addr)
{
    if (!out_addr) return 87;

    /* 1. Search on native OS/2 loaded (hmod >= 0x80000000) */
    OS2_NATIVE_MODULE* mod = wineos2_native_find_by_hmod(hmod);
    if (mod) {
        uint32_t addr = (proc_name && proc_name[0] != '\0')
        ? wineos2_native_get_export_by_name(mod->mod_name, proc_name)
        : wineos2_native_get_export_by_ordinal(mod->mod_name, ordinal);
        if (addr != 0) {
            *out_addr = addr;
            return 0;
        }
        return 127; /* ERROR_PROC_NOT_FOUND */
    }

    /* 2. Search on 32-bit DLLs trampolines of Wine Subsystem (DOSCALLS, etc.) */
    char mod_base[MAX_PATH] = {0};
    if (GetModuleFileNameA((HMODULE)(uintptr_t)hmod, mod_base, sizeof(mod_base)) > 0) {
        char* fname = strrchr(mod_base, '\\');
        fname = fname ? (fname + 1) : mod_base;
        char* dot = strchr(fname, '.');
        if (dot) *dot = '\0';

        uint32_t tramp = (proc_name && proc_name[0] != '\0')
        ? wineos2_get_syscall32_trampoline_by_name(fname, proc_name)
        : wineos2_get_syscall32_trampoline(fname, ordinal);
        if (tramp != 0) {
            *out_addr = tramp;
            return 0;
        }
    }
    return 127; /* ERROR_PROC_NOT_FOUND */
}



/* Forward declarations for the loader components */
int lx_process_object_pages(FILE* file, uint32_t ne_base, void* hdr, void* obj, void* addr);
int lx_process_ne_segments(FILE* file, uint32_t ne_base, void* ne_header_ptr);
int wineos2_resolve_lx_fixups(FILE* file, uint32_t ne_base, void* lx_hdr, void* objects, void* allocated_objects);
void wineos2_initialize_lx_stack(void* stack_ptr, uint32_t stack_size, CONTEXT* thread_ctx);
DWORD lx_flags_to_win32_protect(uint32_t lx_flags);

#pragma pack(push, 1)

typedef struct {
    uint8_t magic[2];      // 'MZ' (0x5A4D)
    uint8_t  e_reserved[58];
    uint32_t e_lfanew;     // Absolute offset for NE head
} DOS_Header;

/* OS/2 1.x / Win16 NE Header Structure */
typedef struct {
    uint8_t  magic[2];
    uint8_t  linker_ver;
    uint8_t  linker_rev;
    uint16_t entry_table_offset;
    uint16_t entry_table_length;
    uint32_t crc;
    uint16_t program_flags;
    uint16_t auto_data_seg;
    uint16_t heap_size;
    uint16_t stack_size;
    uint16_t initial_ip;
    uint16_t initial_cs_seg;
    uint16_t initial_sp;
    uint16_t initial_ss_seg;
    uint16_t seg_count;
    uint16_t mod_count;
    uint16_t nonres_size;
    uint16_t seg_table;
    uint16_t res_table;
    uint16_t resid_name;
    uint16_t mod_ref_table;
    uint16_t import_name;
    uint32_t nonres_table;
    uint16_t movable_entry;
    uint16_t logical_sector;
    uint16_t resource_count;
    uint8_t  target_os;
    uint8_t  os2_flags;
    uint16_t fast_load_off;
    uint16_t fast_load_len;
    uint16_t reserved;
    uint16_t expected_win_ver;
} NE_HEADER;

/* OS/2 2.x+ LX (Linear Executable) Header Structure */
typedef struct {
    uint8_t  magic[2];               /* 0x00: 'LX' */
    uint8_t  border;                 /* 0x02 */
    uint8_t  worder;                 /* 0x03 */
    uint32_t level;                  /* 0x04 */
    uint16_t cpu_type;               /* 0x08 */
    uint16_t os_type;                /* 0x0A */
    uint32_t version;                /* 0x0C */
    uint32_t flags;                  /* 0x10 */
    uint32_t num_pages;              /* 0x14 */
    uint32_t eip_obj;                /* 0x18 */
    uint32_t eip;                    /* 0x1C */
    uint32_t esp_obj;                /* 0x20 */
    uint32_t esp;                    /* 0x24 */
    uint32_t page_size;              /* 0x28 */
    uint32_t pages_shift;            /* 0x2C */
    uint32_t fixup_sec_size;         /* 0x30 */
    uint32_t fixup_sec_chk;          /* 0x34 */
    uint32_t loader_sec_size;        /* 0x38 */
    uint32_t loader_sec_chk;         /* 0x3C */
    uint32_t obj_tbl_offset;         /* 0x40 */
    uint32_t num_objects;            /* 0x44 */
    uint32_t obj_map_offset;         /* 0x48 */
    uint32_t itermap_offset;         /* 0x4C */
    uint32_t rsrc_tbl_offset;        /* 0x50 */
    uint32_t num_rsrcs;              /* 0x54 */
    uint32_t resid_name_tbl_offset;  /* 0x58 */
    uint32_t entry_tbl_offset;       /* 0x5C */
    uint32_t mod_dir_offset;         /* 0x60 */
    uint32_t num_mod_dirs;           /* 0x64 */
    uint32_t fixup_page_tbl_offset;  /* 0x68 */
    uint32_t fixup_rec_tbl_offset;   /* 0x6C */
    uint32_t imp_mod_tbl_offset;     /* 0x70 */
    uint32_t num_imp_mods;           /* 0x74 */
    uint32_t imp_proc_tbl_offset;    /* 0x78 */
    uint32_t per_page_chk_offset;    /* 0x7C */
    uint32_t data_pages_offset;      /* 0x80 */
    uint32_t num_preload_pages;      /* 0x84 */
    uint32_t nonres_name_tbl_offset; /* 0x88 */
    uint32_t nonres_name_tbl_len;    /* 0x8C */
    uint32_t nonres_name_tbl_chk;    /* 0x90 */
    uint32_t auto_ds_obj;            /* 0x94 */
    uint32_t debug_info_offset;      /* 0x98 */
    uint32_t debug_info_len;         /* 0x9C */
    uint32_t num_inst_preload;       /* 0xA0 */
    uint32_t num_inst_demand;        /* 0xA4 */
    uint32_t heap_size;              /* 0xA8 */
    uint32_t stack_size;             /* 0xAC */
    uint8_t  reserved[20];           /* 0xB0..0xC3 */
} LX_HEADER;



typedef struct {
    uint32_t size;
    uint32_t base_addr;
    uint32_t flags;
    uint32_t page_tbl_idx;
    uint32_t num_pages;
    uint32_t reserved;
} LX_OBJECT;

#define MAX_LX_OBJECTS 64
typedef struct {
    void* host_address;
    uint32_t base_addr;
    uint32_t size;
} LX_ALLOCATED_OBJECT;

typedef struct {
    uint8_t  source_type;
    uint8_t  target_flags;
    uint16_t source_offset;

    union {
        struct {
            uint16_t module_index;
            uint16_t ordinal;
        } imported_ordinal;
    } target;
} NE_RELOCATION_ENTRY;

typedef struct {
    uint16_t type;   /* RT_DIALOG = 4 at OS/2 PM */
    uint16_t name;   /* Resource numerical ID  */
    uint32_t cb;     /* Total size in bytes */
    uint16_t obj;    /* LX object index (1-based) */
    uint32_t offset; /* Offset inside the object */
} LX_RSRC_ENTRY;

#pragma pack(pop)

static LX_RSRC_ENTRY       *g_main_rsrcs       = NULL;
static uint32_t             g_main_num_rsrcs   = 0;
static LX_ALLOCATED_OBJECT  g_main_objects[MAX_LX_OBJECTS];
static uint32_t             g_main_num_objects = 0;

void wineos2_initialize_lx_stack(void* stack_ptr, uint32_t stack_size, CONTEXT* thread_ctx) {
    fprintf(stderr, "[FIXME] wineos2_initialize_lx_stack not functional.\n");
}

int wineos2_execute_lx_process_win32(FILE* file, uint32_t ne_lfanew, uint32_t active_pib_address) {
    LX_HEADER lx_hdr;
    LX_OBJECT lx_objects[MAX_LX_OBJECTS];
    LX_ALLOCATED_OBJECT allocated_objects[MAX_LX_OBJECTS];
    uint32_t target_entry_eip = 0;
    uint32_t absolute_obj_table;
    uint32_t i;

    if (!file) return 0;
    memset(allocated_objects, 0, sizeof(allocated_objects));

    if (fseek(file, ne_lfanew, SEEK_SET) != 0) return 0;
    if (fread(&lx_hdr, sizeof(LX_HEADER), 1, file) != 1) return 0;

    printf("[LX Header] Size=%zu | Objects=%u | Pages=%u | ImpMods=%u | ImpModOff=0x%X | ResTab=0x%X | NonResTab=0x%X\n",
           sizeof(LX_HEADER), lx_hdr.num_objects, lx_hdr.num_pages, lx_hdr.num_imp_mods,
           lx_hdr.imp_mod_tbl_offset, lx_hdr.resid_name_tbl_offset, lx_hdr.nonres_name_tbl_offset);

    printf("[Loader] Parsing LX (Linear Executable) 32-bit OS/2 structure...\n");
    absolute_obj_table = ne_lfanew + lx_hdr.obj_tbl_offset;

    for (i = 0; i < lx_hdr.num_objects && i < MAX_LX_OBJECTS; i++) {
        void* allocated_address;

        fseek(file, absolute_obj_table + (i * sizeof(LX_OBJECT)), SEEK_SET);
        if (fread(&lx_objects[i], sizeof(LX_OBJECT), 1, file) != 1) break;
        if (lx_objects[i].size == 0) continue;

        SIZE_T page_sz = lx_hdr.page_size ? lx_hdr.page_size : 4096;
        SIZE_T pages_bytes = (SIZE_T)lx_objects[i].num_pages * page_sz;
        SIZE_T alloc_sz = (lx_objects[i].size > pages_bytes) ? lx_objects[i].size : pages_bytes;

        allocated_address = VirtualAlloc((LPVOID)(uintptr_t)lx_objects[i].base_addr,
                                         alloc_sz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!allocated_address) {
            allocated_address = VirtualAlloc(NULL, alloc_sz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        }

        if (!allocated_address) {
            printf("[LX Error] Critical memory allocation mapping failed at 0x%08X\n", lx_objects[i].base_addr);
            return 0;
        }

        allocated_objects[i].host_address = allocated_address;
        allocated_objects[i].base_addr    = lx_objects[i].base_addr;
        allocated_objects[i].size         = lx_objects[i].size;

    }

    /* Process pages and single objects once */
    if (!lx_process_object_pages(file, ne_lfanew, (void*)&lx_hdr, lx_objects, allocated_objects)) {
        printf("[LX Error] Failed to map LX object pages.\n");
        return 0;
    }
    if (!wineos2_resolve_lx_fixups(file, ne_lfanew, (void*)&lx_hdr, lx_objects, allocated_objects)) {
        printf("[LX Error] Failed to resolve LX fixups.\n");
        return 0;
    }

    for (i = 0; i < lx_hdr.num_objects && i < MAX_LX_OBJECTS; i++) {
        if (allocated_objects[i].host_address && lx_objects[i].num_pages > 0) {
            DWORD old_prot = 0;
            DWORD final_prot = lx_flags_to_win32_protect(lx_objects[i].flags);
            SIZE_T pages_bytes = (SIZE_T)lx_objects[i].num_pages * (lx_hdr.page_size ? lx_hdr.page_size : 4096);
            SIZE_T region_sz = (lx_objects[i].size > pages_bytes) ? lx_objects[i].size : pages_bytes;
            VirtualProtect(allocated_objects[i].host_address, region_sz, final_prot, &old_prot);
        }
    }

    /* Evaluate initial EIP and ESP from loaded objects */
    uint32_t initial_stack_top = 0;
    uint32_t stack_sz = (lx_hdr.stack_size > 0) ? lx_hdr.stack_size : 0x10000;

    if (lx_hdr.eip_obj > 0 && lx_hdr.eip_obj <= lx_hdr.num_objects) {
        target_entry_eip = (uint32_t)(uintptr_t)allocated_objects[lx_hdr.eip_obj - 1].host_address + lx_hdr.eip;
    }
    if (lx_hdr.esp_obj > 0 && lx_hdr.esp_obj <= lx_hdr.num_objects) {
        initial_stack_top = (uint32_t)(uintptr_t)allocated_objects[lx_hdr.esp_obj - 1].host_address + lx_hdr.esp;
    } else {
        PVOID stk_mem = NULL;
        SIZE_T stk_region = stack_sz;
        NtAllocateVirtualMemory(GetCurrentProcess(), &stk_mem, 0, &stk_region, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        initial_stack_top = (uint32_t)(uintptr_t)stk_mem + (uint32_t)stk_region;
    }

    OS2_THREAD_START_CTX main_ctx;
    memset(&main_ctx, 0, sizeof(main_ctx));
    main_ctx.entry_eip      = target_entry_eip;
    main_ctx.stack_top      = initial_stack_top;
    main_ctx.stack_size     = stack_sz;
    main_ctx.tid            = 1; /* Main thread is always TID 1 */
    main_ctx.is_main_thread = true;
    main_ctx.pib            = (POS2_PIB)(uintptr_t)active_pib_address;

    printf("\n[LX Loader] Launching 386 Engine -> EIP: 0x%08X | ESP: 0x%08X | PIB: 0x%08X\n",
           main_ctx.entry_eip, main_ctx.stack_top, active_pib_address);
    fflush(stdout);

    DWORD host_tid = 0;
    HANDLE hMainThread = os2_create_thread_386(&main_ctx, &host_tid);
    if (!hMainThread) {
        printf("[LX Error] Failed to create main 386 execution thread.\n");
        return 0;
    }

    /* 1. Storw the global set of resources to be used */
    memcpy(g_main_objects, allocated_objects, sizeof(allocated_objects));
    g_main_num_objects = lx_hdr.num_objects;

    /* 2. Load the Resource Table from LX binary */
    if (lx_hdr.num_rsrcs > 0 && lx_hdr.rsrc_tbl_offset > 0) {
        g_main_rsrcs = (LX_RSRC_ENTRY *)malloc(lx_hdr.num_rsrcs * sizeof(LX_RSRC_ENTRY));
        if (g_main_rsrcs) {
            fseek(file, ne_lfanew + lx_hdr.rsrc_tbl_offset, SEEK_SET);
            if (fread(g_main_rsrcs, sizeof(LX_RSRC_ENTRY), lx_hdr.num_rsrcs, file) == lx_hdr.num_rsrcs) {
                g_main_num_rsrcs = lx_hdr.num_rsrcs;
                printf("[LX Loader] Loaded %u LX resource entries.\n", g_main_num_rsrcs);
            } else {
                free(g_main_rsrcs);
                g_main_rsrcs = NULL;
                g_main_num_rsrcs = 0;
            }
        }
    }

    NtWaitForSingleObject(hMainThread, FALSE, NULL);
    NtClose(hMainThread);
    return 1;

}

/* Global variables to Doscalls reads global environment variables (ex: Dos16GetEnv #127) */
static uint16_t g_ne_env_selector   = 0;
static uint16_t g_ne_cmdline_offset = 0;

/* Export to DOSCALLS to run the global environment variable */
__declspec(dllexport) void CDECL wineos2_get_ne_env_info(uint16_t* out_sel, uint16_t* out_cmd_off) {
    if (out_sel)     *out_sel     = g_ne_env_selector;
    if (out_cmd_off) *out_cmd_off = g_ne_cmdline_offset;
}

/* Pass the command line arguments to a 16-bit program prior to run */
uint16_t wineos2_setup_ne_env_selector(POS2_PIB pib, uint16_t* out_cmd_offset) {
    /* Allocate a 64KB block to contain [Environment\0\0][ProgName\0Args\0\0] */
    uint8_t* seg_mem = (uint8_t*)VirtualAlloc(NULL, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!seg_mem || !pib) return 0;
    memset(seg_mem, 0, 0x10000);

    /* 1. Copy Environment (ending in \0\0) to offset 0x0000 */
    size_t env_len = 0;
    const char* env_src = (const char*)pib->pib_pchenv;
    while (env_src && env_src[env_len] != '\0') {
        env_len += strlen(env_src + env_len) + 1;
    }
    if (env_len > 0 && env_len < 0x8000) {
        memcpy(seg_mem, env_src, env_len + 2); /* inclui \0\0 */
    }
    uint16_t cmd_off = (uint16_t)(env_len + 2);

    /* 2. Copy command line right after environment */
    const char* cmd_src = (const char*)pib->pib_pchcmd;
    if (cmd_src) {
        size_t prog_len = strlen(cmd_src) + 1;
        size_t args_len = strlen(cmd_src + prog_len) + 1;
        if (cmd_off + prog_len + args_len + 1 < 0xFFFF) {
            memcpy(seg_mem + cmd_off, cmd_src, prog_len + args_len + 1);
        }
    }

    /* 3. Register on LDT 50 (Selector = (50 << 3) | 3 = 0x0193) */
    uint16_t ldt_idx = 50;
    virtual_ldt[ldt_idx].base       = (uint32_t)(uintptr_t)seg_mem;
    virtual_ldt[ldt_idx].limit      = 0xFFFF;
    virtual_ldt[ldt_idx].present    = 1;
    virtual_ldt[ldt_idx].read_write = 1;
    virtual_ldt[ldt_idx].type       = LDT_TYPE_SEGMENT;

    if (out_cmd_offset) *out_cmd_offset = cmd_off;
    return (ldt_idx << 3) | 3; /* Return 0x0193 */
}

int wineos2_execute_ne_process(FILE* file, uint32_t ne_lfanew, uint32_t active_pib_address) {
    NE_HEADER ne_hdr;
    CPU286_Context cpu_context;
    uint16_t auto_data_selector;
    uint16_t initial_cx;

    fseek(file, ne_lfanew, SEEK_SET);
    if (fread(&ne_hdr, sizeof(NE_HEADER), 1, file) != 1) return 0;

    printf("[Loader] Parsing NE (New Executable) 16-bit OS/2 structure...\n");

    if (ne_hdr.target_os != 1) {
        printf("[NE Error] Unsupported target OS mode inside NE header: %d\n", ne_hdr.target_os);
        return 0;
    }

    if (!lx_process_ne_segments(file, ne_lfanew, &ne_hdr)) {
        printf("[NE Error] Critical segment table expansion mapping pipeline failed.\n");
        return 0;
    }

    memset(&cpu_context, 0, sizeof(CPU286_Context));

    cpu_context.cs = (ne_hdr.initial_cs_seg << 3) | 3;
    cpu_context.ip = ne_hdr.initial_ip;

    /* 1. Determinar o seletor do DGROUP (auto_data_seg) e o seu tamanho inicial (min_alloc) */
    initial_cx = ne_hdr.heap_size;
    if (ne_hdr.auto_data_seg > 0 && ne_hdr.auto_data_seg <= ne_hdr.seg_count) {
        auto_data_selector = (ne_hdr.auto_data_seg << 3) | 3;

        uint16_t seg_raw[4]; /* [0]=sector_offset, [1]=length, [2]=flags, [3]=min_alloc */
        fseek(file, ne_lfanew + ne_hdr.seg_table + ((ne_hdr.auto_data_seg - 1) * 8), SEEK_SET);
        if (fread(seg_raw, sizeof(uint16_t), 4, file) == 4) {
            /* Em NE 16-bit, CX no entry point recebe o tamanho inicial do DGROUP (dados + BSS) */
            initial_cx = (seg_raw[3] != 0) ? seg_raw[3] : seg_raw[1];
        }
    } else {
        /* Fallback estrutural se o programa for Single-Segment */
        auto_data_selector = cpu_context.cs;
    }

    /* 2. Configurar SS (Stack Segment) */
    if (ne_hdr.initial_ss_seg == 0) {
        cpu_context.ss = auto_data_selector;
    } else {
        uint16_t ss_idx = ne_hdr.initial_ss_seg;
        /* Se o linker definiu um segmento de pilha/BSS separado sem entrada na Segment Table */
        if (ss_idx > ne_hdr.seg_count && ss_idx < LDT_MAX_ENTRIES && !virtual_ldt[ss_idx].present) {
            void* stack_mem = VirtualAlloc(NULL, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!stack_mem) {
                printf("[NE Error] Failed to allocate virtual stack segment #%u\n", ss_idx);
                return 0;
            }
            memset(stack_mem, 0, 0x10000);
            virtual_ldt[ss_idx].base       = (uint32_t)(uintptr_t)stack_mem;
            virtual_ldt[ss_idx].limit      = 0xFFFF;
            virtual_ldt[ss_idx].present    = 1;
            virtual_ldt[ss_idx].read_write = 1;
            virtual_ldt[ss_idx].type       = LDT_TYPE_SEGMENT;
            printf("[NE Loader] Allocated BSS/Stack Segment #%u at: %p | Selector: 0x%04X\n",
                   ss_idx, stack_mem, (ss_idx << 3) | 3);
        }
        cpu_context.ss = (ss_idx << 3) | 3;
    }

    /* 3. Configurar SP respeitando o layout [DGROUP (dados+BSS) | Stack | Near Heap] do OS/2 1.x */
    if (ne_hdr.initial_sp == 0) {
        if (cpu_context.ss == auto_data_selector && initial_cx > 0) {
            uint32_t calc_sp = (uint32_t)initial_cx + (uint32_t)ne_hdr.stack_size;
            cpu_context.sp = (calc_sp <= 0xFFFE) ? (uint16_t)calc_sp : 0xFFFE;
        } else {
            cpu_context.sp = 0xFFFE;
        }
    } else {
        cpu_context.sp = ne_hdr.initial_sp;
    }    

    /* 4. Configurar Ambiente, Linha de Comandos e Registos de Arranque OS/2 1.x */
    POS2_PIB pib = (POS2_PIB)(uintptr_t)active_pib_address;
    g_ne_env_selector = wineos2_setup_ne_env_selector(pib, &g_ne_cmdline_offset);
    cpu_context.ax    = g_ne_env_selector;
    cpu_context.ds    = auto_data_selector;
    cpu_context.es    = auto_data_selector;
    cpu_context.bx    = g_ne_cmdline_offset;
    cpu_context.cx    = initial_cx;
    cpu_context.flags = 0x0202;
    if (g_os2_config_sys.iopl) {
        cpu_context.flags |= (3 << 12); /* IOPL = 3 (0x3202) */
    }

    printf("[NE Loader] Env Selector: 0x%04X | CmdLine Offset: 0x%04X | DGROUP/Heap CX: 0x%04X\n",
           g_ne_env_selector, g_ne_cmdline_offset, initial_cx);
    printf("[NE Loader] Reconstructed environment -> CS:IP = 0x%04X:0x%04X | DS: 0x%04X | SS:SP = 0x%04X:0x%04X\n",
           cpu_context.cs, cpu_context.ip, cpu_context.ds, cpu_context.ss, cpu_context.sp);

    printf("\n--- LDT CHECKUP (Searching active callgates) ---\n");
    int callgates_found = 0;
    for (int idx = 0; idx < LDT_MAX_ENTRIES; idx++) {
        if (virtual_ldt[idx].present && virtual_ldt[idx].type == LDT_TYPE_CALLGATE) {
            printf("  LDT Entry [%d] -> Mod: '%s' | Ordinal: #%d | Target Thunk: %p\n",
                   idx, virtual_ldt[idx].mod_name, virtual_ldt[idx].limit, (void*)virtual_ldt[idx].wine_thunk);
            callgates_found++;
        }
    }
    if (callgates_found == 0) {
        printf("[FAIL] LDT is totally EMPTY of Callgates!\n");
    } else {
        printf("[INFO] Found %d callgates registered.\n", callgates_found);
    }
    printf("----------------------------------------------------------------\n\n");
    fflush(stdout);

    printf("--- EMBEDDED INTERPRETER SYSTEM TRACE END: LAUNCHING 286 EMULATOR ---\n\n");
    fflush(stdout);

    while (1) {
        cpu286_execute_opcode(&cpu_context);
    }
    return 1;
}

__declspec(dllexport) void* CDECL wineos2_get_ldt_ptr(void) {
    return (void*)virtual_ldt;
}

__declspec(dllexport) const void* CDECL wineos2_find_lx_resource(
    uint16_t type, uint16_t id, uint32_t *out_size)
{
    for (uint32_t i = 0; i < g_main_num_rsrcs; i++) {
        LX_RSRC_ENTRY *r = &g_main_rsrcs[i];
        if (r->type == type && r->name == id && r->obj > 0 && r->obj <= g_main_num_objects) {
            uint8_t *base = (uint8_t *)g_main_objects[r->obj - 1].host_address;
            if (!base) return NULL;
            if (out_size) *out_size = r->cb;
            return base + r->offset;
        }
    }
    return wineos2_find_ne_resource(type, id, out_size);
}

__declspec(dllexport) uint16_t CDECL wineos2_register_callgate(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr) {
    uint16_t i;
    for (i = 500; i < LDT_MAX_ENTRIES; i++) {
        if (!virtual_ldt[i].present) {
            virtual_ldt[i].wine_thunk   = (void*)(uintptr_t)thunk_ptr;
            virtual_ldt[i].limit        = ordinal;
            virtual_ldt[i].param_bytes  = param_bytes;
            virtual_ldt[i].present      = 1;
            virtual_ldt[i].type         = LDT_TYPE_CALLGATE;

            if (mod_name) {
                lstrcpynA(virtual_ldt[i].mod_name, mod_name, sizeof(virtual_ldt[i].mod_name));
                for (int j = 0; virtual_ldt[i].mod_name[j]; j++) {
                    virtual_ldt[i].mod_name[j] = (char)toupper((unsigned char)virtual_ldt[i].mod_name[j]);
                }
            } else {
                lstrcpynA(virtual_ldt[i].mod_name, "DOSCALLS", sizeof(virtual_ldt[i].mod_name));
            }

            if (func_name) {
                lstrcpynA(virtual_ldt[i].func_name, func_name, sizeof(virtual_ldt[i].func_name));
                for (int j = 0; virtual_ldt[i].func_name[j]; j++) {
                    virtual_ldt[i].func_name[j] = (char)toupper((unsigned char)virtual_ldt[i].func_name[j]);
                }
            } else {
                virtual_ldt[i].func_name[0] = '\0';
            }

            return (i << 3) | 3;
        }
    }
    return 0;
}

uint16_t wineos2_get_callgate_selector_by_name(const char* mod_name, const char* func_name) {
    uint16_t i;
    char upper_mod[MAX_PATH];
    char upper_func[64];

    if (!mod_name || !func_name) return 0;

    lstrcpynA(upper_mod, mod_name, sizeof(upper_mod));
    for (int j = 0; upper_mod[j]; j++) {
        upper_mod[j] = (char)toupper((unsigned char)upper_mod[j]);
    }

    lstrcpynA(upper_func, func_name, sizeof(upper_func));
    for (int j = 0; upper_func[j]; j++) {
        upper_func[j] = (char)toupper((unsigned char)upper_func[j]);
    }

    for (i = 500; i < LDT_MAX_ENTRIES; i++) {
        if (virtual_ldt[i].present && virtual_ldt[i].type == LDT_TYPE_CALLGATE) {
            if (strncmp(virtual_ldt[i].mod_name, upper_mod, sizeof(virtual_ldt[i].mod_name)) == 0 &&
                strncmp(virtual_ldt[i].func_name, upper_func, sizeof(virtual_ldt[i].func_name)) == 0) {
                return (i << 3) | 3;
            }
        }
    }
    return 0;
}

/* Required  to handle virtual tables */
__declspec(dllexport) void* CDECL wineos2_get_idt_ptr(void) {
    return (void*)virtual_idt;
}

static uint16_t CDECL unimplemented_os2_api16_stub(CPU286_Context* ctx) {
    printf("[OS/2 16-bit STUB] Unimplemented CallGate invoked at CS:IP = %04X:%04X! Returning 0.\n", ctx->cs, ctx->ip);
    return 0; /* AX = 0 (NO_ERROR) */
}

uint16_t wineos2_get_callgate_selector(const char* mod_name, uint16_t ordinal) {
    uint16_t i;
    char upper_mod[256];

    // Check case-sensitive checking
    lstrcpynA(upper_mod, mod_name, sizeof(upper_mod));
    for (int j = 0; upper_mod[j]; j++) {
        upper_mod[j] = (char)toupper((unsigned char)upper_mod[j]);
    }

    for (i = 500; i < LDT_MAX_ENTRIES; i++) {
        if (virtual_ldt[i].present && virtual_ldt[i].type == LDT_TYPE_CALLGATE) {
            if (virtual_ldt[i].limit == ordinal) {
                // Critical fic: Compare until maximum size of mod_name
                if (strncmp(virtual_ldt[i].mod_name, upper_mod, sizeof(virtual_ldt[i].mod_name)) == 0) {
                    return (i << 3) | 3;
                }
            }
        }
    }
    printf("[NE Auto-Stub] Registering missing 16-bit syscall: %s.DLL Ordinal #%u\n", upper_mod, ordinal);
    return wineos2_register_callgate(upper_mod, ordinal, "AUTO_STUB16", 0, (void*)unimplemented_os2_api16_stub);
}



/*  clear wine cache  */
extern void wineos2_free_module_cache(void);

/*  handle Wine path program name */
static char g_target_exe_fullpath[MAX_PATH] = {0};

__declspec(dllexport) uint32_t CDECL wineos2_query_module_name(uint32_t hmod, uint32_t cbName, char *pch) {
    if (!pch || cbName == 0) return 87; /* ERROR_INVALID_PARAMETER */

        /* 1. If it is a native OS/2 DLL loaded (hmod >= 0x80000000), return their full_path */
        OS2_NATIVE_MODULE *nat = wineos2_native_find_by_hmod(hmod);
    if (nat && nat->full_path[0]) {
        lstrcpynA(pch, nat->full_path, (int)cbName);
        return 0; /* NO_ERROR */
    }

    /* 2. If main executable (pib_ulhmte = 0x10000 ou hmod == 0), return full path */
    if ((hmod == 0 || hmod == 0x00010000U) && g_target_exe_fullpath[0]) {
        lstrcpynA(pch, g_target_exe_fullpath, (int)cbName);
        return 0;
    }

    /* 3. Fallback: Win32/Wine module */
    if (GetModuleFileNameA((HMODULE)(uintptr_t)hmod, pch, cbName) > 0) {
        return 0;
    }

    return 6; /* ERROR_INVALID_HANDLE */
}


/* Main */
int main(int argc, char *argv[]) {
    IMAGE_DOS_HEADER dos_header;
    uint8_t magic_sig[2];
    FILE *file;
    uint32_t active_pib_address = 0;

    if (g_tls_cpu386_index == TLS_OUT_OF_INDEXES) {
        g_tls_cpu386_index = TlsAlloc();
    }
    wineos2_ensure_veh();

    if (argc < 2) {
        printf("Usage: wineos2.exe <target_os2_file.exe>\n");
        return 1;
    }

    GetFullPathNameA(argv[1], sizeof(g_target_exe_fullpath), g_target_exe_fullpath, NULL);

    file = fopen(argv[1], "rb");
    if (!file) {
        perror("Error opening target executable");
        return 1;
    }

    if (fread(&dos_header, sizeof(IMAGE_DOS_HEADER), 1, file) != 1 || dos_header.e_magic != 0x5A4D) {
        printf("Error: Invalid DOS stub header.\n");
        fclose(file);
        return 1;
    }
    if (fseek(file, dos_header.e_lfanew, SEEK_SET) != 0 || fread(magic_sig, 1, 2, file) != 2) {
        printf("Error: Missing extended header alignment.\n");
        fclose(file);
        return 1;
    }
    printf("==================================================\n");
    printf("  WINEOS2 EXECUTIVE UNIFIED LOADER (Win32 Target) \n");
    printf("==================================================\n");
    if (!wineos2_setup_lx_environment(&active_pib_address)) {
        printf("Error: Failed to initialize OS/2 simulation environment.\n");
        fclose(file);
        return 1;
    }

    wineos2_start_protshell_decoy();

    if (magic_sig[0] == 'N' && magic_sig[1] == 'E') {
        wineos2_execute_ne_process(file, dos_header.e_lfanew, active_pib_address);
    }
    else if ((magic_sig[0] == 'L' && magic_sig[1] == 'X') || (magic_sig[0] == 'L' && magic_sig[1] == 'E')) {
        wineos2_execute_lx_process_win32(file, dos_header.e_lfanew, active_pib_address);
    }
    else {
        printf("Error: Unknown architecture signature (%c%c).\n", magic_sig[0], magic_sig[1]);
    }
    printf("==================================================\n");
    wineos2_stop_protshell_decoy();
    wineos2_native_free_all();
    wineos2_free_module_cache();
    wineos2_free_ne_resources();
    fclose(file);
    return 0;
}
