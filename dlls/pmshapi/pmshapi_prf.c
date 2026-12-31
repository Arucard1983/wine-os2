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

#define MAX_CUSTOM_PROFILES   32
#define CUSTOM_HINI_BASE      0x10000100U
#define WINEOS2_REG_PROFILES  "Software\\Wine\\WineOS2\\Profiles"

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

typedef struct {
    BOOL in_use;
    char subkey[256];
} CUSTOM_PROFILE_SLOT;

static CUSTOM_PROFILE_SLOT g_custom_profiles[MAX_CUSTOM_PROFILES] = {0};

static void extract_ini_basename(const char *pszFileName, char *out_name, size_t out_size) {
    const char *p = pszFileName;
    const char *last_sep = NULL;
    while (*p) {
        if (*p == '\\' || *p == '/' || *p == ':') last_sep = p;
        p++;
    }
    lstrcpynA(out_name, last_sep ? (last_sep + 1) : pszFileName, (int)out_size);
    if (out_name[0] == '\0') {
        lstrcpynA(out_name, "DEFAULT.INI", (int)out_size);
    }
}

/* HINI_USERPROFILE = -1 (0xFFFFFFFF), HINI_SYSTEMPROFILE = -2 (0xFFFFFFFE) */
static HKEY build_profile_target(ULONG hini, const char *pszApp, char *out_key, size_t out_size) {
    HKEY root = HKEY_CURRENT_USER;
    const char *base_subkey = WINEOS2_REG_USER_PROFILE;

    if (hini == 0xFFFFFFFEU) {
        root = g_hives[1].root;
        base_subkey = g_hives[1].subkey;
    } else if (hini >= CUSTOM_HINI_BASE && hini < CUSTOM_HINI_BASE + MAX_CUSTOM_PROFILES) {
        uint32_t idx = hini - CUSTOM_HINI_BASE;
        if (g_custom_profiles[idx].in_use) {
            root = HKEY_CURRENT_USER;
            base_subkey = g_custom_profiles[idx].subkey;
        }
    }

    if (pszApp && pszApp[0] != '\0') {
        snprintf(out_key, out_size, "%s\\%s", base_subkey, pszApp);
    } else {
        snprintf(out_key, out_size, "%s", base_subkey);
    }
    return root;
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

/* PrfOpenProfile (32-bit #114 / 16-bit #32) */
ULONG CDECL os2_PrfOpenProfile(ULONG hab, const char *pszFileName) {
    char basename[128];
    if (!pszFileName || pszFileName[0] == '\0') return 0;

    extract_ini_basename(pszFileName, basename, sizeof(basename));

    for (uint32_t i = 0; i < MAX_CUSTOM_PROFILES; i++) {
        if (!g_custom_profiles[i].in_use) {
            g_custom_profiles[i].in_use = TRUE;
            snprintf(g_custom_profiles[i].subkey, sizeof(g_custom_profiles[i].subkey),
                     "%s\\%s", WINEOS2_REG_PROFILES, basename);
            printf("[PmShApi] PrfOpenProfile('%s') -> hini=0x%08X\n",
                   pszFileName, CUSTOM_HINI_BASE + i);
            fflush(stdout);
            return CUSTOM_HINI_BASE + i;
        }
    }
    return 0;
}

/* PrfCloseProfile (32-bit #102 / 16-bit #31) */
BOOL32 CDECL os2_PrfCloseProfile(ULONG hini) {
    if (hini == 0xFFFFFFFFU || hini == 0xFFFFFFFEU) return TRUE;
    if (hini >= CUSTOM_HINI_BASE && hini < CUSTOM_HINI_BASE + MAX_CUSTOM_PROFILES) {
        uint32_t idx = hini - CUSTOM_HINI_BASE;
        g_custom_profiles[idx].in_use = FALSE;
        g_custom_profiles[idx].subkey[0] = '\0';
        return TRUE;
    }
    return FALSE;
}

/* PrfQueryProfileSize (32-bit #119 / 16-bit #36) */
BOOL32 CDECL os2_PrfQueryProfileSize(ULONG hini, const char *pszApp, const char *pszKey, PULONG pulReqLen) {
    char subkey[512];
    HKEY hRoot, hKey;
    DWORD type = 0, size = 0;
    LONG res;

    if (!pulReqLen) return FALSE;
    *pulReqLen = 0;

    hRoot = build_profile_target(hini, pszApp, subkey, sizeof(subkey));
    if (RegOpenKeyExA(hRoot, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return FALSE;
    }

    if (pszKey) {
        res = RegQueryValueExA(hKey, pszKey, NULL, &type, NULL, &size);
        RegCloseKey(hKey);
        if (res == ERROR_SUCCESS) {
            *pulReqLen = (ULONG)size;
            return TRUE;
        }
        return FALSE;
    }

    /* If pszKey == NULL, return the necessary size to handle all keys */
    DWORD num_values = 0, max_name_len = 0;
    if (RegQueryInfoKeyA(hKey, NULL, NULL, NULL, NULL, NULL, NULL,
        &num_values, &max_name_len, NULL, NULL, NULL) == ERROR_SUCCESS) {
        *pulReqLen = (num_values * (max_name_len + 1)) + 1;
    RegCloseKey(hKey);
    return TRUE;
        }
        RegCloseKey(hKey);
        return FALSE;
}


/* PrfQueryProfileInt (#114) */
LONG CDECL os2_PrfQueryProfileInt(ULONG hini, const char *pszApp, const char *pszKey, LONG sDefault) {
    char buf[64];
    char def_str[32];
    if (!pszApp || !pszKey) return sDefault;
    snprintf(def_str, sizeof(def_str), "%ld", sDefault);
    os2_PrfQueryProfileString(hini, pszApp, pszKey, def_str, buf, sizeof(buf));
    return (LONG)strtol(buf, NULL, 10);
}

/* WinStartApp (#119) */
ULONG CDECL os2_WinStartApp(ULONG hwndNotify, PVOID pDetails, const char *pszParams,
                            PVOID Reserved, ULONG fbOptions) {
    (void)hwndNotify; (void)pDetails; (void)pszParams; (void)Reserved; (void)fbOptions;
    return 0x00004001U; /* Dummy HAPP */
}

/* WinAddSwitchEntry (#120) */
ULONG CDECL os2_WinAddSwitchEntry(PVOID pswctl) {
    (void)pswctl;
    return 0x00002001U; /* Dummy HSWITCH */
}

/* WinRemoveSwitchEntry (#129) */
ULONG CDECL os2_WinRemoveSwitchEntry(ULONG hswitch) {
    (void)hswitch;
    return 0; /* 0 = sucesso (OK) no OS/2 */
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

uint32_t CDECL os2_Prf32OpenProfile(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfOpenProfile(args[0], (const char *)(uintptr_t)args[1]);
}

uint32_t CDECL os2_Prf32CloseProfile(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfCloseProfile(args[0]);
}

uint32_t CDECL os2_Prf32QueryProfileSize(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfQueryProfileSize(
        args[0],
        (const char *)(uintptr_t)args[1],
                                             (const char *)(uintptr_t)args[2],
                                             (PULONG)(uintptr_t)args[3]
    );
}

uint32_t CDECL os2_Prf32QueryProfileInt(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_PrfQueryProfileInt(
        args[0],
        (const char *)(uintptr_t)args[1],
        (const char *)(uintptr_t)args[2],
        (LONG)args[3]
    );
}

uint32_t CDECL os2_Win32StartApp(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinStartApp(
        args[0],
        (PVOID)(uintptr_t)args[1],
        (const char *)(uintptr_t)args[2],
        (PVOID)(uintptr_t)args[3],
        args[4]
    );
}

uint32_t CDECL os2_Win32AddSwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return (uint32_t)os2_WinAddSwitchEntry((PVOID)(uintptr_t)args[0]);
}

uint32_t CDECL os2_Win32RemoveSwitchEntry(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    (void)args[0]; /* hswitch */
    return 0;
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

/* Prf16OpenProfile (Ord 32) -> 8 bytes: (HAB hab, PSZ pszFileName) */
uint32_t CDECL os2_Prf16OpenProfile(CPU286_Context *ctx) {
    uint32_t hab     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t fn_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fn_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    const char *psz  = (fn_sel || fn_off) ? (const char *)mode16to32(fn_sel, fn_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_PrfOpenProfile(hab, psz));
}

/* Prf16CloseProfile (Ord 31) -> 4 bytes: (HINI hini) */
uint16_t CDECL os2_Prf16CloseProfile(CPU286_Context *ctx) {
    uint32_t hini = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return os2_PrfCloseProfile(hini) ? 1 : 0;
}

/* Prf16QueryProfileSize (Ord 36) -> 16 bytes: (HINI hini, PSZ pszApp, PSZ pszKey, PUSHORT pulReqLen) */
uint16_t CDECL os2_Prf16QueryProfileSize(CPU286_Context *ctx) {
    uint32_t hini    = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t app_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t app_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t key_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t key_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t len_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t len_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;
    uint16_t   *pLen16 = (len_sel || len_off) ? (uint16_t *)mode16to32(len_sel, len_off)   : NULL;
    if (!pLen16) return 0;

    ULONG len32 = 0;
    BOOL32 rc = os2_PrfQueryProfileSize(hini, pszApp, pszKey, &len32);
    *pLen16 = (uint16_t)len32;
    return rc ? 1 : 0;
}

/* Prf16QueryProfileInt (Ord 35) -> 14 bytes:
 * SHORT APIENTRY PrfQueryProfileInt(HINI hini, PSZ pszApp, PSZ pszKey, SHORT sDefault) */
uint16_t CDECL os2_Prf16QueryProfileInt(CPU286_Context *ctx) {
    uint32_t hini     = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t app_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t app_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t key_sel  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t key_off  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    int16_t  sDefault = *(int16_t  *)mode16to32(ctx->ss, ctx->sp + 0);

    const char *pszApp = (app_sel || app_off) ? (const char *)mode16to32(app_sel, app_off) : NULL;
    const char *pszKey = (key_sel || key_off) ? (const char *)mode16to32(key_sel, key_off) : NULL;

    return (uint16_t)os2_PrfQueryProfileInt(hini, pszApp, pszKey, (LONG)sDefault);
}

/* Win16StartApp (Ord 20) -> 18 bytes:
 * HAPP APIENTRY WinStartApp(HWND hwndNotify, PPROGDETAILS pDetails, PSZ pszParams, PVOID Reserved, USHORT fbOptions) */
uint32_t CDECL os2_Win16StartApp(CPU286_Context *ctx) {
    uint32_t hwndNotify = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 14);
    uint16_t det_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 12);
    uint16_t det_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 10);
    uint16_t prm_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t prm_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t res_sel    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t res_off    = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t fbOptions  = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);

    PVOID pDetails        = (det_sel || det_off) ? mode16to32(det_sel, det_off)               : NULL;
    const char *pszParams = (prm_sel || prm_off) ? (const char *)mode16to32(prm_sel, prm_off) : NULL;
    PVOID Reserved        = (res_sel || res_off) ? mode16to32(res_sel, res_off)               : NULL;

    return cpu286_ret32(ctx, (uint32_t)os2_WinStartApp(hwndNotify, pDetails, pszParams, Reserved, (ULONG)fbOptions));
}

/* Win16AddSwitchEntry (Ord 10) -> 4 bytes:
 * HSWITCH APIENTRY WinAddSwitchEntry(PSWCNTRL pswctl) */
uint32_t CDECL os2_Win16AddSwitchEntry(CPU286_Context *ctx) {
    uint16_t sw_sel = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t sw_off = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
    PVOID pswctl    = (sw_sel || sw_off) ? mode16to32(sw_sel, sw_off) : NULL;
    return cpu286_ret32(ctx, (uint32_t)os2_WinAddSwitchEntry(pswctl));
}

/* Win16RemoveSwitchEntry (Ord 18) -> 4 bytes:
 * USHORT APIENTRY WinRemoveSwitchEntry(HSWITCH hswitch) */
uint16_t CDECL os2_Win16RemoveSwitchEntry(CPU286_Context *ctx) {
    uint32_t hswitch = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 0);
    return (uint16_t)os2_WinRemoveSwitchEntry(hswitch);
}
