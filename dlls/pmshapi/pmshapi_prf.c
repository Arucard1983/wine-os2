/*
 *  pmshapi_prf.c - OS/2 32-bit Profile APIs backed by WineOS2 Registry
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

#define WINEOS2_REG_USER_PROFILE "Software\\Wine\\WineOS2\\UserProfile"
#define WINEOS2_REG_SYS_PROFILE  "Software\\Wine\\WineOS2\\SystemProfile"

/* HINI_USERPROFILE = -1 (0xFFFFFFFF), HINI_SYSTEMPROFILE = -2 (0xFFFFFFFE) */
static void build_profile_subkey(ULONG hini, const char *pszApp, char *out_key, size_t out_size) {
    const char *root = (hini == 0xFFFFFFFEU) ? WINEOS2_REG_SYS_PROFILE : WINEOS2_REG_USER_PROFILE;
    if (pszApp && pszApp[0] != '\0') {
        snprintf(out_key, out_size, "%s\\%s", root, pszApp);
    } else {
        snprintf(out_key, out_size, "%s", root);
    }
}

ULONG CDECL os2_PrfQueryProfileString(ULONG hini, const char *pszApp, const char *pszKey,
                                      const char *pszDefault, char *pBuffer, ULONG cchBufferMax) {
    char subkey[512];
    HKEY hKey;
    DWORD type = 0;
    DWORD size;
    const char *fallback = pszDefault ? pszDefault : "";

    if (!pBuffer || cchBufferMax == 0) return 0;

    build_profile_subkey(hini, pszApp, subkey, sizeof(subkey));

    if (pszKey && RegOpenKeyExA(HKEY_LOCAL_MACHINE, subkey, 0,
                                KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        size = (DWORD)cchBufferMax;
        LONG res = RegQueryValueExA(hKey, pszKey, NULL, &type, (LPBYTE)pBuffer, &size);
        RegCloseKey(hKey);

        if (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
            pBuffer[cchBufferMax - 1] = '\0';
            return (ULONG)(strlen(pBuffer) + 1);
        }
    }

    lstrcpynA(pBuffer, fallback, (int)cchBufferMax);
    return (ULONG)(strlen(pBuffer) + 1);
}

BOOL32 CDECL os2_PrfWriteProfileString(ULONG hini, const char *pszApp, const char *pszKey,
                                       const char *pszData) {
    char subkey[512];
    HKEY hKey;
    LONG res;

    if (!pszApp || pszApp[0] == '\0') return FALSE;

    build_profile_subkey(hini, pszApp, subkey, sizeof(subkey));

    if (!pszKey) {
        /* Em OS/2, pszKey == NULL apaga a secção inteira da aplicação */
        res = RegDeleteKeyExA(HKEY_LOCAL_MACHINE, subkey, KEY_WOW64_64KEY, 0);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE | KEY_WOW64_64KEY, NULL, &hKey, NULL) != ERROR_SUCCESS) {
        return FALSE;
    }

    if (!pszData) {
        /* Em OS/2, pszData == NULL apaga apenas a chave pszKey */
        res = RegDeleteValueA(hKey, pszKey);
        RegCloseKey(hKey);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    res = RegSetValueExA(hKey, pszKey, 0, REG_SZ,
                         (const BYTE *)pszData, (DWORD)strlen(pszData) + 1);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS) ? TRUE : FALSE;
}

BOOL32 CDECL os2_PrfQueryProfileData(ULONG hini, const char *pszApp, const char *pszKey,
                                     PVOID pBuffer, PULONG pulBufferLength) {
    char subkey[512];
    HKEY hKey;
    DWORD type = 0;
    DWORD size;
    LONG res;

    if (!pszApp || !pszKey || !pulBufferLength) return FALSE;

    build_profile_subkey(hini, pszApp, subkey, sizeof(subkey));

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, subkey, 0,
                      KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        *pulBufferLength = 0;
        return FALSE;
    }

    size = pBuffer ? (DWORD)(*pulBufferLength) : 0;
    res = RegQueryValueExA(hKey, pszKey, NULL, &type, (LPBYTE)pBuffer, &size);
    RegCloseKey(hKey);

    if (res == ERROR_SUCCESS && type == REG_BINARY) {
        *pulBufferLength = (ULONG)size;
        return TRUE;
    }

    if (res == ERROR_MORE_DATA && type == REG_BINARY) {
        *pulBufferLength = (ULONG)size;
    } else {
        *pulBufferLength = 0;
    }
    return FALSE;
}

BOOL32 CDECL os2_PrfWriteProfileData(ULONG hini, const char *pszApp, const char *pszKey,
                                     PVOID pData, ULONG cchDataLen) {
    char subkey[512];
    HKEY hKey;
    LONG res;

    if (!pszApp || pszApp[0] == '\0') return FALSE;

    build_profile_subkey(hini, pszApp, subkey, sizeof(subkey));

    if (!pszKey) {
        res = RegDeleteKeyExA(HKEY_LOCAL_MACHINE, subkey, KEY_WOW64_64KEY, 0);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE | KEY_WOW64_64KEY, NULL, &hKey, NULL) != ERROR_SUCCESS) {
        return FALSE;
    }

    if (!pData || cchDataLen == 0) {
        res = RegDeleteValueA(hKey, pszKey);
        RegCloseKey(hKey);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    res = RegSetValueExA(hKey, pszKey, 0, REG_BINARY,
                         (const BYTE *)pData, (DWORD)cchDataLen);
    RegCloseKey(hKey);
    return (res == ERROR_SUCCESS) ? TRUE : FALSE;
}

uint32_t CDECL os2_Prf32QueryProfileString(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfQueryProfileString(
        args[0],                          /* hini */
        (const char *)(uintptr_t)args[1], /* pszApp */
        (const char *)(uintptr_t)args[2], /* pszKey */
        (const char *)(uintptr_t)args[3], /* pszDefault */
        (char *)(uintptr_t)args[4],       /* pBuffer */
        args[5]                           /* cchBufferMax */
    );
}

uint32_t CDECL os2_Prf32WriteProfileString(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfWriteProfileString(
        args[0],                          /* hini */
        (const char *)(uintptr_t)args[1], /* pszApp */
        (const char *)(uintptr_t)args[2], /* pszKey */
        (const char *)(uintptr_t)args[3]  /* pszData */
    );
}

uint32_t CDECL os2_Prf32QueryProfileData(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfQueryProfileData(
        args[0],                          /* hini */
        (const char *)(uintptr_t)args[1], /* pszApp */
        (const char *)(uintptr_t)args[2], /* pszKey */
        (PVOID)(uintptr_t)args[3],        /* pBuffer */
        (PULONG)(uintptr_t)args[4]        /* pulBufferLength */
    );
}

uint32_t CDECL os2_Prf32WriteProfileData(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfWriteProfileData(
        args[0],                          /* hini */
        (const char *)(uintptr_t)args[1], /* pszApp */
        (const char *)(uintptr_t)args[2], /* pszKey */
        (PVOID)(uintptr_t)args[3],        /* pData */
        args[4]                           /* cchDataLen */
    );
}

