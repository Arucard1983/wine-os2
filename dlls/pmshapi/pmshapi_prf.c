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
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"


#define WINEOS2_REG_USER_PROFILE "Software\\Wine\\WineOS2\\OS2.INI"
#define WINEOS2_REG_SYS_PROFILE  "Software\\Wine\\WineOS2\\OS2SYS.INI"

/* Hive descriptor table for the Extra Keys Inspector */
typedef struct {
    const char* label;
    HKEY        root;
    const char* subkey;
} REG_HIVE_TARGET;

static const REG_HIVE_TARGET g_hives[] = {
    { "HKCU\\...\\OS2.INI (User Profile)",  HKEY_CURRENT_USER,  WINEOS2_REG_USER_PROFILE },
    { "HKLM\\...\\OS2SYS.INI (System INI)", HKEY_LOCAL_MACHINE, WINEOS2_REG_SYS_PROFILE  }
};

/* HINI_USERPROFILE = -1 (0xFFFFFFFF), HINI_SYSTEMPROFILE = -2 (0xFFFFFFFE) */
static HKEY build_profile_target(ULONG hini, const char *pszApp, char *out_key, size_t out_size) {
    const REG_HIVE_TARGET *target = (hini == 0xFFFFFFFEU) ? &g_hives[1] : &g_hives[0];

    if (pszApp && pszApp[0] != '\0') {
        snprintf(out_key, out_size, "%s\\%s", target->subkey, pszApp);
    } else {
        snprintf(out_key, out_size, "%s", target->subkey);
    }
    return target->root;
}
/* =========================================================================
 * NATIVE CORE FUNCTIONS (32-BIT CDECL)
 * ========================================================================= */

ULONG CDECL os2_PrfQueryProfileString(ULONG hini, const char *pszApp, const char *pszKey,
                                      const char *pszDefault, char *pBuffer, ULONG cchBufferMax) {
    char subkey[512];
    HKEY hRoot, hKey;
    DWORD type = 0;
    DWORD size;
    const char *fallback = pszDefault ? pszDefault : "";

    if (!pBuffer || cchBufferMax == 0) return 0;

    hRoot = build_profile_target(hini, pszApp, subkey, sizeof(subkey));

    if (pszKey && RegOpenKeyExA(hRoot, subkey, 0,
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
    HKEY hRoot, hKey;
    LONG res;

    if (!pszApp || pszApp[0] == '\0') return FALSE;

    hRoot = build_profile_target(hini, pszApp, subkey, sizeof(subkey));

    if (!pszKey) {
        /* Em OS/2, pszKey == NULL apaga a secção inteira da aplicação */
        res = RegDeleteKeyExA(hRoot, subkey, KEY_WOW64_64KEY, 0);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    if (RegCreateKeyExA(hRoot, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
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
    HKEY hRoot, hKey;
    DWORD type = 0;
    DWORD size;
    LONG res;

    if (!pszApp || !pszKey || !pulBufferLength) return FALSE;

    hRoot = build_profile_target(hini, pszApp, subkey, sizeof(subkey));

    if (RegOpenKeyExA(hRoot, subkey, 0,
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
    HKEY hRoot, hKey;
    LONG res;

    if (!pszApp || pszApp[0] == '\0') return FALSE;

    hRoot = build_profile_target(hini, pszApp, subkey, sizeof(subkey));

    if (!pszKey) {
        res = RegDeleteKeyExA(hRoot, subkey, KEY_WOW64_64KEY, 0);
        return (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND) ? TRUE : FALSE;
    }

    if (RegCreateKeyExA(hRoot, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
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

/* =========================================================================
 * 32-BIT LX THUNKS (CPU386_STATE)
 * ========================================================================= */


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

/* =========================================================================
 * 16-BIT NE THUNKS (CPU286_Context - Pascal Calling Convention)
 * ========================================================================= */

/*
 * Prf16QueryProfileString (Ordinal 33 em PMSHAPI 16-bit)
 * USHORT APIENTRY PrfQueryProfileString(HINI hini, PSZ pszApp, PSZ pszKey,
 *                                       PSZ pszDefault, PVOID pBuffer, USHORT cchBufferMax)
 * Stack: hini(4) + pszApp(4) + pszKey(4) + pszDefault(4) + pBuffer(4) + cchBufferMax(2) = 22 bytes
 */
uint16_t CDECL os2_Prf16QueryProfileString(CPU286_Context *ctx) {
    uint32_t hini         = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 18);
    uint16_t app_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t app_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t key_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t key_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t def_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t def_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t buf_sel      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t buf_off      = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cchBufferMax = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp     = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey     = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;
    const char *pszDefault = (def_sel || def_off) ? (const char *)mode16to32(def_sel, def_off) : NULL;
    char       *pBuffer    = (buf_sel || buf_off) ? (char *)mode16to32(buf_sel, buf_off)       : NULL;

    return (uint16_t)os2_PrfQueryProfileString(hini, pszApp, pszKey, pszDefault, pBuffer, (ULONG)cchBufferMax);
}

/*
 * Prf16WriteProfileString (Ordinal 34 em PMSHAPI 16-bit)
 * BOOL APIENTRY PrfWriteProfileString(HINI hini, PSZ pszApp, PSZ pszKey, PSZ pszData)
 * Stack: hini(4) + pszApp(4) + pszKey(4) + pszData(4) = 16 bytes
 */
uint16_t CDECL os2_Prf16WriteProfileString(CPU286_Context *ctx) {
    uint32_t hini    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t app_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t app_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t key_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t key_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t dat_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t dat_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp  = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey  = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;
    const char *pszData = (dat_sel || dat_off) ? (const char *)mode16to32(dat_sel, dat_off) : NULL;

    return os2_PrfWriteProfileString(hini, pszApp, pszKey, pszData) ? 1 : 0;
}

/*
 * Prf16QueryProfileData (Ordinal 37 em PMSHAPI 16-bit)
 * BOOL APIENTRY PrfQueryProfileData(HINI hini, PSZ pszApp, PSZ pszKey, PVOID pBuffer, PUSHORT pulBufferLength)
 * Note: In 16-bit buffer sizer is PUSHORT (16-bit), but 32-bit core expect PULONG!
 * Pilha: hini(4) + pszApp(4) + pszKey(4) + pBuffer(4) + pulBufferLength(4) = 20 bytes
 */
uint16_t CDECL os2_Prf16QueryProfileData(CPU286_Context *ctx) {
    uint32_t hini    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 16);
    uint16_t app_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t app_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t key_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t key_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t buf_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t buf_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t len_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t len_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp  = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey  = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;
    PVOID       pBuffer = (buf_sel || buf_off) ? mode16to32(buf_sel, buf_off)               : NULL;
    uint16_t   *pLen16  = (len_sel || len_off) ? (uint16_t *)mode16to32(len_sel, len_off)   : NULL;

    if (!pLen16) return 0;

    ULONG len32 = (ULONG)(*pLen16);
    BOOL32 rc = os2_PrfQueryProfileData(hini, pszApp, pszKey, pBuffer, &len32);
    *pLen16 = (uint16_t)len32;

    return rc ? 1 : 0;
}

/*
 * Prf16WriteProfileData (Ordinal 38 at PMSHAPI 16-bit)
 * BOOL APIENTRY PrfWriteProfileData(HINI hini, PSZ pszApp, PSZ pszKey, PVOID pData, USHORT cchDataLen)
 * Stack: hini(4) + pszApp(4) + pszKey(4) + pData(4) + cchDataLen(2) = 18 bytes
 */
uint16_t CDECL os2_Prf16WriteProfileData(CPU286_Context *ctx) {
    uint32_t hini       = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t app_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t app_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t key_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t key_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t dat_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t dat_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cchDataLen = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;
    PVOID       pData  = (dat_sel || dat_off) ? mode16to32(dat_sel, dat_off)               : NULL;

    return os2_PrfWriteProfileData(hini, pszApp, pszKey, pData, (ULONG)cchDataLen) ? 1 : 0;
}
