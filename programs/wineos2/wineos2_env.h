/*
 *  wineos2_env.h - OS/2 Environment Subsystem Simulation Layout
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef __WINE_WINEOS2_ENV_H
#define __WINE_WINEOS2_ENV_H

#include <stdint.h>

/*
 * Parsed representation of HKLM\Software\Wine\WineOS2\Config.Sys
 * Accessible by DOSCALLS (DosQuerySysInfo) and the LX/NE module loader.
 */
typedef struct {
    char     libpath[4096];
    char     protshell[1024];
    char     runworkplace[1024];
    uint32_t threads;
    uint32_t maxwait;
    uint32_t virtual_address_limit;
    int      protectonly;
    int      iopl;
    uint32_t country_code;          /* Ex: 1 (US), 351 (Portugal) */
    char     country_file[MAX_PATH];/* Decoy path: C:\OS2\SYSTEM\COUNTRY.SYS */
    uint32_t codepage_primary;      /* Ex: 850 */
    uint32_t codepage_secondary;    /* Ex: 437 */
    char     devinfo_kbd_layout[32];/* Ex: "US", "PO" */
    char     devinfo_kbd_file[MAX_PATH]; /* Decoy path: C:\OS2\KEYBOARD.DCP */
    int      device_stub_count;     /* Accepted DEVICE= counted as OK stub. */
} OS2_CONFIG_SYS;

/* Global configuration instance initialized during environment setup */
extern OS2_CONFIG_SYS g_os2_config_sys;

/*
 * Sets up the dynamic flat environment metrics, loads Config.Sys directives,
 * and retrieves the 32-bit Process Information Block (PIB) simulation address.
 */
int wineos2_setup_lx_environment(uint32_t* out_pib_ptr);
/*
 * Searches for and loads an OS/2 subsystem DLL using g_os2_config_sys.libpath.
 * Falls back to standard Win32 LoadLibraryA and optionally DOSCALLS.DLL.
 */
HMODULE wineos2_load_os2_module(const char* mod_name, int fallback_to_doscalls);
int  wineos2_start_protshell_decoy(void);
void wineos2_stop_protshell_decoy(void);


#endif /* __WINE_WINEOS2_ENV_H */
