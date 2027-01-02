/*
 *  wineos2_env.c - OS/2 Environment Subsystem Simulation (NT-Style)
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_386cpu.h"
#include "wineos2_env.h"
#include "wineos2_nativedll.h"

/* Global virtual CONFIG.SYS state */
OS2_CONFIG_SYS g_os2_config_sys;

/*
 * Build the OS/2 environment (VAR=VALOR\0...\0\0)
 * from the active Win32/Wine process environment block.
 */
static PCH build_os2_flat_env_block(void) {
    LPCH win_env = GetEnvironmentStringsA();
    if (!win_env) {
        char* fallback = (char*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (fallback) {
            memset(fallback, 0, 4096);
            memcpy(fallback, "PATH=C:\\OS2\0COMSPEC=C:\\WINDOWS\\SYSTEM32\\CMD.EXE\0", 48);
        }
        return (PCH)fallback;
    }

    /* Evaluate the size until the double terminator (\0\0) */
    size_t total_len = 0;
    const char* p = win_env;
    while (*p != '\0') {
        size_t entry_len = strlen(p) + 1;
        total_len += entry_len;
        p += entry_len;
    }

    /* Reserve 4096 extra zeroed bytes at the end to protect lookahead reading of CRT */
    SIZE_T alloc_size = (total_len + 4096 + 0xFFF) & ~0xFFFU;
    char* os2_env = (char*)VirtualAlloc(NULL, alloc_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (os2_env) {
        memset(os2_env, 0, alloc_size);
        memcpy(os2_env, win_env, total_len);
        os2_env[total_len]     = '\0';
        os2_env[total_len + 1] = '\0';
    }

    FreeEnvironmentStringsA(win_env);
    return (PCH)os2_env;
}

/*
 * Standard OS/2 PIB command line:
 * "name_program\0arguments\0\0"
 */
static PCH build_os2_flat_cmdline(void) {
    const char* full_cmd = GetCommandLineA();
    /* Allocate 4096 bytes and reserve the first 16 bytes against going backward (-2(%edi)) */
    char* raw_buf = (char*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!raw_buf) return NULL;

    memset(raw_buf, 0, 4096);

    /* Leave 16 null bytes before the real beginning of string to avoid negative reading */
    char* cmd_buf = raw_buf + 16;

    if (!full_cmd || !*full_cmd) {
        strcpy(cmd_buf, "OS2APP.EXE");
        return (PCH)cmd_buf;
    }

    /* Ignore first token (wineos2.exe) */
    const char* p = full_cmd;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t') p++;
    }
    while (*p == ' ' || *p == '\t') p++;

    /* Extract target program name */
    char prog_name[MAX_PATH] = {0};
    size_t idx = 0;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && idx + 1 < sizeof(prog_name)) prog_name[idx++] = *p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && idx + 1 < sizeof(prog_name)) prog_name[idx++] = *p++;
    }
    prog_name[idx] = '\0';

    if (prog_name[0] == '\0') {
        strcpy(prog_name, "OS2APP.EXE");
    }

    while (*p == ' ' || *p == '\t') p++;

    /* Standard OS/2 PIB format: [prog_name\0][args\0\0] */
    size_t prog_len = strlen(prog_name);
    memcpy(cmd_buf, prog_name, prog_len);
    cmd_buf[prog_len] = '\0';

    size_t args_len = strlen(p);
    if (args_len > 0 && prog_len + 1 + args_len + 2 < (4096 - 16)) {
        memcpy(cmd_buf + prog_len + 1, p, args_len);
        cmd_buf[prog_len + 1 + args_len]     = '\0';
        cmd_buf[prog_len + 1 + args_len + 1] = '\0';
    } else {
        cmd_buf[prog_len + 1] = '\0';
        cmd_buf[prog_len + 2] = '\0';
    }

    return (PCH)cmd_buf;
}

/*
 * Loads HKLM\Software\Wine\WineOS2\Config.Sys directives into g_os2_config_sys.
 */
static void load_virtual_config_sys(void) {
    HKEY hKey;
    char buf[4096];
    char expanded[4096];
    DWORD type, size;

    /* Set safe OS/2 Warp 4 defaults first */
    memset(&g_os2_config_sys, 0, sizeof(g_os2_config_sys));
    strcpy(g_os2_config_sys.libpath, ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM");
    strcpy(g_os2_config_sys.protshell, "C:\\OS2\\PMSHELL.EXE");
    strcpy(g_os2_config_sys.runworkplace, "C:\\OS2\\PMSHELL.EXE");
    g_os2_config_sys.threads = 1024;
    g_os2_config_sys.maxwait = 3;
    g_os2_config_sys.virtual_address_limit = 512;
    g_os2_config_sys.protectonly = 1;
    g_os2_config_sys.iopl = 0;
    g_os2_config_sys.country_code       = 1;
    strcpy(g_os2_config_sys.country_file, "C:\\OS2\\SYSTEM\\COUNTRY.SYS");
    g_os2_config_sys.codepage_primary   = 850;
    g_os2_config_sys.codepage_secondary = 437;
    strcpy(g_os2_config_sys.devinfo_kbd_layout, "US");
    strcpy(g_os2_config_sys.devinfo_kbd_file, "C:\\OS2\\KEYBOARD.DCP");
    g_os2_config_sys.device_stub_count  = 0;

    DWORD disp = 0;
        if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, "Software\\Wine\\WineOS2\\Config.Sys", 0, NULL,
                        REG_OPTION_NON_VOLATILE, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY,
                        NULL, &hKey, &disp) != ERROR_SUCCESS)
        {
         printf("[Config.Sys] Failed to open/create registry key, using built-in OS/2 defaults.\n");
         return;
        }

        if (disp == REG_CREATED_NEW_KEY) {
            DWORD def_mode = 1;
            RegSetValueExA(hKey, "OS2Version",     0, REG_SZ,    (const BYTE*)"0000140A", 9);
            RegSetValueExA(hKey, "OS2MachineMode", 0, REG_DWORD, (const BYTE*)&def_mode, sizeof(DWORD));
            RegSetValueExA(hKey, "LIBPATH",        0, REG_SZ,    (const BYTE*)g_os2_config_sys.libpath, (DWORD)strlen(g_os2_config_sys.libpath) + 1);
            RegSetValueExA(hKey, "PROTSHELL",      0, REG_SZ,    (const BYTE*)g_os2_config_sys.protshell, (DWORD)strlen(g_os2_config_sys.protshell) + 1);
            RegSetValueExA(hKey, "RUNWORKPLACE",   0, REG_SZ,    (const BYTE*)g_os2_config_sys.runworkplace, (DWORD)strlen(g_os2_config_sys.runworkplace) + 1);
            RegSetValueExA(hKey, "THREADS",        0, REG_DWORD, (const BYTE*)&g_os2_config_sys.threads, sizeof(DWORD));
            RegSetValueExA(hKey, "MAXWAIT",        0, REG_DWORD, (const BYTE*)&g_os2_config_sys.maxwait, sizeof(DWORD));
            RegSetValueExA(hKey, "VIRTUALADDRESSLIMIT", 0, REG_DWORD, (const BYTE*)&g_os2_config_sys.virtual_address_limit, sizeof(DWORD));
            RegSetValueExA(hKey, "IOPL",           0, REG_SZ,    (const BYTE*)"NO", 3);
            RegSetValueExA(hKey, "PROTECTONLY",           0, REG_SZ,    (const BYTE*)"YES", 4);
            RegSetValueExA(hKey, "COUNTRY",  0, REG_SZ, (const BYTE*)"001,C:\\OS2\\SYSTEM\\COUNTRY.SYS", 30);
            RegSetValueExA(hKey, "CODEPAGE", 0, REG_SZ, (const BYTE*)"850,437", 8);
            RegSetValueExA(hKey, "DEVINFO",  0, REG_SZ, (const BYTE*)"KBD,US,C:\\OS2\\KEYBOARD.DCP", 27);
            RegSetValueExA(hKey, "DEVICE",   0, REG_SZ, (const BYTE*)"C:\\OS2\\BOOT\\TESTCFG.SYS", 24);
            printf("[Config.Sys] Initialized default OS/2 configuration in Registry.\n");
        }

    /* 1. Set the libpath system variable */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "LIBPATH", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        ExpandEnvironmentStringsA(buf, expanded, sizeof(expanded));
        lstrcpynA(g_os2_config_sys.libpath, expanded, sizeof(g_os2_config_sys.libpath));
    }
    
    /* 2. Set Protshell system variable */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "PROTSHELL", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        ExpandEnvironmentStringsA(buf, expanded, sizeof(expanded));
        lstrcpynA(g_os2_config_sys.protshell, expanded, sizeof(g_os2_config_sys.protshell));
    }
    
    /* 3. Set the default settings of Workplace Shell, which is a decoy for now */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "RUNWORKPLACE", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        ExpandEnvironmentStringsA(buf, expanded, sizeof(expanded));
        lstrcpynA(g_os2_config_sys.runworkplace, expanded, sizeof(g_os2_config_sys.runworkplace));
    }
    
    /* 4. Set the dummy value of the maximum number of threads of a OS/2 program can use */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "THREADS", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            g_os2_config_sys.threads = *(DWORD*)buf;
        } else if (type == REG_SZ) {
            g_os2_config_sys.threads = (uint32_t)strtoul(buf, NULL, 10);
        }
    }
    
    /* 5. Set the decoy value for the maximum seconds of thread scheduler to switch to other threads */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "MAXWAIT", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            g_os2_config_sys.maxwait = *(DWORD*)buf;
        } else if (type == REG_SZ) {
            g_os2_config_sys.maxwait = (uint32_t)strtoul(buf, NULL, 10);
        }
    }

    /* 6. Set virtual adress limit for compatibility */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "VIRTUALADDRESSLIMIT", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            g_os2_config_sys.virtual_address_limit = *(DWORD*)buf;
        } else if (type == REG_SZ) {
            g_os2_config_sys.virtual_address_limit = (uint32_t)strtoul(buf, NULL, 10);
        }
    }

    /* 7. Enable or Disable IOPL emulation */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "IOPL", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            g_os2_config_sys.iopl = (*(DWORD*)buf != 0) ? 1 : 0;
        } else if (type == REG_SZ) {
            if (_stricmp(buf, "YES") == 0 || strcmp(buf, "1") == 0) {
                g_os2_config_sys.iopl = 1;
            }
        }
    }

    /* 8. Set PROTECTONLY emulation flag, which is a dummy one */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "PROTECTONLY", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS) {
        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            g_os2_config_sys.protectonly  = (*(DWORD*)buf != 0) ? 1 : 0;
        } else if (type == REG_SZ) {
            if (_stricmp(buf, "YES") == 0 || strcmp(buf, "1") == 0) {
                g_os2_config_sys.protectonly  = 1;
            }
        }
    }

    /* 9. COUNTRY=ccc,C:\OS2\SYSTEM\COUNTRY.SYS (real number + decoy path) */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "COUNTRY", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
        char *comma = strchr(buf, ',');
        if (comma) {
            *comma = '\0';
            lstrcpynA(g_os2_config_sys.country_file, comma + 1, sizeof(g_os2_config_sys.country_file));
        }
        uint32_t ccode = (uint32_t)strtoul(buf, NULL, 10);
        if (ccode > 0) g_os2_config_sys.country_code = ccode;
    }

    /* 10. CODEPAGE=ppp,sss Primary and Secundary Code Pages */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "CODEPAGE", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
        uint32_t p = 0, s = 0;
        if (sscanf(buf, "%u,%u", &p, &s) >= 1 && p > 0) {
            g_os2_config_sys.codepage_primary   = p;
            g_os2_config_sys.codepage_secondary = (s > 0) ? s : p;
        }
    }

    /* 11. DEVINFO=KBD,US,C:\OS2\KEYBOARD.DCP (real layout + decoy .DCP) */
    size = sizeof(buf);
    if (RegQueryValueExA(hKey, "DEVINFO", NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
        if (_strnicmp(buf, "KBD,", 4) == 0) {
            char *p_layout = buf + 4;
            char *comma = strchr(p_layout, ',');
            if (comma) {
                *comma = '\0';
                lstrcpynA(g_os2_config_sys.devinfo_kbd_file, comma + 1, sizeof(g_os2_config_sys.devinfo_kbd_file));
            }
            while (*p_layout == ' ' || *p_layout == '\t') p_layout++;
            if (*p_layout) {
                lstrcpynA(g_os2_config_sys.devinfo_kbd_layout, p_layout, sizeof(g_os2_config_sys.devinfo_kbd_layout));
            }
        }
    }

    /* 12. DEVICE=... (accept DEVICE, DEVICE1..N or REG_MULTI_SZ as null decoy -> always OK) */
    DWORD idx = 0;
    char vname[128];
    while (1) {
        DWORD vlen = sizeof(vname);
        size = sizeof(buf);
        LONG r = RegEnumValueA(hKey, idx++, vname, &vlen, NULL, &type, (LPBYTE)buf, &size);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r == ERROR_SUCCESS && _strnicmp(vname, "DEVICE", 6) == 0) {
            g_os2_config_sys.device_stub_count++;
            printf("[Config.Sys] Virtual Driver Stub OK: %s='%s'\n", vname, (type == REG_SZ) ? buf : "<MULTI_SZ>");
        }
    }

    RegCloseKey(hKey);
    printf("[Config.Sys] Loaded -> LIBPATH='%s' | COUNTRY=%03u | CP=%u,%u | KBD=%s | DEV_STUBS=%d\n",
           g_os2_config_sys.libpath, g_os2_config_sys.country_code,
           g_os2_config_sys.codepage_primary, g_os2_config_sys.codepage_secondary,
           g_os2_config_sys.devinfo_kbd_layout, g_os2_config_sys.device_stub_count);
}

/*
 * Enumerates all values under HKLM\Software\Wine\WineOS2\Environment,
 * expands REG_EXPAND_SZ tokens, and applies them to the process environment.
 */
static void apply_registry_environment_variables(void) {
    HKEY hKey;
    char system_root[512] = {0};
    char wine_path[4096] = {0};
    int has_path = 0;
    int has_dpath = 0;
    int has_comspec = 0;

    GetEnvironmentVariableA("SystemRoot", system_root, sizeof(system_root));
    if (system_root[0] == '\0') {
        strcpy(system_root, "C:\\WINDOWS");
        SetEnvironmentVariableA("SystemRoot", system_root);
    }
    GetEnvironmentVariableA("PATH", wine_path, sizeof(wine_path));

    /* Change KEY_READ to (KEY_READ | KEY_WOW64_64KEY) */
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Wine\\WineOS2\\Environment", 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS)
       {
        DWORD index = 0;
        char val_name[256];
        BYTE val_data[4096];
        char expanded_data[8192];

        while (1) {
            DWORD name_len = sizeof(val_name);
            DWORD data_len = sizeof(val_data);
            DWORD type = 0;

            LONG res = RegEnumValueA(hKey, index++, val_name, &name_len, NULL, &type, val_data, &data_len);
            if (res == ERROR_NO_MORE_ITEMS) break;
            if (res != ERROR_SUCCESS) continue;

            /* LIBPATH belongs strictly to Config.Sys, never to the OS/2 environment block */
            if (_stricmp(val_name, "LIBPATH") == 0) {
                if (g_os2_config_sys.libpath[0] == '\0' && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                    lstrcpynA(g_os2_config_sys.libpath, (const char*)val_data, sizeof(g_os2_config_sys.libpath));
                }
                continue;
            }

            if (type == REG_SZ || type == REG_EXPAND_SZ) {
                val_data[sizeof(val_data) - 1] = '\0';
                if (type == REG_EXPAND_SZ) {
                    ExpandEnvironmentStringsA((const char*)val_data, expanded_data, sizeof(expanded_data));
                } else {
                    lstrcpynA(expanded_data, (const char*)val_data, sizeof(expanded_data));
                }

                SetEnvironmentVariableA(val_name, expanded_data);

                if (_stricmp(val_name, "PATH") == 0)    has_path = 1;
                if (_stricmp(val_name, "DPATH") == 0)   has_dpath = 1;
                if (_stricmp(val_name, "COMSPEC") == 0) has_comspec = 1;
            }
        }
        RegCloseKey(hKey);
    }

    /* Ensure mandatory OS/2 variables exist even if omitted in the registry */
    if (!has_path) {
        char default_path[8192];
        snprintf(default_path, sizeof(default_path), "C:\\OS2;C:\\OS2\\SYSTEM;%s", wine_path);
        SetEnvironmentVariableA("PATH", default_path);
    }
    if (!has_dpath) {
        SetEnvironmentVariableA("DPATH", "C:\\OS2;C:\\OS2\\SYSTEM");
    }
    if (!has_comspec) {
        char default_comspec[1024];
        snprintf(default_comspec, sizeof(default_comspec), "%s\\system32\\cmd.exe", system_root);
        SetEnvironmentVariableA("COMSPEC", default_comspec);
    }
}

/*
 * Emulates the OS/2 environment block creation by merging Wine/Host variables
 * with the registry-defined CONFIG.SYS and Environment settings.
 */
int wineos2_setup_lx_environment(uint32_t* out_pib_ptr) {
    /* 1. Load Config.Sys directives into g_os2_config_sys */
    load_virtual_config_sys();
    /* 2. Apply dynamic Environment variables from registry */
    apply_registry_environment_variables();
    /* 3. Allocate and populate the 32-bit Process Information Block (OS2_PIB) */
    POS2_PIB safe_pib = (POS2_PIB)VirtualAlloc(NULL, sizeof(OS2_PIB), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!safe_pib) return 0;
    PCH flat_env = build_os2_flat_env_block();
    PCH flat_cmd = build_os2_flat_cmdline();
    /* Initialize PIB with Module Handle (0x10000), Command Line and Environment Block */
    os2_pib_init(safe_pib, 0x00010000U, flat_cmd, flat_env);
    printf("[Env Loader] NT-Style OS/2 Environment Variables initialized.\n");
    printf("[Env Loader] PIB=0x%08X | Env=0x%08X | CmdLine=0x%08X ('%s')\n",
           (uint32_t)(uintptr_t)safe_pib,
           (uint32_t)(uintptr_t)flat_env,
           (uint32_t)(uintptr_t)flat_cmd,
           flat_cmd ? (char*)flat_cmd : "");
    fflush(stdout);
    *out_pib_ptr = (uint32_t)(uintptr_t)safe_pib;
    return 1;
}

/*
 * Inspects the extended header signature of a candidate DLL file:
 *  1 -> Native OS/2 DLL ('LX', 'LE', or 'NE')
 *  2 -> Win32/Wine Subsystem Stub DLL ('PE')
 *  0 -> Invalid or unreadable binary
 */
static int inspect_dll_binary_type(const char* full_path) {
    FILE* f = fopen(full_path, "rb");
    if (!f) return 0;

    IMAGE_DOS_HEADER dos_hdr;
    uint8_t sig[2] = {0};

    if (fread(&dos_hdr, sizeof(IMAGE_DOS_HEADER), 1, f) != 1 || dos_hdr.e_magic != 0x5A4D) {
        fclose(f);
        return 0;
    }

    if (fseek(f, dos_hdr.e_lfanew, SEEK_SET) != 0 || fread(sig, 1, 2, f) != 2) {
        fclose(f);
        return 0;
    }

    fclose(f);

    if ((sig[0] == 'L' && sig[1] == 'X') ||
        (sig[0] == 'L' && sig[1] == 'E') ||
        (sig[0] == 'N' && sig[1] == 'E')) {
        return 1; /* Native OS/2 Subroutine DLL */
        }

        if (sig[0] == 'P' && sig[1] == 'E') {
            return 2; /* Win32/Wine Subsystem DLL */
        }

        return 0;
}

/*
 * Resolves and loads an OS/2 DLL (Win32 stub OR native LX/NE subroutine DLL)
 * strictly following the search order defined in g_os2_config_sys.libpath.
 */
HMODULE wineos2_load_os2_module(const char* mod_name, int fallback_to_doscalls) {
    char clean_name[256];
    char dll_filename[260];
    char libpath_copy[4096];
    char full_candidate[MAX_PATH];
    HMODULE hMod = NULL;

    if (!mod_name || mod_name[0] == '\0') {
        return fallback_to_doscalls ? LoadLibraryA("DOSCALLS.DLL") : NULL;
    }

    /* Strip any existing .DLL extension and normalize */
    lstrcpynA(clean_name, mod_name, sizeof(clean_name));
    char* dot = strchr(clean_name, '.');
    if (dot) *dot = '\0';

    /* Fast path: if already loaded as a native OS/2 module, nothing more to do */
    if (wineos2_native_find_module(clean_name) != NULL) {
        return NULL;
    }

    snprintf(dll_filename, sizeof(dll_filename), "%s.DLL", clean_name);

    /* 1. Search sequentially across all directories in g_os2_config_sys.libpath */
    lstrcpynA(libpath_copy, g_os2_config_sys.libpath, sizeof(libpath_copy));

    char* context = NULL;
    char* token = strtok_s(libpath_copy, ";", &context);
    while (token != NULL) {
        while (*token == ' ' || *token == '\t') token++;

        size_t tlen = strlen(token);
        while (tlen > 0 && (token[tlen - 1] == ' ' || token[tlen - 1] == '\t' || token[tlen - 1] == '\\')) {
            token[--tlen] = '\0';
        }

        if (tlen > 0) {
            if (strcmp(token, ".") == 0) {
                char cur_dir[MAX_PATH];
                if (GetCurrentDirectoryA(sizeof(cur_dir), cur_dir) > 0) {
                    snprintf(full_candidate, sizeof(full_candidate), "%s\\%s", cur_dir, dll_filename);
                } else {
                    snprintf(full_candidate, sizeof(full_candidate), ".\\%s", dll_filename);
                }
            } else {
                snprintf(full_candidate, sizeof(full_candidate), "%s\\%s", token, dll_filename);
            }

            if (GetFileAttributesA(full_candidate) != INVALID_FILE_ATTRIBUTES) {
                int bin_type = inspect_dll_binary_type(full_candidate);

                if (bin_type == 1) {
                    /* Native OS/2 LX/NE DLL */
                    if (wineos2_native_load_dll(clean_name, full_candidate) != NULL) {
                        printf("[LIBPATH Loader] Loaded Native OS/2 DLL '%s' -> '%s'\n", clean_name, full_candidate);
                        return NULL; /* Handled natively, no Win32 HMODULE needed */
                    }
                } else if (bin_type == 2) {
                    /* Win32/Wine Stub DLL */
                    hMod = LoadLibraryA(full_candidate);
                    if (hMod) {
                        printf("[LIBPATH Loader] Loaded Wine Subsystem DLL '%s' -> '%s'\n", clean_name, full_candidate);
                        return hMod;
                    }
                }
            }
        }
        token = strtok_s(NULL, ";", &context);
    }

    /* 2. Fallback to standard Win32/Wine module search (e.g. syswow64) */
    hMod = LoadLibraryA(dll_filename);
    if (hMod) {
        printf("[LIBPATH Loader] Resolved '%s' via Wine system path (%s)\n", clean_name, dll_filename);
        return hMod;
    }

    /* 3. Optional fallback to DOSCALLS.DLL for unimplemented OS/2 helper modules */
    if (fallback_to_doscalls) {
        printf("[LIBPATH Loader] Module '%s' not found, routing to DOSCALLS.DLL\n", clean_name);
        return LoadLibraryA("DOSCALLS.DLL");
    }

    return NULL;
}

static HANDLE g_protshell_job  = NULL;
static HANDLE g_protshell_proc = NULL;

int wineos2_start_protshell_decoy(void) {
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli;
    char cmd_line[1024];
    const char *target = g_os2_config_sys.protshell[0]
    ? g_os2_config_sys.protshell
    : "pmshell.exe";

    if (g_protshell_proc) return 1;

    /* Job Object garante que o kernel fecha o pmshell assim que wineos2.exe sair */
    g_protshell_job = CreateJobObjectA(NULL, NULL);
    if (g_protshell_job) {
        memset(&jeli, 0, sizeof(jeli));
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g_protshell_job, JobObjectExtendedLimitInformation,
                                &jeli, sizeof(jeli));
    }

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    snprintf(cmd_line, sizeof(cmd_line), "\"%s\"", target);
    if (!CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE,
        CREATE_SUSPENDED | CREATE_NO_WINDOW,
        NULL, NULL, &si, &pi)) {
        /* Fallback caso C:\OS2\PMSHELL.EXE ainda não exista no disco virtual */
        strcpy(cmd_line, "pmshell.exe");
    if (!CreateProcessA(NULL, cmd_line, NULL, NULL, FALSE,
        CREATE_SUSPENDED | CREATE_NO_WINDOW,
        NULL, NULL, &si, &pi)) {
        if (g_protshell_job) {
            CloseHandle(g_protshell_job);
            g_protshell_job = NULL;
        }
        printf("[PROTSHELL] Could not launch decoy '%s'.\n", target);
    return 0;
        }
        }

        if (g_protshell_job) {
            AssignProcessToJobObject(g_protshell_job, pi.hProcess);
        }

        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        g_protshell_proc = pi.hProcess;

        printf("[PROTSHELL] Decoy active (PID=%lu) -> '%s'\n",
               (unsigned long)pi.dwProcessId, cmd_line);
        fflush(stdout);
        return 1;
}

void wineos2_stop_protshell_decoy(void) {
    if (g_protshell_proc) {
        TerminateProcess(g_protshell_proc, 0);
        WaitForSingleObject(g_protshell_proc, 1000);
        CloseHandle(g_protshell_proc);
        g_protshell_proc = NULL;
    }
    if (g_protshell_job) {
        CloseHandle(g_protshell_job);
        g_protshell_job = NULL;
    }
}

__declspec(dllexport) uint32_t CDECL wineos2_get_primary_codepage(void) {
    return g_os2_config_sys.codepage_primary ? g_os2_config_sys.codepage_primary : 850;
}

__declspec(dllexport) uint32_t CDECL wineos2_get_secondary_codepage(void) {
    return g_os2_config_sys.codepage_secondary ? g_os2_config_sys.codepage_secondary : 437;
}
