/*
 *  so32dll_main.c - OS/2 SO32DLL Sockets Subsystem over Winsock2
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

/* Specific constants on TCP/IP from OS/2 */
#define OS2_FIONBIO         0x667E
#define OS2_SOCBASEERR      10000
#define OS2_SOCEWOULDBLOCK  (OS2_SOCBASEERR + 35)

static int g_last_os2_errno = 0;

static void ensure_winsock_init(void) {
    static BOOL initialized = FALSE;
    if (!initialized) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
            initialized = TRUE;
        }
    }
}

static void update_os2_errno(void) {
    int wsa_err = WSAGetLastError();
    if (wsa_err == 0) {
        g_last_os2_errno = 0;
    } else if (wsa_err == WSAEWOULDBLOCK) {
        g_last_os2_errno = OS2_SOCEWOULDBLOCK;
    } else {
        /* Winsock WSABASEERR (10000) is the same of OS/2 SOCBASEERR */
        g_last_os2_errno = wsa_err;
    }
}

/* =========================================================================
 * CORE IMPLEMENTATIONS
 * ========================================================================= */

int CDECL os2_so32_sock_init(void) {
    ensure_winsock_init();
    return 0;
}

int CDECL os2_so32_socket(int domain, int type, int protocol) {
    ensure_winsock_init();
    SOCKET s = socket(domain, type, protocol);
    if (s == INVALID_SOCKET) {
        update_os2_errno();
        return -1;
    }
    return (int)s;
}

int CDECL os2_so32_bind(int s, const struct sockaddr* name, int namelen) {
    ensure_winsock_init();
    int res = bind((SOCKET)s, name, namelen);
    if (res == SOCKET_ERROR) {
        update_os2_errno();
        return -1;
    }
    return 0;
}

int CDECL os2_so32_ioctl(int s, uint32_t cmd, void* data) {
    ensure_winsock_init();
    u_long win_cmd = (u_long)cmd;

    /* Translation of FIONBIO from OS/2 (0x667E) to Winsock (0x8004667E) */
    if (cmd == OS2_FIONBIO || (cmd & 0xFFFF) == 0x667E) {
        win_cmd = FIONBIO;
    }

    int res = ioctlsocket((SOCKET)s, (long)win_cmd, (u_long*)data);
    if (res == SOCKET_ERROR) {
        update_os2_errno();
        return -1;
    }
    return 0;
}

int CDECL os2_so32_sendto(int s, const void* msg, int len, int flags, const struct sockaddr* to, int tolen) {
    ensure_winsock_init();
    int res = sendto((SOCKET)s, (const char*)msg, len, flags, to, tolen);
    if (res == SOCKET_ERROR) {
        update_os2_errno();
        return -1;
    }
    return res;
}

int CDECL os2_so32_recvfrom(int s, void* buf, int len, int flags, struct sockaddr* from, int* fromlen) {
    ensure_winsock_init();
    int res = recvfrom((SOCKET)s, (char*)buf, len, flags, from, fromlen);
    if (res == SOCKET_ERROR) {
        update_os2_errno();
        return -1;
    }
    return res;
}

int CDECL os2_so32_soclose(int s) {
    int res = closesocket((SOCKET)s);
    if (res == SOCKET_ERROR) {
        update_os2_errno();
        return -1;
    }
    return 0;
}

int CDECL os2_so32_sock_errno(void) {
    return g_last_os2_errno;
}

/* =========================================================================
 * 32-BIT LX THUNKS (_System Calling Convention)
 * ========================================================================= */

uint32_t os2_So32_bind(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_bind((int)args[0], (const struct sockaddr *)(uintptr_t)args[1], (int)args[2]);
}

uint32_t os2_So32_ioctl(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_ioctl((int)args[0], args[1], (void *)(uintptr_t)args[2]);
}

uint32_t os2_So32_recvfrom(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_recvfrom(
        (int)args[0],
        (void *)(uintptr_t)args[1],
        (int)args[2],
        (int)args[3],
        (struct sockaddr *)(uintptr_t)args[4],
        (int *)(uintptr_t)args[5]
    );
}

uint32_t os2_So32_sendto(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_sendto(
        (int)args[0],
        (const void *)(uintptr_t)args[1],
        (int)args[2],
        (int)args[3],
        (const struct sockaddr *)(uintptr_t)args[4],
        (int)args[5]
    );
}

uint32_t os2_So32_socket(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_socket((int)args[0], (int)args[1], (int)args[2]);
}

uint32_t os2_So32_soclose(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_so32_soclose((int)args[0]);
}

uint32_t os2_So32_sock_errno(CPU386_STATE *cpu) {
    (void)cpu;
    return (uint32_t)os2_so32_sock_errno();
}

uint32_t os2_So32_sock_init(CPU386_STATE *cpu) {
    (void)cpu;
    return (uint32_t)os2_so32_sock_init();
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

        pfnRegister32("SO32DLL", 2,  "BIND",       os2_So32_bind);
        pfnRegister32("SO32DLL", 8,  "IOCTL",      os2_So32_ioctl);
        pfnRegister32("SO32DLL", 11, "RECVFROM",   os2_So32_recvfrom);
        pfnRegister32("SO32DLL", 14, "SENDTO",     os2_So32_sendto);
        pfnRegister32("SO32DLL", 16, "SOCKET",     os2_So32_socket);
        pfnRegister32("SO32DLL", 17, "SOCLOSE",    os2_So32_soclose);
        pfnRegister32("SO32DLL", 20, "SOCK_ERRNO", os2_So32_sock_errno);
        pfnRegister32("SO32DLL", 26, "SOCK_INIT",  os2_So32_sock_init);

        printf("[SO32DLL] OS/2 BSD Sockets Subsystem initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
