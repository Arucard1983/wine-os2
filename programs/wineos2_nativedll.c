/*
 *  wineos2_nativedll.c - Native OS/2 (LX/NE) Subroutine DLL Loader & Export Resolver
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>

#include "wineos2_nativedll.h"
#include "os2types.h"
#include "wineos2_286cpu.h"

extern OS2_LDT_ENTRY virtual_ldt[LDT_MAX_ENTRIES];

/* Dynamic LDT slot allocator for 16-bit NE DLL segments (range 100..499, before CallGates at 500) */
static uint16_t g_next_ne_dll_ldt_idx = 100;

static uint16_t alloc_ne_dll_ldt_slot(void* linear_mem, uint32_t limit, int is_code) {
    while (g_next_ne_dll_ldt_idx < 500) {
        uint16_t idx = g_next_ne_dll_ldt_idx++;
        if (!virtual_ldt[idx].present) {
            virtual_ldt[idx].base       = (uint32_t)(uintptr_t)linear_mem;
            virtual_ldt[idx].limit      = limit;
            virtual_ldt[idx].present    = 1;
            virtual_ldt[idx].read_write = 1;
            virtual_ldt[idx].type       = LDT_TYPE_SEGMENT;
            return idx;
        }
    }
    return 0;
}

#pragma pack(push, 1)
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
} NATIVE_NE_HEADER;

typedef struct {
    uint16_t sector_offset;
    uint16_t length;
    uint16_t flags;
    uint16_t min_alloc;
} NATIVE_NE_SEG_ENTRY;

typedef struct {
    uint8_t  source_type;
    uint8_t  target_type;
    uint16_t offset;
    union {
        struct {
            uint8_t  seg_number;
            uint8_t  reserved;
            uint16_t offset;
        } internal;
        struct {
            uint16_t module_index;
            uint16_t ordinal;
        } external;
    } target;
} NATIVE_NE_RELOC;
#pragma pack(pop)


/* Forward declarations to existing LX paging/fixup functions in lx_paging.c */
static int load_native_ne_dll(FILE* file, uint32_t ne_base, OS2_NATIVE_MODULE* mod);
extern int lx_process_object_pages(FILE* file, uint32_t lx_base, void* hdr, void* objects, void* allocated_objects);
extern int wineos2_resolve_lx_fixups(FILE* file, uint32_t lx_base, void* lx_hdr, void* objects, void* allocated_objects);
extern DWORD lx_flags_to_win32_protect(uint32_t lx_flags);

/* Forward declaration to syscall32 resolver for forwarded exports */
extern uint32_t wineos2_get_syscall32_trampoline(const char* mod_name, uint32_t ordinal);

#pragma pack(push, 1)
typedef struct {
    uint8_t  magic[2];
    uint8_t  border;
    uint8_t  worder;
    uint32_t level;
    uint16_t cpu_type;
    uint16_t os_type;
    uint32_t version;
    uint32_t flags;
    uint32_t num_pages;
    uint32_t eip_obj;
    uint32_t eip;
    uint32_t esp_obj;
    uint32_t esp;
    uint32_t page_size;
    uint32_t pages_shift;
    uint32_t fixup_sec_size;
    uint32_t fixup_sec_chk;
    uint32_t loader_sec_size;
    uint32_t loader_sec_chk;
    uint32_t obj_tbl_offset;
    uint32_t num_objects;
    uint32_t obj_map_offset;
    uint32_t itermap_offset;
    uint32_t rsrc_tbl_offset;
    uint32_t num_rsrcs;
    uint32_t resid_name_tbl_offset;
    uint32_t entry_tbl_offset;
    uint32_t mod_dir_offset;
    uint32_t num_mod_dirs;
    uint32_t fixup_page_tbl_offset;
    uint32_t fixup_rec_tbl_offset;
    uint32_t imp_mod_tbl_offset;
    uint32_t num_imp_mods;
    uint32_t imp_proc_tbl_offset;
    uint32_t per_page_chk_offset;
    uint32_t data_pages_offset;
    uint32_t num_preload_pages;
    uint32_t nonres_name_tbl_offset;
    uint32_t nonres_name_tbl_len;
    uint32_t nonres_name_tbl_chk;
    uint32_t auto_ds_obj;
    uint32_t debug_info_offset;
    uint32_t debug_info_len;
    uint32_t num_inst_preload;
    uint32_t num_inst_demand;
    uint32_t heap_size;
    uint32_t stack_size;
    uint8_t  reserved[20];
} NATIVE_LX_HEADER;

typedef struct {
    uint32_t size;
    uint32_t base_addr;
    uint32_t flags;
    uint32_t page_tbl_idx;
    uint32_t num_pages;
    uint32_t reserved;
} NATIVE_LX_OBJECT;

typedef struct {
    void*    host_address;
    uint32_t base_addr;
    uint32_t size;
} NATIVE_LX_ALLOCATED_OBJECT;
#pragma pack(pop)

static OS2_NATIVE_MODULE g_native_modules[MAX_NATIVE_MODULES];
static uint32_t g_next_hmod = 0x80000001U;

static void normalize_mod_name(const char* in_name, char* out_name, size_t out_sz) {
    lstrcpynA(out_name, in_name, (int)out_sz);
    for (size_t i = 0; out_name[i]; i++) {
        out_name[i] = (char)toupper((unsigned char)out_name[i]);
    }
    char* dot = strchr(out_name, '.');
    if (dot) *dot = '\0';
}

OS2_NATIVE_MODULE* wineos2_native_find_module(const char* mod_name) {
    char clean[64];
    if (!mod_name) return NULL;
    normalize_mod_name(mod_name, clean, sizeof(clean));

    for (int i = 0; i < MAX_NATIVE_MODULES; i++) {
        if (g_native_modules[i].in_use && strcmp(g_native_modules[i].mod_name, clean) == 0) {
            return &g_native_modules[i];
        }
    }
    return NULL;
}

static OS2_NATIVE_EXPORT* find_or_add_export(OS2_NATIVE_MODULE* mod, uint32_t ordinal) {
    for (uint32_t i = 0; i < mod->export_count; i++) {
        if (mod->exports[i].ordinal == ordinal) {
            return &mod->exports[i];
        }
    }
    if (mod->export_count >= MAX_NATIVE_EXPORTS) return NULL;

    OS2_NATIVE_EXPORT* exp = &mod->exports[mod->export_count++];
    memset(exp, 0, sizeof(OS2_NATIVE_EXPORT));
    exp->ordinal = ordinal;
    return exp;
}

/*
 * Parses LX Entry Table, Resident Name Table, and Non-Resident Name Table
 * to populate mod->exports with direct linear addresses.
 */
static void lx_parse_native_exports(FILE* file, uint32_t lx_base, NATIVE_LX_HEADER* lx_hdr,
                                    NATIVE_LX_ALLOCATED_OBJECT* alloc_objs, OS2_NATIVE_MODULE* mod) {
    uint8_t len = 0;
    char name[256];
    uint16_t ordinal = 0;

    /* 1. Parse Entry Table first to establish ordinals and linear addresses */
    if (lx_hdr->entry_tbl_offset > 0) {
        fseek(file, lx_base + lx_hdr->entry_tbl_offset, SEEK_SET);
        uint32_t current_ord = 1;

        while (1) {
            uint8_t count = 0, type = 0;
            if (fread(&count, 1, 1, file) != 1 || count == 0) break;
            if (fread(&type, 1, 1, file) != 1) break;

            if (type == 0x00) {
                /* Unused entry bundle */
                current_ord += count;
            } else {
                uint16_t obj_num = 0;
                if (type != 0x04) {
                    fread(&obj_num, 2, 1, file);
                }

                for (uint8_t i = 0; i < count; i++) {
                    uint8_t flags = 0;
                    fread(&flags, 1, 1, file);

                    if (type == 0x01) {
                        /* 16-bit Entry */
                        uint16_t off16 = 0;
                        fread(&off16, 2, 1, file);
                        OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                        if (exp && obj_num > 0 && obj_num <= lx_hdr->num_objects) {
                            exp->target_addr = (uint32_t)(uintptr_t)alloc_objs[obj_num - 1].host_address + off16;
                        }
                    } else if (type == 0x02) {
                        /* 286 CallGate Entry */
                        uint16_t off16 = 0, cg = 0;
                        fread(&off16, 2, 1, file);
                        fread(&cg, 2, 1, file);
                        OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                        if (exp && obj_num > 0 && obj_num <= lx_hdr->num_objects) {
                            exp->target_addr = (uint32_t)(uintptr_t)alloc_objs[obj_num - 1].host_address + off16;
                        }
                    } else if (type == 0x03) {
                        /* 32-bit Flat Entry (Standard OS/2 2.x+ DLL export) */
                        uint32_t off32 = 0;
                        fread(&off32, 4, 1, file);
                        OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                        if (exp && obj_num > 0 && obj_num <= lx_hdr->num_objects) {
                            exp->target_addr = (uint32_t)(uintptr_t)alloc_objs[obj_num - 1].host_address + off32;
                        }
                    } else if (type == 0x04) {
                        /* Forwarder Entry */
                        uint16_t mod_ord = 0;
                        uint32_t proc_ord = 0;
                        fread(&mod_ord, 2, 1, file);
                        fread(&proc_ord, 4, 1, file);
                        OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                        if (exp) {
                            exp->is_forwarder     = 1;
                            exp->forward_mod_ord  = mod_ord;
                            exp->forward_proc_ord = proc_ord;
                        }
                    }
                    current_ord++;
                }
            }
        }
    }

    /* 2. Attach Resident Names to Ordinals */
    if (lx_hdr->resid_name_tbl_offset > 0) {
        fseek(file, lx_base + lx_hdr->resid_name_tbl_offset, SEEK_SET);
        int idx = 0;
        while (fread(&len, 1, 1, file) == 1 && len > 0) {
            fread(name, 1, len, file);
            name[len] = '\0';
            fread(&ordinal, sizeof(uint16_t), 1, file);
            if (idx > 0 && ordinal > 0) {
                OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, ordinal);
                if (exp) {
                    lstrcpynA(exp->func_name, name, sizeof(exp->func_name));
                    for (size_t k = 0; exp->func_name[k]; k++) {
                        exp->func_name[k] = (char)toupper((unsigned char)exp->func_name[k]);
                    }
                }
            }
            idx++;
        }
    }

    /* 3. Attach Non-Resident Names to Ordinals (File Absolute Offset!) */
    if (lx_hdr->nonres_name_tbl_offset > 0 && lx_hdr->nonres_name_tbl_len > 0) {
        fseek(file, lx_hdr->nonres_name_tbl_offset, SEEK_SET);
        int idx = 0;
        while (fread(&len, 1, 1, file) == 1 && len > 0) {
            fread(name, 1, len, file);
            name[len] = '\0';
            fread(&ordinal, sizeof(uint16_t), 1, file);
            if (idx > 0 && ordinal > 0) {
                OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, ordinal);
                if (exp && exp->func_name[0] == '\0') {
                    lstrcpynA(exp->func_name, name, sizeof(exp->func_name));
                    for (size_t k = 0; exp->func_name[k]; k++) {
                        exp->func_name[k] = (char)toupper((unsigned char)exp->func_name[k]);
                    }
                }
            }
            idx++;
        }
    }

    printf("[Native DLL] '%s' registered %u exported symbols.\n", mod->mod_name, mod->export_count);
}

/*
 * Loads an LX Native OS/2 DLL into process memory.
 */
static int load_native_lx_dll(FILE* file, uint32_t lx_base, OS2_NATIVE_MODULE* mod) {
    NATIVE_LX_HEADER lx_hdr;
    NATIVE_LX_OBJECT lx_objects[MAX_NATIVE_MOD_OBJECTS];
    NATIVE_LX_ALLOCATED_OBJECT alloc_objs[MAX_NATIVE_MOD_OBJECTS];

    memset(lx_objects, 0, sizeof(lx_objects));
    memset(alloc_objs, 0, sizeof(alloc_objs));

    if (fseek(file, lx_base, SEEK_SET) != 0) return 0;
    if (fread(&lx_hdr, sizeof(NATIVE_LX_HEADER), 1, file) != 1) return 0;

    mod->is_lx       = 1;
    mod->num_objects = (lx_hdr.num_objects < MAX_NATIVE_MOD_OBJECTS) ? lx_hdr.num_objects : MAX_NATIVE_MOD_OBJECTS;
    uint32_t abs_obj_tbl = lx_base + lx_hdr.obj_tbl_offset;
    SIZE_T page_sz = lx_hdr.page_size ? lx_hdr.page_size : 4096;
    /* 1. Allocate virtual memory for each LX object in the DLL */
    for (uint32_t i = 0; i < mod->num_objects; i++) {
        fseek(file, abs_obj_tbl + (i * sizeof(NATIVE_LX_OBJECT)), SEEK_SET);
        if (fread(&lx_objects[i], sizeof(NATIVE_LX_OBJECT), 1, file) != 1) break;
        if (lx_objects[i].size == 0) continue;
        SIZE_T alloc_sz = (lx_objects[i].num_pages > 0)
        ? ((SIZE_T)lx_objects[i].num_pages * page_sz)
        : lx_objects[i].size;
        /* Note: DLLs must be relocatable if their preferred base_addr is already taken */
         void *addr = VirtualAlloc((LPVOID)(uintptr_t)lx_objects[i].base_addr,
         alloc_sz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
         if (!addr) {
             addr = VirtualAlloc(NULL, alloc_sz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    }
    if (!addr) {
        printf("[Native DLL Error] Failed to allocate object #%u for '%s'\n", i + 1, mod->mod_name);
        return 0;
    }
    alloc_objs[i].host_address = addr;
    alloc_objs[i].base_addr    = lx_objects[i].base_addr;
    alloc_objs[i].size         = lx_objects[i].size;
    mod->obj_host_addr[i] = addr;
    mod->obj_size[i]      = (uint32_t)alloc_sz;
    mod->obj_flags[i]     = lx_objects[i].flags;
    }
    /* 2. Decompress and map object pages */
    if (!lx_process_object_pages(file, lx_base, &lx_hdr, lx_objects, alloc_objs)) {
        printf("[Native DLL Error] Failed to process pages for '%s'\n", mod->mod_name);
        return 0;
    }
    /* 3. Extract exports BEFORE resolving fixups so circular dependencies succeed */
    lx_parse_native_exports(file, lx_base, &lx_hdr, alloc_objs, mod);
    /* 4. Resolve internal and external fixups (can recursively load other DLLs!) */
    if (!wineos2_resolve_lx_fixups(file, lx_base, &lx_hdr, lx_objects, alloc_objs)) {
        printf("[Native DLL Error] Failed to resolve fixups for '%s'\n", mod->mod_name);
        return 0;
    }
    /* 5. Apply final memory page protections */
    for (uint32_t i = 0; i < mod->num_objects; i++) {
        if (alloc_objs[i].host_address && lx_objects[i].num_pages > 0) {
            DWORD old_prot = 0;
            DWORD final_prot = lx_flags_to_win32_protect(lx_objects[i].flags);
            SIZE_T region_sz = (SIZE_T)lx_objects[i].num_pages * page_sz;
            VirtualProtect(alloc_objs[i].host_address, region_sz, final_prot, &old_prot);
        }
    }
    /* 6. Record DLL initialization entry point (_DLL_InitTerm) if present */
    if (lx_hdr.eip_obj > 0 && lx_hdr.eip_obj <= mod->num_objects) {
        mod->init_eip = (uint32_t)(uintptr_t)alloc_objs[lx_hdr.eip_obj - 1].host_address + lx_hdr.eip;
        printf("[Native DLL] '%s' InitTerm entry point at 0x%08X (HMOD=0x%08X)\n",
               mod->mod_name, mod->init_eip, mod->hmod);
    }
    return 1;
    }
    OS2_NATIVE_MODULE* wineos2_native_load_dll(const char* mod_name, const char* full_path) {
        char clean[64];
        normalize_mod_name(mod_name, clean, sizeof(clean));
        /* Return existing module if already loaded */
         OS2_NATIVE_MODULE *existing = wineos2_native_find_module(clean);
         if (existing) return existing;
         /* Claim a free slot immediately to prevent infinite recursion on circular imports */
          OS2_NATIVE_MODULE *slot = NULL;
          for (int i = 0; i < MAX_NATIVE_MODULES; i++) {
              if (!g_native_modules[i].in_use) {
                  slot = &g_native_modules[i];
                  break;
     }
    }
    if (!slot) {
        printf("[Native DLL Error] Maximum native OS/2 DLL limit (%d) reached.\n", MAX_NATIVE_MODULES);
        return NULL;
    }
    FILE* file = fopen(full_path, "rb");
    if (!file) return NULL;
    IMAGE_DOS_HEADER dos_hdr;
        uint8_t sig[2] = {0};
        if (fread(&dos_hdr, sizeof(IMAGE_DOS_HEADER), 1, file) != 1 || dos_hdr.e_magic != 0x5A4D) {
            fclose(file);
            return NULL;
    }
    if (fseek(file, dos_hdr.e_lfanew, SEEK_SET) != 0 || fread(sig, 1, 2, file) != 2) {
        fclose(file);
        return NULL;
    }
    memset(slot, 0, sizeof(OS2_NATIVE_MODULE));
    slot->in_use = 1;
    slot->hmod   = g_next_hmod++;
    lstrcpynA(slot->mod_name, clean, sizeof(slot->mod_name));
    lstrcpynA(slot->full_path, full_path, sizeof(slot->full_path));
    slot->exports = (OS2_NATIVE_EXPORT*)calloc(MAX_NATIVE_EXPORTS, sizeof(OS2_NATIVE_EXPORT));
    if (!slot->exports) {
        slot->in_use = 0;
        fclose(file);
        return NULL;
    }
    int ok = 0;
    if ((sig[0] == 'L' && sig[1] == 'X') || (sig[0] == 'L' && sig[1] == 'E')) {
        printf("[Native DLL] Loading 32-bit LX Subroutine DLL '%s' from '%s'...\n", clean, full_path);
        ok = load_native_lx_dll(file, dos_hdr.e_lfanew, slot);
    } else if (sig[0] == 'N' && sig[1] == 'E') {
        printf("[Native DLL] Loading 16-bit NE Subroutine DLL '%s' from '%s'...\n", clean, full_path);
        ok = load_native_ne_dll(file, dos_hdr.e_lfanew, slot);
    }
    fclose(file);
    if (!ok) {
        free(slot->exports);
        memset(slot, 0, sizeof(OS2_NATIVE_MODULE));
        return NULL;
    }
    return slot;
}

uint32_t wineos2_native_get_export_by_ordinal(const char* mod_name, uint32_t ordinal) {
    OS2_NATIVE_MODULE* mod = wineos2_native_find_module(mod_name);
    if (!mod || !mod->exports) return 0;
    for (uint32_t i = 0; i < mod->export_count; i++) {
        if (mod->exports[i].ordinal == ordinal) {
            return mod->exports[i].target_addr;
        }
    }
    return 0;
}
uint32_t wineos2_native_get_export_by_name(const char* mod_name, const char* func_name) {
    OS2_NATIVE_MODULE* mod = wineos2_native_find_module(mod_name);
    if (!mod || !mod->exports || !func_name) return 0;
    char upper_func[128];
    lstrcpynA(upper_func, func_name, sizeof(upper_func));
    for (size_t i = 0; upper_func[i]; i++) {
        upper_func[i] = (char)toupper((unsigned char)upper_func[i]);
    }
    for (uint32_t i = 0; i < mod->export_count; i++) {
        if (strcmp(mod->exports[i].func_name, upper_func) == 0) {
            return mod->exports[i].target_addr;
        }
    }
    return 0;
}
void wineos2_native_free_all(void) {
    for (int i = 0; i < MAX_NATIVE_MODULES; i++) {
        if (g_native_modules[i].in_use) {
            for (uint32_t j = 0; j < g_native_modules[i].num_objects; j++) {
                if (g_native_modules[i].obj_host_addr[j]) {
                    VirtualFree(g_native_modules[i].obj_host_addr[j], 0, MEM_RELEASE);
                }
            }
            if (g_native_modules[i].exports) {
                free(g_native_modules[i].exports);
            }
            memset(&g_native_modules[i], 0, sizeof(OS2_NATIVE_MODULE));
        }
    }
}

/*
 * Parses NE Entry Table, Resident Name Table, and Non-Resident Name Table
 * to populate mod->exports with 16:16 (sel16:off16) pointers.
 */
static void ne_parse_native_exports(FILE* file, uint32_t ne_base, NATIVE_NE_HEADER* ne_hdr,
                                    const uint16_t* seg_to_sel, OS2_NATIVE_MODULE* mod) {
    uint8_t len = 0;
    char name[256];
    uint16_t ordinal = 0;

    /* 1. Parse NE Entry Table */
    if (ne_hdr->entry_table_offset > 0 && ne_hdr->entry_table_length > 0) {
        long entry_start = ne_base + ne_hdr->entry_table_offset;
        long entry_end   = entry_start + ne_hdr->entry_table_length;
        fseek(file, entry_start, SEEK_SET);

        uint32_t current_ord = 1;
        while (ftell(file) < entry_end) {
            uint8_t count = 0, seg_indicator = 0;
            if (fread(&count, 1, 1, file) != 1 || count == 0) break;
            if (fread(&seg_indicator, 1, 1, file) != 1) break;

            if (seg_indicator == 0x00) {
                /* Unused entry bundle */
                current_ord += count;
            } else if (seg_indicator == 0xFF) {
                /* Movable Segment Entry (6 bytes per entry: flags[1], int3f[2], seg_num[1], offset[2]) */
                for (uint8_t i = 0; i < count; i++) {
                    uint8_t flags = 0, int3f[2] = {0}, seg_num = 0;
                    uint16_t off16 = 0;
                    fread(&flags, 1, 1, file);
                    fread(int3f, 1, 2, file);
                    fread(&seg_num, 1, 1, file);
                    fread(&off16, 2, 1, file);

                    OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                    if (exp && seg_num > 0 && seg_num <= ne_hdr->seg_count) {
                        exp->sel16 = seg_to_sel[seg_num];
                        exp->off16 = off16;
                    }
                    current_ord++;
                }
            } else {
                /* Fixed Segment Entry (seg_indicator is the 1-based segment number; 3 bytes per entry) */
                uint8_t seg_num = seg_indicator;
                for (uint8_t i = 0; i < count; i++) {
                    uint8_t flags = 0;
                    uint16_t off16 = 0;
                    fread(&flags, 1, 1, file);
                    fread(&off16, 2, 1, file);

                    OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, current_ord);
                    if (exp && seg_num > 0 && seg_num <= ne_hdr->seg_count) {
                        exp->sel16 = seg_to_sel[seg_num];
                        exp->off16 = off16;
                    }
                    current_ord++;
                }
            }
        }
    }

    /* 2. Attach Resident Names (relative to ne_base) */
    if (ne_hdr->resid_name > 0) {
        fseek(file, ne_base + ne_hdr->resid_name, SEEK_SET);
        int idx = 0;
        while (fread(&len, 1, 1, file) == 1 && len > 0) {
            fread(name, 1, len, file);
            name[len] = '\0';
            fread(&ordinal, sizeof(uint16_t), 1, file);
            if (idx > 0 && ordinal > 0) {
                OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, ordinal);
                if (exp) {
                    lstrcpynA(exp->func_name, name, sizeof(exp->func_name));
                    for (size_t k = 0; exp->func_name[k]; k++) {
                        exp->func_name[k] = (char)toupper((unsigned char)exp->func_name[k]);
                    }
                }
            }
            idx++;
        }
    }

    /* 3. Attach Non-Resident Names (file ABSOLUTE offset) */
    if (ne_hdr->nonres_table > 0 && ne_hdr->nonres_size > 0) {
        fseek(file, ne_hdr->nonres_table, SEEK_SET);
        int idx = 0;
        while (fread(&len, 1, 1, file) == 1 && len > 0) {
            fread(name, 1, len, file);
            name[len] = '\0';
            fread(&ordinal, sizeof(uint16_t), 1, file);
            if (idx > 0 && ordinal > 0) {
                OS2_NATIVE_EXPORT* exp = find_or_add_export(mod, ordinal);
                if (exp && exp->func_name[0] == '\0') {
                    lstrcpynA(exp->func_name, name, sizeof(exp->func_name));
                    for (size_t k = 0; exp->func_name[k]; k++) {
                        exp->func_name[k] = (char)toupper((unsigned char)exp->func_name[k]);
                    }
                }
            }
            idx++;
        }
    }

    printf("[Native NE DLL] '%s' registered %u 16-bit exported symbols.\n", mod->mod_name, mod->export_count);
}

                                    /*
                                     * Loads a 16-bit NE Native OS/2 DLL into isolated LDT slots (100..499).
                                     */
                                    static int load_native_ne_dll(FILE* file, uint32_t ne_base, OS2_NATIVE_MODULE* mod) {
                                        NATIVE_NE_HEADER ne_hdr;
                                        uint16_t seg_to_sel[256] = {0};
                                        void*    seg_host_mem[256] = {0};
                                        char**   local_mod_names = NULL;

                                        if (fseek(file, ne_base, SEEK_SET) != 0) return 0;
                                        if (fread(&ne_hdr, sizeof(NATIVE_NE_HEADER), 1, file) != 1) return 0;

                                        mod->is_lx       = 0;
                                        mod->num_objects = ne_hdr.seg_count;

                                        /* 1. Build local imported module name list for this DLL */
                                        if (ne_hdr.mod_count > 0) {
                                            local_mod_names = (char**)calloc(ne_hdr.mod_count, sizeof(char*));
                                            uint16_t* mod_offsets = (uint16_t*)malloc(ne_hdr.mod_count * sizeof(uint16_t));
                                            fseek(file, ne_base + ne_hdr.mod_ref_table, SEEK_SET);
                                            fread(mod_offsets, sizeof(uint16_t), ne_hdr.mod_count, file);

                                            for (uint16_t m = 0; m < ne_hdr.mod_count; m++) {
                                                fseek(file, ne_base + ne_hdr.import_name + mod_offsets[m], SEEK_SET);
                                                uint8_t mlen = 0;
                                                fread(&mlen, 1, 1, file);
                                                local_mod_names[m] = (char*)calloc(mlen + 1, 1);
                                                if (mlen > 0) fread(local_mod_names[m], 1, mlen, file);
                                                normalize_mod_name(local_mod_names[m], local_mod_names[m], mlen + 1);

                                                /* Recursively load dependent DLL via LIBPATH */
                                                extern HMODULE wineos2_load_os2_module(const char* mod_name, int fallback_to_doscalls);
                                                wineos2_load_os2_module(local_mod_names[m], 1);
                                            }
                                            free(mod_offsets);
                                        }

                                        /* 2. Allocate LDT slots and load raw segment bytes */
                                        uint32_t shift = (ne_hdr.logical_sector == 0) ? 9 : ne_hdr.logical_sector;
                                        uint32_t sector_size = (uint32_t)(1 << shift);
                                        uint32_t abs_seg_table = ne_base + ne_hdr.seg_table;

                                        for (uint16_t i = 0; i < ne_hdr.seg_count && (i + 1) < 256; i++) {
                                            NATIVE_NE_SEG_ENTRY seg;
                                            fseek(file, abs_seg_table + (i * sizeof(NATIVE_NE_SEG_ENTRY)), SEEK_SET);
                                            if (fread(&seg, sizeof(NATIVE_NE_SEG_ENTRY), 1, file) != 1) break;

                                            void* linear_mem = VirtualAlloc(NULL, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
                                            if (!linear_mem) return 0;
                                            memset(linear_mem, 0, 0x10000);

                                            int is_code = ((seg.flags & 0x0001) == 0); /* Bit 0: 0 = CODE, 1 = DATA */
                                            uint16_t ldt_idx = alloc_ne_dll_ldt_slot(linear_mem, 0xFFFF, is_code);
                                            if (ldt_idx == 0) {
                                                VirtualFree(linear_mem, 0, MEM_RELEASE);
                                                return 0;
                                            }

                                            seg_to_sel[i + 1]   = (uint16_t)((ldt_idx << 3) | 3);
                                            seg_host_mem[i + 1] = linear_mem;
                                            if (i < MAX_NATIVE_MOD_OBJECTS) {
                                                mod->obj_host_addr[i] = linear_mem;
                                                mod->obj_size[i]      = 0x10000;
                                            }

                                            if (seg.sector_offset > 0) {
                                                uint32_t file_offset    = (uint32_t)seg.sector_offset * sector_size;
                                                uint32_t actual_seg_len = (seg.length == 0) ? 0x10000 : seg.length;
                                                fseek(file, file_offset, SEEK_SET);
                                                fread(linear_mem, 1, actual_seg_len, file);
                                            }

                                            printf("[Native NE DLL] '%s' Seg #%u -> LDT[%u] Sel 0x%04X (%s)\n",
                                                   mod->mod_name, i + 1, ldt_idx, seg_to_sel[i + 1], is_code ? "CODE" : "DATA");
                                        }

                                        /* 3. Parse exports BEFORE resolving relocations (supports circular DLL imports) */
                                        ne_parse_native_exports(file, ne_base, &ne_hdr, seg_to_sel, mod);

                                        /* 4. Apply segment relocations using local seg_to_sel mapping */
                                        extern uint16_t wineos2_get_callgate_selector(const char* mod_name, uint16_t ordinal);
                                        extern uint16_t wineos2_get_callgate_selector_by_name(const char* mod_name, const char* func_name);

                                        for (uint16_t i = 0; i < ne_hdr.seg_count && (i + 1) < 256; i++) {
                                            NATIVE_NE_SEG_ENTRY seg;
                                            fseek(file, abs_seg_table + (i * sizeof(NATIVE_NE_SEG_ENTRY)), SEEK_SET);
                                            fread(&seg, sizeof(NATIVE_NE_SEG_ENTRY), 1, file);

                                            if (seg.sector_offset > 0 && (seg.flags & 0x0100)) {
                                                uint32_t file_offset    = (uint32_t)seg.sector_offset * sector_size;
                                                uint32_t actual_seg_len = (seg.length == 0) ? 0x10000 : seg.length;
                                                uint32_t reloc_off      = file_offset + actual_seg_len;

                                                fseek(file, reloc_off, SEEK_SET);
                                                uint16_t reloc_count = 0;
                                                if (fread(&reloc_count, sizeof(uint16_t), 1, file) == 1 && reloc_count <= 8192) {
                                                    for (uint16_t r = 0; r < reloc_count; r++) {
                                                        NATIVE_NE_RELOC rel;
                                                        if (fread(&rel, sizeof(NATIVE_NE_RELOC), 1, file) != 1) break;

                                                        uint8_t src_type = rel.source_type & 0x0F;
                                                        uint8_t tgt_type = rel.target_type & 0x03;
                                                        uint8_t is_add   = (rel.target_type & 0x04) != 0;

                                                        uint16_t target_sel = 0;
                                                        uint16_t target_off = 0;

                                                        if (tgt_type == 0) { /* Internal reference inside this DLL */
                                                            uint8_t snum = rel.target.internal.seg_number;
                                                            if (snum > 0 && snum <= ne_hdr.seg_count) {
                                                                target_sel = seg_to_sel[snum];
                                                                target_off = rel.target.internal.offset;
                                                            }
                                                        } else if (tgt_type == 1 || tgt_type == 2) { /* External DLL import */
                                                            uint16_t midx = rel.target.external.module_index;
                                                            const char* dep_mod = (midx > 0 && midx <= ne_hdr.mod_count && local_mod_names)
                                                            ? local_mod_names[midx - 1] : "DOSCALLS";
                                                            if (tgt_type == 1) {
                                                                if (!wineos2_native_get_export16_by_ordinal(dep_mod, rel.target.external.ordinal, &target_sel, &target_off)) {
                                                                    target_sel = wineos2_get_callgate_selector(dep_mod, rel.target.external.ordinal);
                                                                    target_off = 0;
                                                                }
                                                            } else {
                                                                long saved = ftell(file);
                                                                fseek(file, ne_base + ne_hdr.import_name + rel.target.external.ordinal, SEEK_SET);
                                                                uint8_t flen = 0;
                                                                char fname[128] = {0};
                                                                if (fread(&flen, 1, 1, file) == 1 && flen > 0) {
                                                                    fread(fname, 1, flen, file);
                                                                }
                                                                fseek(file, saved, SEEK_SET);
                                                                if (!wineos2_native_get_export16_by_name(dep_mod, fname, &target_sel, &target_off)) {
                                                                    target_sel = wineos2_get_callgate_selector_by_name(dep_mod, fname);
                                                                    target_off = 0;
                                                                }
                                                            }
                                                        }
                                                        if (target_sel != 0) {
                                                            uint16_t cur_off = rel.offset;
                                                            uint32_t guard = 0;
                                                            while (cur_off != 0xFFFF && cur_off < 0x10000 && guard++ < 2048) {
                                                                uint8_t* patch = (uint8_t*)seg_host_mem[i + 1] + cur_off;
                                                                uint16_t next_off = *(uint16_t*)patch;
                                                                if (src_type == 2) {
                                                                    *(uint16_t*)patch = target_sel;
                                                                } else if (src_type == 3) {
                                                                    *(uint16_t*)patch       = target_off;
                                                                    *(uint16_t*)(patch + 2) = target_sel;
                                                                } else if (src_type == 5) {
                                                                    *(uint16_t*)patch = target_off;
                                                                }
                                                                if (is_add || next_off == cur_off || next_off == 0) break;
                                                                cur_off = next_off;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                        if (local_mod_names) {
                                            for (uint16_t m = 0; m < ne_hdr.mod_count; m++) free(local_mod_names[m]);
                                            free(local_mod_names);
                                        }
                                        return 1;
                                    }

                                    int wineos2_native_get_export16_by_ordinal(const char* mod_name, uint16_t ordinal, uint16_t* out_sel, uint16_t* out_off) {
                                        OS2_NATIVE_MODULE* mod = wineos2_native_find_module(mod_name);
                                        if (!mod || mod->is_lx || !mod->exports) return 0;

                                        for (uint32_t i = 0; i < mod->export_count; i++) {
                                            if (mod->exports[i].ordinal == ordinal && mod->exports[i].sel16 != 0) {
                                                if (out_sel) *out_sel = mod->exports[i].sel16;
                                                if (out_off) *out_off = mod->exports[i].off16;
                                                return 1;
                                            }
                                        }
                                        return 0;
                                    }

                                    int wineos2_native_get_export16_by_name(const char* mod_name, const char* func_name, uint16_t* out_sel, uint16_t* out_off) {
                                        OS2_NATIVE_MODULE* mod = wineos2_native_find_module(mod_name);
                                        if (!mod || mod->is_lx || !mod->exports || !func_name) return 0;

                                        char upper_func[128];
                                        lstrcpynA(upper_func, func_name, sizeof(upper_func));
                                        for (size_t i = 0; upper_func[i]; i++) {
                                            upper_func[i] = (char)toupper((unsigned char)upper_func[i]);
                                        }

                                        for (uint32_t i = 0; i < mod->export_count; i++) {
                                            if (strcmp(mod->exports[i].func_name, upper_func) == 0 && mod->exports[i].sel16 != 0) {
                                                if (out_sel) *out_sel = mod->exports[i].sel16;
                                                if (out_off) *out_off = mod->exports[i].off16;
                                                return 1;
                                            }
                                        }
                                        return 0;
                                    }

                                    OS2_NATIVE_MODULE* wineos2_native_find_by_hmod(uint32_t hmod) {
                                        if (hmod < 0x80000000U) return NULL;
                                        for (int i = 0; i < MAX_NATIVE_MODULES; i++) {
                                            if (g_native_modules[i].in_use && g_native_modules[i].hmod == hmod) {
                                                return &g_native_modules[i];
                                            }
                                        }
                                        return NULL;
                                    }
