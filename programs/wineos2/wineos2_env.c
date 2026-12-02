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

/*
 * Build the OS/2 environment (VAR=VALOR\0...\0\0)
 * from host Win32/Wine.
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

    /* Ignore first token token (wineos2.exe) */
    const char* p = full_cmd;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') p++;
        if (*p == '"') p++;
    } else {
        while (*p && *p != ' ' && *p != '\t') p++;
    }
    while (*p == ' ' || *p == '\t') p++;

    /* Extrai o nome do programa alvo */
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

    /* Nota: On OS/2, pib_pchcmd points to the beginning of program name (cmd_buf),
     * and CRT advance to first '\0' to find the arguments
     * With guard 16 bytes before cmd_buf, any read with -2(%edi)
     * will read 0x00 safely without causing Page Fault! */
    return (PCH)cmd_buf;
}


/*
 * Emulates the OS/2 environment block creation by merging Wine/Host variables
 * with the registry-defined CONFIG.SYS style constraints.
 */
int wineos2_setup_lx_environment(uint32_t* out_pib_ptr) {
    char wine_path[4096] = {0};
    char os2_path[8192] = {0};
    char system_root[512] = {0};
    HKEY hKey;

    /* 1. Fetch the existing Wine/Host active environment variables */
    GetEnvironmentVariableA("PATH", wine_path, sizeof(wine_path));
    GetEnvironmentVariableA("SystemRoot", system_root, sizeof(system_root));
    if (strlen(system_root) == 0) {
        strcpy(system_root, "C:\\WINDOWS");
    }

    /* 2. Open the WineOS2 configuration key to extract simulated CONFIG.SYS variables */
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Wine\\WineOS2\\Environment", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char reg_path[2048] = {0};
        DWORD type, size = sizeof(reg_path);

        if (RegQueryValueExA(hKey, "PATH", NULL, &type, (LPBYTE)reg_path, &size) == ERROR_SUCCESS) {
            snprintf(os2_path, sizeof(os2_path), "%s;%s", reg_path, wine_path);
        } else {
            snprintf(os2_path, sizeof(os2_path), "C:\\OS2;C:\\OS2\\SYSTEM;%s", wine_path);
        }
        RegCloseKey(hKey);
    } else {
        snprintf(os2_path, sizeof(os2_path), "C:\\OS2;C:\\OS2\\SYSTEM;%s", wine_path);
    }

    /* 3. Apply the reconstructed variables back into the active loader context memory */
    SetEnvironmentVariableA("PATH", os2_path);
    SetEnvironmentVariableA("DPATH", "C:\\OS2;C:\\OS2\\SYSTEM");
    SetEnvironmentVariableA("LIBPATH", ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM");

    {
        char comspec_path[1024];
        snprintf(comspec_path, sizeof(comspec_path), "%s\\system32\\cmd.exe", system_root);
        SetEnvironmentVariableA("COMSPEC", comspec_path);
    }

    /* 4. Allocate and populate the 32-bit Process Information Block (OS2_PIB) */
    POS2_PIB safe_pib = (POS2_PIB)VirtualAlloc(NULL, sizeof(OS2_PIB), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!safe_pib) return 0;

    PCH flat_env = build_os2_flat_env_block();
    PCH flat_cmd = build_os2_flat_cmdline();

    /* Initialize PIB with Module Handle (0x10000), Command Line and Environment Block */
    os2_pib_init(safe_pib, 0x00010000U, flat_cmd, flat_env);

    printf("[Env Loader] NT-Style OS/2 Environment Variables initialized.\n");
    printf("[Env Loader] PATH successfully joined with Wine Host environment.\n");
    printf("[Env Loader] PIB=0x%08X | Env=0x%08X | CmdLine=0x%08X ('%s')\n",
           (uint32_t)(uintptr_t)safe_pib,
           (uint32_t)(uintptr_t)flat_env,
           (uint32_t)(uintptr_t)flat_cmd,
           flat_cmd ? (char*)flat_cmd : "");
    fflush(stdout);

    *out_pib_ptr = (uint32_t)(uintptr_t)safe_pib;
    return 1;
}
