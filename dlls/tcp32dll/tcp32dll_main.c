/*
 *  tcp32dll_main.c - OS/2 TCP32DLL Subsystem over Winsock2
 *  Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

static void ensure_winsock_init(void) {
    static BOOL initialized = FALSE;
    if (!initialized) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
            initialized = TRUE;
        }
    }
}

/* =========================================================================
 * CORE IMPLEMENTATIONS
 * ========================================================================= */

uint32_t CDECL os2_tcp32_lswap(uint32_t val) {
    return ((val & 0x000000FFU) << 24) |
           ((val & 0x0000FF00U) << 8)  |
           ((val & 0x00FF0000U) >> 8)  |
           ((val & 0xFF000000U) >> 24);
}

uint16_t CDECL os2_tcp32_bswap(uint16_t val) {
    return (uint16_t)(((val & 0x00FFU) << 8) | ((val & 0xFF00U) >> 8));
}

uint32_t CDECL os2_tcp32_inet_addr(const char* cp) {
    ensure_winsock_init();
    if (!cp) return INADDR_NONE;
    return (uint32_t)inet_addr(cp);
}

struct hostent* CDECL os2_tcp32_gethostbyname(const char* name) {
    ensure_winsock_init();
    if (!name) return NULL;
    /* Note: struct hostent from Winsock 32-bit is binary compatible with 32-bits OS/2 */
    return gethostbyname(name);
}

int CDECL os2_tcp32_gethostname(char* name, int namelen) {
    ensure_winsock_init();
    if (!name || namelen <= 0) return -1;
    return gethostname(name, namelen);
}

/* =========================================================================
 * 32-BIT LX THUNKS (_System Calling Convention)
 * ========================================================================= */

uint32_t os2_Tcp32_lswap(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_tcp32_lswap(args[0]);
}

uint32_t os2_Tcp32_bswap(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_tcp32_bswap((uint16_t)(args[0] & 0xFFFF));
}

uint32_t os2_Tcp32_inet_addr(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_tcp32_inet_addr((const char *)(uintptr_t)args[0]);
}

uint32_t os2_Tcp32_gethostbyname(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)(uintptr_t)os2_tcp32_gethostbyname((const char *)(uintptr_t)args[0]);
}

uint32_t os2_Tcp32_gethostname(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_tcp32_gethostname((char *)(uintptr_t)args[0], (int)args[1]);
}

/* =========================================================================
 * DLL BOOTSTRAP
 * ========================================================================= */

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        HMODULE hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        PFN_wineos2_register_syscall32 pfnRegister32 =
            (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("TCP32DLL", 3,  "LSWAP",         os2_Tcp32_lswap);
        pfnRegister32("TCP32DLL", 4,  "BSWAP",         os2_Tcp32_bswap);
        pfnRegister32("TCP32DLL", 5,  "INET_ADDR",     os2_Tcp32_inet_addr);
        pfnRegister32("TCP32DLL", 11, "GETHOSTBYNAME", os2_Tcp32_gethostbyname);
        pfnRegister32("TCP32DLL", 44, "GETHOSTNAME",   os2_Tcp32_gethostname);

        printf("[TCP32DLL] OS/2 TCP/IP Resolver Subsystem initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
