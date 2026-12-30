/*
 *  wineos2_nativedll.h - Native OS/2 (LX/NE) Subroutine DLL Loader & Export Resolver
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef __WINE_WINEOS2_NATIVEDLL_H
#define __WINE_WINEOS2_NATIVEDLL_H

#include <stdint.h>
#include <stdio.h>

#define MAX_NATIVE_MODULES      64
#define MAX_NATIVE_EXPORTS      2048
#define MAX_NATIVE_MOD_OBJECTS  64

typedef struct {
    uint32_t ordinal;
    char     func_name[128];
    uint32_t target_addr;      /* Direct 32-bit linear address in host memory */
    uint16_t sel16;            /* 16-bit LDT selector (for NE modules) */
    uint16_t off16;            /* 16-bit offset (for NE modules) */
    int      is_forwarder;
    uint16_t forward_mod_ord;
    uint32_t forward_proc_ord;
} OS2_NATIVE_EXPORT;

typedef struct {
    int               in_use;
    int               is_lx;           /* 1 = LX 32-bit, 0 = NE 16-bit */
    uint32_t          hmod;            /* OS/2 Module Handle (e.g. 0x80000001) */
    char              mod_name[64];    /* Uppercase module name without .DLL */
    char              full_path[260];

    /* Mapped memory regions */
    void*             obj_host_addr[MAX_NATIVE_MOD_OBJECTS];
    uint32_t          obj_size[MAX_NATIVE_MOD_OBJECTS];
    uint32_t          obj_flags[MAX_NATIVE_MOD_OBJECTS];
    uint32_t          num_objects;

    /* Init/Term entry point (e.g. _DLL_InitTerm) */
    uint32_t          init_eip;
    uint32_t          init_esp;

    /* Exported symbols table */
    OS2_NATIVE_EXPORT* exports;
    uint32_t          export_count;
} OS2_NATIVE_MODULE;

/* Checks if a native OS/2 module is already loaded and returns its descriptor */
OS2_NATIVE_MODULE* wineos2_native_find_module(const char* mod_name);

/* Loads a native LX/NE DLL from disk, maps its pages, parses exports, and resolves fixups */
OS2_NATIVE_MODULE* wineos2_native_load_dll(const char* mod_name, const char* full_path);

/* Resolves an exported function address by ordinal (returns 0 if not found) */
uint32_t wineos2_native_get_export_by_ordinal(const char* mod_name, uint32_t ordinal);

/* Resolves an exported function address by name (returns 0 if not found) */
uint32_t wineos2_native_get_export_by_name(const char* mod_name, const char* func_name);

/* Frees all loaded native DLLs on process shutdown */
void wineos2_native_free_all(void);

/* Resolves an exported 16-bit NE function (sel16:off16) by ordinal (returns 1 if found) */
int wineos2_native_get_export16_by_ordinal(const char* mod_name, uint16_t ordinal, uint16_t* out_sel, uint16_t* out_off);

/* Resolves an exported 16-bit NE function (sel16:off16) by name (returns 1 if found) */
int wineos2_native_get_export16_by_name(const char* mod_name, const char* func_name, uint16_t* out_sel, uint16_t* out_off);

/* Finds a loaded native OS/2 module by its assigned HMODULE handle */
OS2_NATIVE_MODULE* wineos2_native_find_by_hmod(uint32_t hmod);


#endif /* __WINE_WINEOS2_NATIVEDLL_H */
