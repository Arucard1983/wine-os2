/*
 *  dos_system.c - OS/2 Environment, Vectors & System Information Subsystem
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

#define WINEOS2_REG_ENV    "Software\\Wine\\WineOS2\\Environment"
#define WINEOS2_REG_CFGSYS "Software\\Wine\\WineOS2\\Config.Sys"

/* Calling from main the virtual interrupt dispatch table */
extern OS2_IDT_ENTRY* virtual_idt;

typedef void (CDECL *PFN_wineos2_get_ne_env_info)(uint16_t* out_sel, uint16_t* out_cmd_off);

/* Internal help to read the selector and offset from 16-bit environment */
static void get_ne_env_selector_cached(uint16_t* out_sel, uint16_t* out_cmd_off) {
    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_get_ne_env_info pfnGetEnv =
    (PFN_wineos2_get_ne_env_info)GetProcAddress(hCore, "wineos2_get_ne_env_info");

    uint16_t sel = 0, cmd = 0;
    if (pfnGetEnv) {
        pfnGetEnv(&sel, &cmd);
    }
    if (out_sel)     *out_sel     = sel;
    if (out_cmd_off) *out_cmd_off = cmd;
}

/* Helper to read string values (REG_SZ or REG_EXPAND_SZ) from any WineOS2 subkey */
static BOOL read_wineos2_reg_string(const char* subkey, const char* value_name, char* out_buf, DWORD buf_size) {
    HKEY hKey;
    DWORD type = 0;
    char raw_buf[4096];
    DWORD raw_size = sizeof(raw_buf);

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS)
    {
        return FALSE;
    }

    LONG res = RegQueryValueExA(hKey, value_name, NULL, &type, (LPBYTE)raw_buf, &raw_size);
    RegCloseKey(hKey);

    if (res != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        return FALSE;
    }

    raw_buf[sizeof(raw_buf) - 1] = '\0';
    if (type == REG_EXPAND_SZ) {
        ExpandEnvironmentStringsA(raw_buf, out_buf, buf_size);
    } else {
        lstrcpynA(out_buf, raw_buf, buf_size);
    }
    return TRUE;
}

/* Helper to read DWORD or numeric string values from Config.Sys */
static DWORD read_wineos2_reg_dword(const char* subkey, const char* value_name, DWORD def_val) {
    HKEY hKey;
    DWORD type = 0, val = def_val, size = sizeof(DWORD);
    char str_buf[64];

    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS)
    {
        if (RegQueryValueExA(hKey, value_name, NULL, &type, (LPBYTE)&val, &size) == ERROR_SUCCESS && type == REG_DWORD) {
            RegCloseKey(hKey);
            return val;
        }
        size = sizeof(str_buf);
        if (RegQueryValueExA(hKey, value_name, NULL, &type, (LPBYTE)str_buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
            RegCloseKey(hKey);
            return (DWORD)strtoul(str_buf, NULL, 10);
        }
        RegCloseKey(hKey);
    }
    return def_val;
}

/* Read CODEPAGE=ppp,sss from Config.Sys (ex: "850,437") */
static void read_wineos2_reg_codepages(ULONG *out_primary, ULONG *out_secondary) {
    char buf[128];
    ULONG prim = 850, sec = 437;

    if (read_wineos2_reg_string(WINEOS2_REG_CFGSYS, "CODEPAGE", buf, sizeof(buf))) {
        unsigned int p = 0, s = 0;
        int n = sscanf(buf, "%u,%u", &p, &s);
        if (n >= 1 && p > 0) {
            prim = (ULONG)p;
            sec  = (n >= 2 && s > 0) ? (ULONG)s : prim;
        }
    }
    if (out_primary)   *out_primary   = prim;
    if (out_secondary) *out_secondary = sec;
}

/* Read COUNTRY=001,C:\OS2\SYSTEM\COUNTRY.SYS (ignore the decoy driver) */
static ULONG read_wineos2_reg_country(void) {
    char buf[512];
    if (read_wineos2_reg_string(WINEOS2_REG_CFGSYS, "COUNTRY", buf, sizeof(buf))) {
        char *comma = strchr(buf, ',');
        if (comma) *comma = '\0';
        ULONG c = (ULONG)strtoul(buf, NULL, 10);
        if (c > 0) return c;
    }
    return 1; /*Default values*/
}



/* =========================================================================
 * ENVIRONMENT, CODEPAGE & COUNTRY INFO (#226, #291, #323)
 * ========================================================================= */

#pragma pack(push, 1)
typedef struct _COUNTRYCODE {
    ULONG country;
    ULONG codepage;
} COUNTRYCODE, *PCOUNTRYCODE;

typedef struct _COUNTRYINFO {
    ULONG country;
    ULONG codepage;
    ULONG fsDateFmt;
    CHAR  szCurrency[5];
    CHAR  szThousandsSeparator[2];
    CHAR  szDecimal[2];
    CHAR  szDateSeparator[2];
    CHAR  szTimeSeparator[2];
    UCHAR fsCurrencyFmt;
    UCHAR cDecimalPlace;
    UCHAR fsTimeFmt;
    USHORT abReserved1[2];
    CHAR  szDataSeparator[2];
    USHORT abReserved2[5];
} COUNTRYINFO, *PCOUNTRYINFO;

typedef struct _OS2_DATETIME {
    UCHAR  hours;
    UCHAR  minutes;
    UCHAR  seconds;
    UCHAR  hundredths;
    UCHAR  day;
    UCHAR  month;
    USHORT year;
    SHORT  timezone;
    UCHAR  weekday;
} OS2_DATETIME, *POS2_DATETIME;
#pragma pack(pop)

/* =========================================================================
 * 32-BIT NATIVE CORES (LX Subsystem Environment and System Info)
 * ========================================================================= */

/* DosGetDateTime (#230) */
APIRET CDECL os2_DosGetDateTime(PVOID pdt) {
    if (!pdt) return 87; /* ERROR_INVALID_PARAMETER */
        SYSTEMTIME st;
    GetLocalTime(&st);

    POS2_DATETIME dt = (POS2_DATETIME)pdt;
    dt->hours      = (UCHAR)st.wHour;
    dt->minutes    = (UCHAR)st.wMinute;
    dt->seconds    = (UCHAR)st.wSecond;
    dt->hundredths = (UCHAR)(st.wMilliseconds / 10);
    dt->day        = (UCHAR)st.wDay;
    dt->month      = (UCHAR)st.wMonth;
    dt->year       = (USHORT)st.wYear;
    dt->timezone   = 0; /* UTC / local */
    dt->weekday    = (UCHAR)st.wDayOfWeek;

    return NO_ERROR;
}

/* DosSetExceptionHandler (#354) */
APIRET CDECL os2_DosSetExceptionHandler(PVOID pERegRec) {
    return NO_ERROR;
}

/* DosUnsetExceptionHandler (#355) */
APIRET CDECL os2_DosUnsetExceptionHandler(PVOID pERegRec) {
    return NO_ERROR;
}

APIRET CDECL os2_DosGetVersion(PULONG pVersion) {
    char ver_str[32];
    ULONG version_val = 0x0000140A; /* Default: OS/2 2.1 (Major 20, Minor 10) */

    if (!pVersion) return 87; /* ERROR_INVALID_PARAMETER */

        if (read_wineos2_reg_string(WINEOS2_REG_CFGSYS, "OS2Version", ver_str, sizeof(ver_str))) {
            version_val = (ULONG)strtoul(ver_str, NULL, 16);
        } else {
            version_val = read_wineos2_reg_dword(WINEOS2_REG_CFGSYS, "OS2Version", 0x0000140A);
        }

        *pVersion = version_val;
    return NO_ERROR;
}

APIRET CDECL os2_DosGetMachineMode(PBYTE pMode) {
    if (!pMode) return 87; /* ERROR_INVALID_PARAMETER */
        DWORD mode_val = read_wineos2_reg_dword(WINEOS2_REG_CFGSYS, "OS2MachineMode", 1);
    *pMode = (BYTE)mode_val;
    return NO_ERROR;
}

APIRET CDECL os2_DosQuerySysInfo(ULONG iStart, ULONG iLast, PVOID pData, ULONG cbData) {
    ULONG* pulData = (ULONG*)pData;

    if (!pData || cbData < sizeof(ULONG)) return 87;

    for (ULONG i = iStart; i <= iLast; i++) {
        ULONG idx = i - iStart;
        if ((idx + 1) * sizeof(ULONG) > cbData) break;

        switch (i) {
            case 1:  /* QSV_MAX_PATH_LENGTH */
                pulData[idx] = 260;
                break;
            case 2:  /* QSV_MAX_TEXT_SESSIONS */
                pulData[idx] = 16;
                break;
            case 3:  /* QSV_MAX_PM_SESSIONS */
                pulData[idx] = 16;
                break;
            case 4:  /* QSV_MAX_VDM_SESSIONS */
                pulData[idx] = 16;
                break;
            case 5:  /* QSV_BOOT_DRIVE (3 = C:) */
                pulData[idx] = 3;
                break;
            case 6:  /* QSV_DYN_PRI_VARIATION */
                pulData[idx] = 1;
                break;
            case 7:  /* QSV_MAX_WAIT */
                pulData[idx] = read_wineos2_reg_dword(WINEOS2_REG_CFGSYS, "MAXWAIT", 3);
                break;
            case 8:  /* QSV_MIN_SLICE */
                pulData[idx] = 32;
                break;
            case 9:  /* QSV_MAX_SLICE */
                pulData[idx] = 248;
                break;
            case 10: /* QSV_PAGE_SIZE */
                pulData[idx] = 4096;
                break;
            case 11: /* QSV_VERSION_MAJOR */ {
                ULONG ver = 0x140A;
                os2_DosGetVersion(&ver);
                pulData[idx] = (ver >> 8) & 0xFF;
                break;
            }
            case 12: /* QSV_VERSION_MINOR */ {
                ULONG ver = 0x140A;
                os2_DosGetVersion(&ver);
                pulData[idx] = ver & 0xFF;
                break;
            }
            case 13: /* QSV_VERSION_REVISION */
                pulData[idx] = 0;
                break;
            case 14: /* QSV_MS_COUNT (Uptime in ms) */
                pulData[idx] = GetTickCount();
                break;
            case 17: /* QSV_TOTPHYSMEM */
                pulData[idx] = 512 * 1024 * 1024;
                break;
            case 18: /* QSV_TOTRESMEM */
                pulData[idx] = 64 * 1024 * 1024;
                break;
            case 19: /* QSV_TOTAVAILMEM */
                pulData[idx] = 448 * 1024 * 1024;
                break;
            case 20: /* QSV_MAXPRMEM */
                pulData[idx] = read_wineos2_reg_dword(WINEOS2_REG_CFGSYS, "VIRTUALADDRESSLIMIT", 512) * 1024 * 1024;
                break;
            case 26: /* QSV_NUMPROCESSORS */
                pulData[idx] = 1;
                break;
            default:
                pulData[idx] = 0;
                break;
        }
    }
    printf("[SENTINEL SYSINFO] iStart=%lu iLast=%lu -> [0]=0x%lX\n",
           iStart, iLast, pulData[0]);
    fflush(stdout);
    return NO_ERROR;
}

APIRET CDECL os2_DosSearchPath(ULONG flags, const char* pszPathRef, const char* pszFilename, PBYTE pBuf, ULONG cbBuf) {
    char path_env[4096] = { 0 };

    if (!pszFilename || !pBuf || cbBuf == 0) return 87;

    if (flags & 0x02) { /* SEARCH_ENVIRONMENT: pszPathRef is an env var name (e.g. "PATH", "DPATH") */
        if (pszPathRef && _stricmp(pszPathRef, "LIBPATH") == 0) {
            if (!read_wineos2_reg_string(WINEOS2_REG_CFGSYS, "LIBPATH", path_env, sizeof(path_env))) {
                snprintf(path_env, sizeof(path_env), ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM");
            }
        } else if (pszPathRef) {
            if (GetEnvironmentVariableA(pszPathRef, path_env, sizeof(path_env)) == 0) {
                read_wineos2_reg_string(WINEOS2_REG_ENV, pszPathRef, path_env, sizeof(path_env));
            }
        }
    } else if (pszPathRef) {
        /* Direct semicolon-separated path string */
        snprintf(path_env, sizeof(path_env), "%s", pszPathRef);
    }

    /* Bit 0 (SEARCH_CUR_DIRECTORY = 0x01): prepend ".;" if requested */
    char final_search_path[4200];
    if (flags & 0x01) {
        snprintf(final_search_path, sizeof(final_search_path), ".;%s", path_env);
    } else {
        snprintf(final_search_path, sizeof(final_search_path), "%s", path_env);
    }

    DWORD res = SearchPathA(final_search_path[0] ? final_search_path : NULL, pszFilename, NULL, cbBuf, (char*)pBuf, NULL);
    return (res > 0 && res < cbBuf) ? NO_ERROR : 2; /* ERROR_FILE_NOT_FOUND */
}


APIRET CDECL os2_DosSetVec(ULONG vecNum, PVOID pHandler, PVOID pPrevHandler) {
    printf("[DOSCALLS] DosSetVec with %u interrupt.\n",vecNum);
    fflush(stdout);

    if (!virtual_idt || vecNum >= IDT_MAX_ENTRIES) { /* Check domain*/
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    if (pPrevHandler) { /* Previous handler*/
        OS2_IDT_ENTRY* prev_out = (OS2_IDT_ENTRY*)pPrevHandler;
        *prev_out = virtual_idt[vecNum];
    }

    if (pHandler) {  /*Register new handler*/
        virtual_idt[vecNum].wine_int_thunk = (uint16_t (*)(CPU286_Context*))pHandler;
        virtual_idt[vecNum].present = 1;
        virtual_idt[vecNum].type = IDT_TYPE_INTGATE;
        virtual_idt[vecNum].dpl = 3;
    } else {
        memset(&virtual_idt[vecNum], 0, sizeof(OS2_IDT_ENTRY));
    }

    return NO_ERROR;
}

/* DosGetInfoBlocks (#312) - Return PTIB and PPIB directly to CPU context */
APIRET CDECL os2_DosGetInfoBlocks(POS2_TIB *pptib, POS2_PIB *pppib) {
    if (!pptib && !pppib) return 87;
    return NO_ERROR;
}

/* DosScanEnv (#226) - Core implementation */
APIRET CDECL os2_DosScanEnv(PCSZ pszName, PSZ *ppszValue, POS2_PIB pib) {
    if (!pszName || !ppszValue) return 87; /* ERROR_INVALID_PARAMETER */
        *ppszValue = NULL;

    if (!pib || !pib->pib_pchenv) {
        return 203; /* ERROR_ENVVAR_NOT_FOUND */
    }

    size_t name_len = strlen((const char*)pszName);
    char *env_ptr = (char*)pib->pib_pchenv;

    while (*env_ptr != '\0') {
        if (_strnicmp(env_ptr, (const char*)pszName, name_len) == 0 && env_ptr[name_len] == '=') {
            *ppszValue = (PSZ)(env_ptr + name_len + 1);
            return NO_ERROR;
        }
        env_ptr += strlen(env_ptr) + 1;
    }

    return 203; /* ERROR_ENVVAR_NOT_FOUND */
}

/* DosQueryCp (#291) */
APIRET CDECL os2_DosQueryCp(ULONG cb, PULONG arCP, PULONG pcCP) {
    if (!arCP || !pcCP || cb < sizeof(ULONG)) return 87; /* ERROR_INVALID_PARAMETER */

    ULONG prim = 850, sec = 437;
    read_wineos2_reg_codepages(&prim, &sec);

    arCP[0] = prim;
    ULONG written = sizeof(ULONG);

    if (cb >= 2 * sizeof(ULONG)) {
        arCP[1] = prim;
        written += sizeof(ULONG);
    }
    if (cb >= 3 * sizeof(ULONG) && sec != prim) {
        arCP[2] = sec;
        written += sizeof(ULONG);
    }

    *pcCP = written;
    return NO_ERROR;
}

/* DosQueryCtryInfo (#395) - TODO: Create a list of actual codes to remove this hardcoded ones */
APIRET CDECL os2_DosQueryCtryInfo(ULONG cb, PCOUNTRYCODE pcc, PCOUNTRYINFO pci, PULONG pcbActual) {
    COUNTRYINFO info;
    if (!pcc || !pci || !pcbActual) return 87;

    ULONG def_ctry = read_wineos2_reg_country();
    ULONG def_cp = 850;
    read_wineos2_reg_codepages(&def_cp, NULL);

    ULONG target_ctry = (pcc->country == 0)  ? def_ctry : pcc->country;
    ULONG target_cp   = (pcc->codepage == 0) ? def_cp   : pcc->codepage;

    memset(&info, 0, sizeof(info));
    info.country  = target_ctry;
    info.codepage = target_cp;

    if (target_ctry == 1) { /* 001 = USA */
        info.fsDateFmt = 0; /* MM/DD/YYYY */
        strcpy(info.szCurrency, "$");
        strcpy(info.szThousandsSeparator, ",");
        strcpy(info.szDecimal, ".");
        strcpy(info.szDateSeparator, "/");
        strcpy(info.szTimeSeparator, ":");
        info.cDecimalPlace = 2;
        info.fsTimeFmt = 0; /* 12-hour */
        strcpy(info.szDataSeparator, ",");
    } else { /* 351 = Portugal (DD/MM/YYYY, 24h) */
        info.fsDateFmt = 1; /* DD/MM/YYYY */
        strcpy(info.szCurrency, "EUR");
        strcpy(info.szThousandsSeparator, ".");
        strcpy(info.szDecimal, ",");
        strcpy(info.szDateSeparator, "/");
        strcpy(info.szTimeSeparator, ":");
        info.cDecimalPlace = 2;
        info.fsTimeFmt = 1; /* 24-hour */
        strcpy(info.szDataSeparator, ";");
    }

    ULONG to_copy = (cb < sizeof(COUNTRYINFO)) ? cb : sizeof(COUNTRYINFO);
    memcpy(pci, &info, to_copy);
    *pcbActual = to_copy;
    return NO_ERROR;
}

/* DosFlatToSel (#425) - Core implementation */
ULONG CDECL os2_DosFlatToSel(ULONG ulFlatAddr) {
    if (ulFlatAddr == 0) return 0;

    uint16_t sel = 0;
    uint16_t off = 0;

    /* Search on virtual_ldt the 16-bit segment which contains the linear segment */
    if (mode32to16((const void *)(uintptr_t)ulFlatAddr, &sel, &off)) {
        /* Return the 16:16 pointer (Selector on higher 16 bits, Offset on lower 16 bits) */
        return ((ULONG)sel << 16) | (ULONG)off;
    }

    return 0; /* Unmapped adress on virtual LDT */
}

/* DosSelToFlat (#426) - Core implementation */
ULONG CDECL os2_DosSelToFlat(ULONG ulSelAddr) {
    if (ulSelAddr == 0) return 0;

    uint16_t sel = (uint16_t)(ulSelAddr >> 16);
    uint16_t off = (uint16_t)(ulSelAddr & 0xFFFF);

    /* Convert Selector:Offset using the virtual_ldt to linear 32-bit adress */
    void *flat_ptr = mode16to32(sel, off);
    if (!flat_ptr) {
        return 0; /* Invalid selector, do not exist or out of bounds offset */
    }

    return (ULONG)(uintptr_t)flat_ptr;
}

/* DosSetSignalExceptionFocus (#378) */
APIRET CDECL os2_DosSetSignalExceptionFocus(BOOL32 flag, PULONG pulTimes) {
    if (pulTimes) *pulTimes = 1;
    return NO_ERROR;
}

/* DosExitList (#296) - EXLST_ADD (1), EXLST_REMOVE (2), EXLST_EXIT (3) */
APIRET CDECL os2_DosExitList(ULONG ordercode, PVOID pfn) {
    return NO_ERROR;
}

/* DosRaiseException (#356) */
APIRET CDECL os2_DosRaiseException(PVOID pExceptRepRec) {
    return NO_ERROR;
}

/* DosError (#382) - APIRET APIENTRY DosError(ULONG error) */
APIRET CDECL os2_DosError(ULONG error) {
    (void)error;
    return NO_ERROR;
}

/* DosUnwindException (#357) */
APIRET CDECL os2_DosUnwindException(PVOID pHandler, PVOID TargetIP, PVOID pERepRec) {
    (void)pHandler; (void)TargetIP; (void)pERepRec;
    return NO_ERROR;
}

/* DosSetPriority (#236) */
APIRET CDECL os2_DosSetPriority(ULONG scope, ULONG ulClass, LONG delta, ULONG PorTid) {
    NTSTATUS status = STATUS_SUCCESS;

    if (scope == 0) { /* PRTYS_PROCESS */
        /* PROCESS_PRIORITY_CLASS: 1=Idle, 2=Normal, 3=High, 4=Realtime/AboveNormal */
        struct {
            BOOLEAN Foreground;
            UCHAR   PriorityClass;
        } prio_info;

        prio_info.Foreground = (ulClass == 4) ? TRUE : FALSE;
        if (ulClass == 1)      prio_info.PriorityClass = 1; /* IDLE */
        else if (ulClass == 3) prio_info.PriorityClass = 3; /* HIGH */
        else if (ulClass == 4) prio_info.PriorityClass = 2; /* NORMAL + Foreground */
        else                   prio_info.PriorityClass = 2; /* NORMAL */

        status = NtSetInformationProcess(NtCurrentProcess(), ProcessPriorityClass, &prio_info, sizeof(prio_info));
    } else if (scope == 2) { /* PRTYS_THREAD */
        LONG base_prio = 8; /* THREAD_PRIORITY_NORMAL */
        if (ulClass == 1)      base_prio = 4;  /* IDLE */
        else if (ulClass == 3) base_prio = 15; /* TIMECRITICAL */
        else if (ulClass == 4) base_prio = 10; /* FOREGROUNDSERVER */
        base_prio += delta;

        status = NtSetInformationThread(NtCurrentThread(), ThreadBasePriority, &base_prio, sizeof(base_prio));
    }

    return (status == STATUS_SUCCESS) ? NO_ERROR : 87; /* ERROR_INVALID_PARAMETER */
}

/* DosDevIOCtl (#284) */
APIRET CDECL os2_DosDevIOCtl(ULONG hDevice, ULONG category, ULONG function,
                             PVOID pParams, ULONG cbParmLenMax, PULONG pcbParmLen,
                             PVOID pData, ULONG cbDataLenMax, PULONG pcbDataLen) {
    (void)hDevice; (void)category; (void)function;
    (void)pParams; (void)cbParmLenMax; (void)pData; (void)cbDataLenMax;

    if (pcbParmLen) *pcbParmLen = 0;
    if (pcbDataLen) *pcbDataLen = 0;
    return NO_ERROR;
}

/* DosBeep (#286 / 16-bit #50) */
APIRET CDECL os2_DosBeep(ULONG freq, ULONG dur) {
    if (freq < 37 || freq > 32767) {
        return 395; /* ERROR_INVALID_FREQUENCY */
    }
    if (dur > 0) {
        LARGE_INTEGER interval;
        interval.QuadPart = -(LONGLONG)dur * 10000LL;
        NtDelayExecution(FALSE, &interval);
    }
    return NO_ERROR;
}


/* =========================================================================
 * 16-BIT EMULATED CORES (NE Subsystem Environment Marshalling)
 * ========================================================================= */

/* Dos16Beep (#50) - Pascal 16-bit: (USHORT usFrequency, USHORT usDuration) -> 4 bytes */
uint16_t os2_Dos16Beep(CPU286_Context* ctx) {
    uint16_t freq = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t dur  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    return (uint16_t)os2_DosBeep((ULONG)freq, (ULONG)dur);
}


uint16_t os2_Dos16GetVersion(CPU286_Context* ctx) {
    uint16_t pVer_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pVer_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t* host_ver = (uint16_t*)mode16to32(pVer_sel, pVer_off);

    ULONG ver32 = 0;
    APIRET rc = os2_DosGetVersion(&ver32);

    uint8_t check = (!host_ver) ? 0 : 1;
    printf("[DOSCALLS 16-BIT] Dos16GetVersion called with return %i and version %i where the host is working ? %i\n",rc,ver32,check);
    fflush(stdout);

    if (rc == NO_ERROR && host_ver) {
        /*
         * OS/2 1.x version layout constraints mapping rule specifications:
         * Major byte value maps to AL (lower component range)
         * Minor byte component maps onto AH (upper bit properties)
         * Example: OS/2 1.3 reports 0x0D0A back into the execution loop
         */
        uint8_t major = (uint8_t)(ver32 >> 8);
        uint8_t minor = (uint8_t)(ver32 & 0xFF);
        *host_ver = (uint16_t)((minor << 8) | major);
        printf("[DOSCALLS 16-BIT] Dos16GetVersion 0x%04X\n",*host_ver);
        fflush(stdout);
    }
    return (uint16_t)rc;
}

uint16_t os2_Dos16GetMachineMode(CPU286_Context* ctx) {
    uint16_t pMode_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pMode_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint8_t* host_mode = (uint8_t*)mode16to32(pMode_sel, pMode_off);

    BYTE mode32 = 0;
    APIRET rc = os2_DosGetMachineMode(&mode32);

    uint8_t check = (!host_mode) ? 0 : 1;
    printf("[DOSCALLS 16-BIT] Dos16MachineMode called with return %i and mode %i where the host is working ? %i\n",rc,mode32,check);
    fflush(stdout);

    if (!host_mode) return 87;

    if (rc == NO_ERROR) {
        *host_mode = mode32;
        printf("[DOSCALLS 16-BIT] Dos16MachineMode is: 0x%04X\n",*host_mode);
        fflush(stdout);
    }
    return (uint16_t)rc;
}

uint16_t os2_Dos16SearchPath(CPU286_Context* ctx) {
    uint16_t flags       = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 14);
    uint16_t pref_sel    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 12);
    uint16_t pref_off    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 10);
    uint16_t name_sel    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 8);
    uint16_t name_off    = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 6);
    uint16_t buf_sel     = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 4);
    uint16_t buf_off     = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 2);
    uint16_t cbBuf       = *(uint16_t*)mode16to32(ctx->ss,  ctx->sp + 0);

    const char* host_ref  = (const char*)mode16to32(pref_sel, pref_off);
    const char* host_name = (const char*)mode16to32(name_sel, name_off);
    BYTE* host_buf        = (BYTE*)mode16to32(buf_sel, buf_off);

    if (!host_name || !host_buf) return 87;

    APIRET rc = os2_DosSearchPath((ULONG)flags, host_ref, host_name, host_buf, (ULONG)cbBuf);
    return (uint16_t)rc;
}

uint16_t os2_Dos16SetVec(CPU286_Context* ctx) {
    /* New Pascal Reading that should be placed to all other functions!*/
    uint16_t prev_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t prev_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t hand_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t hand_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t vecNum   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);

    printf("[DOSCALLS 16-BIT] Dos16SetVec Called:\n");
    printf("  -> Interruption Vector: %u (0x%02X)\n", vecNum, vecNum);
    printf("  -> New handler (R3): %04X:%04X\n", hand_sel, hand_off);
    printf("  -> Previous Return Pointer: %04X:%04X\n", prev_sel, prev_off);
    fflush(stdout);

    if (!virtual_idt || vecNum >= IDT_MAX_ENTRIES) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    /* Retiurn the 16-bit far pointer (Offset first, Selector later) */
        if (prev_sel != 0 || prev_off != 0) {
            uint16_t* host_prev = (uint16_t*)mode16to32(prev_sel, prev_off);
            if (!host_prev) return 87;

            host_prev[0] = virtual_idt[vecNum].offset;
            host_prev[1] = virtual_idt[vecNum].selector;
        } else {
            printf("[DOSCALLS 16-BIT] Previous handler is NULL. Blocked against random write\n");
            fflush(stdout);
        }

        /* Register the new 16-bit handler on shared virtual_idt */
        if (hand_sel == 0 && hand_off == 0) {
            virtual_idt[vecNum].selector = 0;
            virtual_idt[vecNum].offset   = 0;
            virtual_idt[vecNum].present  = 0;
        } else {
            virtual_idt[vecNum].selector = hand_sel;
            virtual_idt[vecNum].offset   = hand_off;
            virtual_idt[vecNum].present  = 1;
            virtual_idt[vecNum].type     = IDT_TYPE_INTGATE;
            virtual_idt[vecNum].dpl      = 3;
        }

        return 0; /* NO_ERROR */
}

/* Dos16ScanEnv (#152) - Pascal: (PSZ pszName, PSZ FAR *ppszValue) -> 8 bytes */
uint16_t os2_Dos16ScanEnv(CPU286_Context* ctx) {
    uint16_t name_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t name_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t val_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t val_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    const char* host_name = (const char*)mode16to32(name_sel, name_off);
    uint16_t* host_val16  = (uint16_t*)mode16to32(val_sel, val_off); /* Far Ptr 16:16: [0]=off, [1]=sel */

    if (!host_name || !host_val16) return 87; /* ERROR_INVALID_PARAMETER */

        host_val16[0] = 0;
    host_val16[1] = 0;

    uint16_t env_sel = 0;
    get_ne_env_selector_cached(&env_sel, NULL);
    if (env_sel == 0) return 203; /* ERROR_ENVVAR_NOT_FOUND */

        const char* env_base = (const char*)mode16to32(env_sel, 0);
    if (!env_base) return 203;

    size_t name_len = strlen(host_name);
    const char* p = env_base;

    while (*p != '\0') {
        if (_strnicmp(p, host_name, name_len) == 0 && p[name_len] == '=') {
            uint16_t value_offset = (uint16_t)((p + name_len + 1) - env_base);
            /* Return 16:16 pointer (Offset first, Selector latter - Little Endian) */
            host_val16[0] = value_offset;
            host_val16[1] = env_sel;
            return 0; /* NO_ERROR */
        }
        p += strlen(p) + 1;
    }

    return 203; /* ERROR_ENVVAR_NOT_FOUND */
}


/* Dos16GetCp (#130) - Pascal: (USHORT cb, PUSHORT arCP, PUSHORT pcCP) -> 10 bytes */
uint16_t os2_Dos16GetCp(CPU286_Context* ctx) {
    uint16_t cb      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t ar_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t ar_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t pc_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t pc_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint16_t* host_ar = (uint16_t*)mode16to32(ar_sel, ar_off);
    uint16_t* host_pc = (uint16_t*)mode16to32(pc_sel, pc_off);
    if (!host_ar || !host_pc || cb < 2) return 87;

    ULONG prim = 850, sec = 437;
    read_wineos2_reg_codepages(&prim, &sec);

    host_ar[0] = (uint16_t)prim;
    uint16_t written = 2;
    if (cb >= 4) {
        host_ar[1] = (uint16_t)prim;
        written += 2;
    }
    if (cb >= 6 && sec != prim) {
        host_ar[2] = (uint16_t)sec;
        written += 2;
    }
    *host_pc = written;
    return NO_ERROR;
}

/* Dos16FlatToSel (#423) - Pascal: (ULONG ulFlatAddr) -> 4 bytes on stack, returns DX:AX (Sel:Off) */
uint16_t os2_Dos16FlatToSel(CPU286_Context* ctx) {
    uint16_t* stack_args = (uint16_t*)mode16to32(ctx->ss, ctx->sp);
    if (!stack_args) {
        ctx->dx = 0;
        return 0;
    }

    /* On Little-Endian (x86), DWORD from stack had the lower bound on [SP+0] and higher on [SP+2] */
    uint32_t flat_addr = ((uint32_t)stack_args[1] << 16) | (uint32_t)stack_args[0];

    ULONG sel_off = os2_DosFlatToSel(flat_addr);

    /* Higher part (Selector) goes to DX; lower part (Offset) returns to AX */
    ctx->dx = (uint16_t)(sel_off >> 16);
    return (uint16_t)(sel_off & 0xFFFF);
}

/* Dos16SelToFlat (#424) - Pascal: (PVOID16 pSelAddr) -> 4 bytes on stack, returns DX:AX (Flat32) */
uint16_t os2_Dos16SelToFlat(CPU286_Context* ctx) {
    uint16_t* stack_args = (uint16_t*)mode16to32(ctx->ss, ctx->sp);
    if (!stack_args) {
        ctx->dx = 0;
        return 0;
    }

    /* On 16:16 stack (FAR pointer): Offset is on [SP+0] and Selector is at [SP+2] */
    uint32_t sel_addr = ((uint32_t)stack_args[1] << 16) | (uint32_t)stack_args[0];

    ULONG flat_addr = os2_DosSelToFlat(sel_addr);

    /* Higher part (bits 31..16) goes to DX; lower part (bits 15..0) returns to AX */
    ctx->dx = (uint16_t)(flat_addr >> 16);
    return (uint16_t)(flat_addr & 0xFFFF);
}

/* Dos16GetHugeShift (#41) - Pascal: (PUSHORT pusShiftCount) -> 4 bytes */
uint16_t os2_Dos16GetHugeShift(CPU286_Context* ctx) {
    uint16_t sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t* pShift = (uint16_t*)mode16to32(sel, off);
    if (!pShift) return 87;
    *pShift = 3; /* LDT Huge Segment Shift = 3 (each huge segment advance 8 on seletor) */
    return 0;
}

/* Dos16GetPID (#94) - Pascal: (PPIDINFO pPidInfo) -> 4 bytes */
uint16_t os2_Dos16GetPID(CPU286_Context* ctx) {
    uint16_t sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
    uint16_t* pPidInfo = (uint16_t*)mode16to32(sel, off);
    if (!pPidInfo) return 87;
    pPidInfo[0] = (uint16_t)GetCurrentProcessId(); /* pid */
    pPidInfo[1] = 1;                               /* tid */
    pPidInfo[2] = 1;                               /* pidParent */
    return 0;
}


typedef void (CDECL *PFN_wineos2_get_ne_env_info)(uint16_t* out_sel, uint16_t* out_cmd_off);

/* Dos16SetSigHandler (#14) - Pascal: (PFNSIGHANDLER pfn, PFNSIGHANDLER* ppfnPrev, PUSHORT pfAction, USHORT fAction, USHORT usSigNum) -> 14 bytes */
uint16_t os2_Dos16SetSigHandler(CPU286_Context* ctx) {
    uint16_t prev_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
    uint16_t prev_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t act_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t act_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);

    if (prev_sel || prev_off) {
        uint32_t* pPrev = (uint32_t*)mode16to32(prev_sel, prev_off);
        if (pPrev) *pPrev = 0;
    }
    if (act_sel || act_off) {
        uint16_t* pAct = (uint16_t*)mode16to32(act_sel, act_off);
        if (pAct) *pAct = 0;
    }
    return 0; /* NO_ERROR */
}


/* Dos16GetEnv (#91) - Pascal: (PSEL pselEnv, PUSHORT pOffsetCmd) -> 8 bytes */
uint16_t os2_Dos16GetEnv(CPU286_Context* ctx) {
    uint16_t sel_seg = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
    uint16_t sel_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
    uint16_t cmd_seg = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t cmd_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    uint16_t* pOutSel = (uint16_t*)mode16to32(sel_seg, sel_off);
    uint16_t* pOutCmd = (uint16_t*)mode16to32(cmd_seg, cmd_off);

    uint16_t env_sel = 0, cmd_offset = 0;
    get_ne_env_selector_cached(&env_sel, &cmd_offset);

    if (pOutSel) *pOutSel = env_sel;
    if (pOutCmd) *pOutCmd = cmd_offset;
    return 0; /* NO_ERROR */
}

/* Dos16GetDateTime (#33) - Pascal: (PDATETIME pDateTime) -> 4 bytes */
uint16_t os2_Dos16GetDateTime(CPU286_Context* ctx) {
    uint16_t dt_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
    uint16_t dt_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

    void* host_dt = mode16to32(dt_sel, dt_off);
    if (!host_dt) return 87; /* ERROR_INVALID_PARAMETER */

        return (uint16_t)os2_DosGetDateTime(host_dt);
}

uint32_t os2_Dos32Error(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosError(args[0]);
}

/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem Environment Marshalling)
 * ========================================================================= */

uint32_t os2_Dos32GetVersion(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetVersion((PULONG)(uintptr_t)args[0]);
}

uint32_t os2_Dos32GetMachineMode(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetMachineMode((PBYTE)(uintptr_t)args[0]);
}

uint32_t os2_Dos32QuerySysInfo(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQuerySysInfo(args[0], args[1], (PVOID)(uintptr_t)args[2], args[3]);
}

uint32_t os2_Dos32SearchPath(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSearchPath(
        args[0],                          /* flags */
        (const char *)(uintptr_t)args[1], /* pszPathRef */
                             (const char *)(uintptr_t)args[2], /* pszFilename */
                             (PBYTE)(uintptr_t)args[3],        /* pBuf */
                             args[4]                           /* cbBuf */
    );
}

uint32_t os2_Dos32SetVec(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetVec(args[0], (PVOID)(uintptr_t)args[1], (PVOID)(uintptr_t)args[2]);
}


uint32_t os2_Dos32GetInfoBlocks(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    POS2_TIB *pptib = (POS2_TIB *)(uintptr_t)args[0];
    POS2_PIB *pppib = (POS2_PIB *)(uintptr_t)args[1];

    if (pptib) *pptib = cpu->tib;
    if (pppib) *pppib = cpu->pib;
    return NO_ERROR;
}

uint32_t os2_Dos32GetDateTime(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosGetDateTime((PVOID)(uintptr_t)args[0]);
}


/* =========================================================================
 * 32-BIT EMULATED CORES (LX Subsystem System, Exceptions & Flat/Sel)
 * ========================================================================= */

uint32_t os2_Dos32ScanEnv(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosScanEnv((PCSZ)(uintptr_t)args[0], (PSZ *)(uintptr_t)args[1], cpu->pib);
}

uint32_t os2_Dos32QueryCp(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCp(args[0], (PULONG)(uintptr_t)args[1], (PULONG)(uintptr_t)args[2]);
}

uint32_t os2_Dos32QueryCtryInfo(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosQueryCtryInfo(
        args[0],
        (PCOUNTRYCODE)(uintptr_t)args[1],
                                (PCOUNTRYINFO)(uintptr_t)args[2],
                                (PULONG)(uintptr_t)args[3]
    );
}

/* DosSetExceptionHandler (#254), DosUnsetExceptionHandler (#255), DosSetSignalExceptionFocus (#382) */
uint32_t os2_Dos32SetExceptionHandler(CPU386_STATE *cpu) {
    return NO_ERROR;
}

uint32_t os2_Dos32UnsetExceptionHandler(CPU386_STATE *cpu) {
    return NO_ERROR;
}

uint32_t os2_Dos32SetSignalExceptionFocus(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    PULONG pulTimes = (PULONG)(uintptr_t)args[1];
    if (pulTimes) *pulTimes = 1;
    return NO_ERROR;
}

/* Dos32FlatToSel (#425) */
uint32_t os2_Dos32FlatToSel(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosFlatToSel(args[0]);
}

/* Dos32SelToFlat (#426) */
uint32_t os2_Dos32SelToFlat(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSelToFlat(args[0]);
}

uint32_t os2_Dos32ExitList(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosExitList(args[0], (PVOID)(uintptr_t)args[1]);
}

uint32_t os2_Dos32RaiseException(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosRaiseException((PVOID)(uintptr_t)args[0]);
}

uint32_t os2_Dos32UnwindException(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosUnwindException(
        (PVOID)(uintptr_t)args[0],
        (PVOID)(uintptr_t)args[1],
        (PVOID)(uintptr_t)args[2]
    );
}


uint32_t os2_Dos32SetPriority(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosSetPriority(args[0], args[1], (LONG)args[2], args[3]);
}

uint32_t os2_Dos32DevIOCtl(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosDevIOCtl(args[0], args[1], args[2],
                           (PVOID)(uintptr_t)args[3], args[4], (PULONG)(uintptr_t)args[5],
                           (PVOID)(uintptr_t)args[6], args[7], (PULONG)(uintptr_t)args[8]);
}

uint32_t os2_Dos32Beep(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_DosBeep(args[0], args[1]);
}
