/*
 *  doscalls_file.c - OS/2 Core Subsystem NTDLL File Operations Bridge
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include <stdio.h>
#include <stdlib.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

/* Local declarations for Volume/Device structures to avoid header conflicts */
typedef struct _FILE_FS_DEVICE_INFORMATION {
    ULONG DeviceType;
    ULONG Characteristics;
} FILE_FS_DEVICE_INFORMATION, *PFILE_FS_DEVICE_INFORMATION;

#pragma pack(push, 1)
typedef struct _OS2_FSALLOCATE {
    ULONG  idFileSystem;
    ULONG  cSectorUnit;
    ULONG  cUnit;
    ULONG  cUnitAvail;
    USHORT cbSector;
} OS2_FSALLOCATE, *POS2_FSALLOCATE;
#pragma pack(pop)

#define FILE_DEVICE_DISK             0x00000007
#define FILE_DEVICE_DISK_FILE_SYSTEM 0x00000008

#pragma pack(push, 1)
typedef struct _OS2_FILEFINDBUF16 {
    FDATE  fdateCreation;    /* +0  (2B) */
    FTIME  ftimeCreation;    /* +2  (2B) */
    FDATE  fdateLastAccess;  /* +4  (2B) */
    FTIME  ftimeLastAccess;  /* +6  (2B) */
    FDATE  fdateLastWrite;   /* +8  (2B) */
    FTIME  ftimeLastWrite;   /* +10 (2B) */
    ULONG  cbFile;           /* +12 (4B) */
    ULONG  cbFileAlloc;      /* +16 (4B) */
    USHORT attrFile;         /* +20 (2B) */
    UCHAR  cchName;          /* +22 (1B) */
    CHAR   achName[256];     /* +23 ...  */
} OS2_FILEFINDBUF16, *POS2_FILEFINDBUF16;
#pragma pack(pop)


/* Auxiliary function to convert DOS paths to NT native Object Manager paths (\??\) */
static BOOL resolve_os2_path_via_wine(const char* os2_path, POBJECT_ATTRIBUTES poa, PUNICODE_STRING pus) {
    char normalized_in[MAX_PATH] = { 0 };
    char full_path[MAX_PATH] = { 0 };
    ANSI_STRING ansi_str;
    UNICODE_STRING converted_ue;
    NTSTATUS status;

    if (!os2_path || !poa || !pus || os2_path[0] == '\0') return FALSE;

    /* 1. Normalize  '/' to '\' before expand path */
    lstrcpynA(normalized_in, os2_path, sizeof(normalized_in));
    for (size_t i = 0; normalized_in[i]; i++) {
        if (normalized_in[i] == '/') normalized_in[i] = '\\';
    }

    /* 2. Resolve relative paths (ex: "doom.wad", ".\doom1.wad") to full path C:\... */
    if (GetFullPathNameA(normalized_in, sizeof(full_path), full_path, NULL) == 0) {
        return FALSE;
    }

    RtlInitAnsiString(&ansi_str, full_path);

    /* 3. Convert the OS/2 ANSI path string to Unicode standard layout */
    status = RtlAnsiStringToUnicodeString(&converted_ue, &ansi_str, TRUE);
    if (status != STATUS_SUCCESS) return FALSE;

    /* 4. Allocate and handle the NT namespace prefix L"\\??\\" required by NT Object Manager */
    pus->MaximumLength = converted_ue.MaximumLength + (5 * sizeof(WCHAR));
    pus->Buffer = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, pus->MaximumLength);
    if (!pus->Buffer) {
        RtlFreeUnicodeString(&converted_ue);
        return FALSE;
    }

    swprintf(pus->Buffer, pus->MaximumLength / sizeof(WCHAR), L"\\??\\%s", converted_ue.Buffer);
    pus->Length = (USHORT)(wcslen(pus->Buffer) * sizeof(WCHAR));

    RtlFreeUnicodeString(&converted_ue);

    /* 5. Initialize final structure properties for native execution mapping */
    InitializeObjectAttributes(poa, pus, OBJ_CASE_INSENSITIVE, NULL, NULL);
    return TRUE;
}


/* Auxiliary functions for time conversions */
static void os2_filetime_to_dos(const FILETIME *ft, PFDATE fdate, PFTIME ftime) {
    FILETIME local_ft;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(ft, &local_ft);
    FileTimeToSystemTime(&local_ft, &st);

    fdate->day   = st.wDay;
    fdate->month = st.wMonth;
    fdate->year  = (st.wYear >= 1980) ? (st.wYear - 1980) : 0;

    ftime->twosecs = st.wSecond / 2;
    ftime->minutes = st.wMinute;
    ftime->hours   = st.wHour;
}

static void os2_dos_to_filetime(FDATE fdate, FTIME ftime, FILETIME *ft) {
    SYSTEMTIME st = { 0 };
    FILETIME local_ft;

    st.wYear   = fdate.year + 1980;
    st.wMonth  = fdate.month ? fdate.month : 1;
    st.wDay    = fdate.day ? fdate.day : 1;
    st.wHour   = ftime.hours;
    st.wMinute = ftime.minutes;
    st.wSecond = ftime.twosecs * 2;

    if (SystemTimeToFileTime(&st, &local_ft)) {
        LocalFileTimeToFileTime(&local_ft, ft);
    }
}

static APIRET convert_ffb3_to_ffb16(const PFILEFINDBUF3 src32, void* dst16_raw, uint16_t cbBuf16) {
    size_t needed = 23 + (size_t)src32->cchName + 1;
    if (cbBuf16 < needed) return 111; /* ERROR_BUFFER_OVERFLOW */

        POS2_FILEFINDBUF16 dst16 = (POS2_FILEFINDBUF16)dst16_raw;
    dst16->fdateCreation   = src32->fdateCreation;
    dst16->ftimeCreation   = src32->ftimeCreation;
    dst16->fdateLastAccess = src32->fdateLastAccess;
    dst16->ftimeLastAccess = src32->ftimeLastAccess;
    dst16->fdateLastWrite  = src32->fdateLastWrite;
    dst16->ftimeLastWrite  = src32->ftimeLastWrite;
    dst16->cbFile          = src32->cbFile;
    dst16->cbFileAlloc     = src32->cbFileAlloc;
    dst16->attrFile        = (USHORT)(src32->attrFile & 0xFFFF);
    dst16->cchName         = src32->cchName;
    memcpy(dst16->achName, src32->achName, (size_t)src32->cchName + 1);
    return NO_ERROR;
}

#define MAX_OS2_FIND_HANDLES 64
typedef struct {
    bool   in_use;
    HANDLE hDir;
    ULONG  attr_mask;
} OS2_FIND_STATE;

static OS2_FIND_STATE g_find_table[MAX_OS2_FIND_HANDLES];

static void os2_store_find_attr(HANDLE hDir, ULONG attr) {
    for (int i = 0; i < MAX_OS2_FIND_HANDLES; i++) {
        if (!g_find_table[i].in_use) {
            g_find_table[i].in_use    = true;
            g_find_table[i].hDir      = hDir;
            g_find_table[i].attr_mask = attr;
            return;
        }
    }
}

static ULONG os2_get_find_attr(HANDLE hDir) {
    for (int i = 0; i < MAX_OS2_FIND_HANDLES; i++) {
        if (g_find_table[i].in_use && g_find_table[i].hDir == hDir) {
            return g_find_table[i].attr_mask;
        }
    }
    return 0x37; /* Default: match all standard attributes */
}

static void os2_remove_find_attr(HANDLE hDir) {
    for (int i = 0; i < MAX_OS2_FIND_HANDLES; i++) {
        if (g_find_table[i].in_use && g_find_table[i].hDir == hDir) {
            g_find_table[i].in_use = false;
            return;
        }
    }
}

static BOOL os2_attr_matches(ULONG file_attr, ULONG req_attr) {
    /* No OS/2, atributos ReadOnly (0x01) e Archive (0x20) são sempre incluídos;
     * Hidden (0x02), System (0x04) e Directory (0x10) só aparecem se pedidos em req_attr. */
    if ((file_attr & 0x02) && !(req_attr & 0x02)) return FALSE;
    if ((file_attr & 0x04) && !(req_attr & 0x04)) return FALSE;
    if ((file_attr & 0x10) && !(req_attr & 0x10)) return FALSE;
    return TRUE;
}

static void fill_ffb3_from_nt(const FILE_BOTH_DIR_INFORMATION* nt_info, PFILEFINDBUF3 os2_buf) {
    FILETIME ft_create, ft_access, ft_write;
    ft_create.dwLowDateTime  = nt_info->CreationTime.LowPart;
    ft_create.dwHighDateTime = nt_info->CreationTime.HighPart;
    ft_access.dwLowDateTime  = nt_info->LastAccessTime.LowPart;
    ft_access.dwHighDateTime = nt_info->LastAccessTime.HighPart;
    ft_write.dwLowDateTime   = nt_info->LastWriteTime.LowPart;
    ft_write.dwHighDateTime  = nt_info->LastWriteTime.HighPart;

    os2_filetime_to_dos(&ft_create, &os2_buf->fdateCreation,   &os2_buf->ftimeCreation);
    os2_filetime_to_dos(&ft_access, &os2_buf->fdateLastAccess, &os2_buf->ftimeLastAccess);
    os2_filetime_to_dos(&ft_write,  &os2_buf->fdateLastWrite,  &os2_buf->ftimeLastWrite);

    os2_buf->oNextEntryOffset = 0;
    os2_buf->attrFile         = (ULONG)(nt_info->FileAttributes & 0x37);
    os2_buf->cbFile           = (ULONG)nt_info->EndOfFile.QuadPart;
    os2_buf->cbFileAlloc      = (ULONG)nt_info->AllocationSize.QuadPart;

    int chars = WideCharToMultiByte(CP_ACP, 0, nt_info->FileName,
                                    (int)(nt_info->FileNameLength / sizeof(WCHAR)),
                                    os2_buf->achName, sizeof(os2_buf->achName) - 1, NULL, NULL);
    if (chars < 0) chars = 0;
    os2_buf->cchName        = (UCHAR)chars;
    os2_buf->achName[chars] = '\0';
}



/* =========================================================================
 * MAIN OS/2 API
 * ========================================================================= */

APIRET CDECL os2_DosQueryFSInfo(ULONG ulDrive, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf) {
    char root_path[8] = {0};

    if (!pBuf || cbBuf == 0) return 87; /* ERROR_INVALID_PARAMETER */

        if (ulDrive == 0) {
            char cur_dir[MAX_PATH];
            if (GetCurrentDirectoryA(sizeof(cur_dir), cur_dir) >= 3 && cur_dir[1] == ':') {
                snprintf(root_path, sizeof(root_path), "%c:\\", cur_dir[0]);
            } else {
                strcpy(root_path, "C:\\");
            }
        } else if (ulDrive <= 26) {
            snprintf(root_path, sizeof(root_path), "%c:\\", (char)('A' + ulDrive - 1));
        } else {
            return 15; /* ERROR_INVALID_DRIVE */
        }

        if (ulInfoLevel == 1) { /* FSIL_ALLOC */
            if (cbBuf < sizeof(OS2_FSALLOCATE)) return 111; /* ERROR_BUFFER_OVERFLOW */

                DWORD spc = 8, bps = 512, free_clust = 65536, tot_clust = 131072;
            GetDiskFreeSpaceA(root_path, &spc, &bps, &free_clust, &tot_clust);

            POS2_FSALLOCATE fsa = (POS2_FSALLOCATE)pBuf;
            fsa->idFileSystem = 0;
            fsa->cSectorUnit  = spc;
            fsa->cUnit        = tot_clust;
            fsa->cUnitAvail   = free_clust;
            fsa->cbSector     = (USHORT)bps;
            return NO_ERROR;
        }
        else if (ulInfoLevel == 2) { /* FSIL_VOLSER */
            if (cbBuf < 6) return 111;
            char vol_name[32] = "WINEOS2";
            DWORD serial = 0x19940210;
            GetVolumeInformationA(root_path, vol_name, sizeof(vol_name), &serial, NULL, NULL, NULL, 0);

            memset(pBuf, 0, cbBuf);
            *(ULONG*)pBuf = serial;
            size_t len = strlen(vol_name);
            if (len > 11) len = 11;
            if (cbBuf >= 6 + len) {
                *((BYTE*)pBuf + 4) = (BYTE)len;
                memcpy((BYTE*)pBuf + 5, vol_name, len);
            }
            return NO_ERROR;
        }

        return 124; /* ERROR_INVALID_LEVEL */
}


APIRET CDECL os2_DosOpen(const char* pszFileName, PULONG phFile, PULONG pulAction,
                         ULONG cbFile, ULONG ulAttribute, ULONG fsOpenFlags,
                         ULONG fsOpenMode, PVOID pEABuf) {
    HANDLE hFile = NULL;
    OBJECT_ATTRIBUTES oa;
    UNICODE_STRING us;
    IO_STATUS_BLOCK io_status;
    NTSTATUS status;
    ACCESS_MASK access = SYNCHRONIZE;
    ULONG nt_disposition = FILE_OPEN;
    LARGE_INTEGER alloc_size;

    if (!pszFileName || !phFile || !pulAction) return 87; /* ERROR_INVALID_PARAMETER */

        /* 1. Map OS/2 access configuration masks into corresponding NT access descriptors */
        if ((fsOpenMode & 0x07) == 0)      access |= FILE_READ_DATA;
        else if ((fsOpenMode & 0x07) == 1) access |= FILE_WRITE_DATA;
        else                               access |= FILE_READ_DATA | FILE_WRITE_DATA;

        /* 2. Map OS/2 Open Flags (fsOpenFlags) to NT Create Disposition flags */
        ULONG exist_action = fsOpenFlags & 0x03;
    ULONG create_action = fsOpenFlags & 0x10;

    if (exist_action == 1) {
        if (create_action) nt_disposition = FILE_OPEN_IF;
        else               nt_disposition = FILE_OPEN;
    } else if (exist_action == 2) {
        if (create_action) nt_disposition = FILE_OVERWRITE_IF;
        else               nt_disposition = FILE_OVERWRITE;
    } else {
        if (create_action) nt_disposition = FILE_CREATE;
        else               return 87;
    }

    /* 3. Execute path resolution pipeline */
    if (!resolve_os2_path_via_wine(pszFileName, &oa, &us)) {
        return 2; /* ERROR_FILE_NOT_FOUND */
    }

    LARGE_INTEGER *p_alloc_size = NULL;
    if (cbFile > 0 && nt_disposition != FILE_OPEN) {
        alloc_size.QuadPart = cbFile;
        p_alloc_size = &alloc_size;
    }

    /* 4. Use NtCreateFile instead of NtOpenFile to handle dynamic file creation semantically */

    status = NtCreateFile(&hFile,
                          access,
                          &oa,
                          &io_status,
                          p_alloc_size,
                          ulAttribute,
                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nt_disposition,
                          FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE,
                          NULL, 0);

    RtlFreeHeap(GetProcessHeap(), 0, us.Buffer);

    if (status == STATUS_SUCCESS) {
        *phFile = (ULONG)(uintptr_t)hFile;

        if (io_status.Information == FILE_OPENED)        *pulAction = 1; /* FILE_EXISTED */
            else if (io_status.Information == FILE_CREATED)   *pulAction = 2; /* FILE_CREATED */
                else if (io_status.Information == FILE_OVERWRITTEN || io_status.Information == FILE_SUPERSEDED) *pulAction = 3; /* FILE_TRUNCATED */

                    return NO_ERROR;
    }

    if (status == STATUS_OBJECT_NAME_COLLISION) return 80; /* ERROR_FILE_EXISTS */
        if (status == STATUS_ACCESS_DENIED)         return 5;  /* ERROR_ACCESS_DENIED */
            return 2; /* ERROR_FILE_NOT_FOUND */
                         }

                         APIRET CDECL os2_DosClose(ULONG hFile) {
                             if (hFile <= 2) return NO_ERROR;

                             NTSTATUS status = NtClose((HANDLE)(uintptr_t)hFile);
                             return (status == STATUS_SUCCESS) ? NO_ERROR : 6; /* ERROR_INVALID_HANDLE */
                         }

                         APIRET CDECL os2_DosDelete(const char* pszFileName, ULONG ulReserved) {
                             HANDLE hFile = NULL;
                             OBJECT_ATTRIBUTES oa;
                             UNICODE_STRING us;
                             IO_STATUS_BLOCK io_status;
                             NTSTATUS status;
                             FILE_DISPOSITION_INFORMATION disp_info;

                             if (!pszFileName) return 87;

                             if (!resolve_os2_path_via_wine(pszFileName, &oa, &us)) {
                                 return 2;
                             }

                             status = NtOpenFile(&hFile, DELETE | SYNCHRONIZE, &oa, &io_status,
                                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                                 FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);

                             RtlFreeHeap(GetProcessHeap(), 0, us.Buffer);

                             if (status != STATUS_SUCCESS) {
                                 if (status == STATUS_OBJECT_NAME_NOT_FOUND) return 2;
                                 return 5;
                             }

                             /* FIX: Switched field initializer to matching compiler suggestion */
                             disp_info.DoDeleteFile = TRUE;
                             status = NtSetInformationFile(hFile, &io_status, &disp_info, sizeof(disp_info), FileDispositionInformation);

                             NtClose(hFile);
                             return (status == STATUS_SUCCESS) ? NO_ERROR : 5;
                         }

APIRET CDECL os2_DosFindFirst(const char* pszFileSpec, PULONG phDir, ULONG ulAttribute,
                              PVOID pFindBuf, ULONG cbFindBuf, PULONG pcFindCount, ULONG ulInfoLevel) {
    HANDLE hDir = NULL;
    OBJECT_ATTRIBUTES oa;
    UNICODE_STRING us_dir;
    UNICODE_STRING us_mask = {0};
    ANSI_STRING ansi_mask;
    IO_STATUS_BLOCK io_status;
    NTSTATUS status;

    if (!pszFileSpec || !phDir || !pFindBuf || !pcFindCount || *pcFindCount == 0) {
        return 87; /* ERROR_INVALID_PARAMETER */
    }

    /* 1. Separa o caminho da diretoria e a máscara de pesquisa */
    char dir_part[MAX_PATH] = {0};
    char mask_part[MAX_PATH] = {0};
    lstrcpynA(dir_part, pszFileSpec, sizeof(dir_part));
    for (size_t i = 0; dir_part[i]; i++) {
        if (dir_part[i] == '/') dir_part[i] = '\\';
    }

    char* last_slash = strrchr(dir_part, '\\');
    if (last_slash) {
        lstrcpynA(mask_part, last_slash + 1, sizeof(mask_part));
        if (last_slash == dir_part || (last_slash == dir_part + 2 && dir_part[1] == ':')) {
            last_slash[1] = '\0'; /* Preserva "C:\" ou "\" */
        } else {
            *last_slash = '\0';
        }
    } else if (dir_part[0] != '\0' && dir_part[1] == ':') {
        lstrcpynA(mask_part, dir_part + 2, sizeof(mask_part));
        dir_part[2] = '.';
        dir_part[3] = '\0';
    } else {
        lstrcpynA(mask_part, dir_part, sizeof(mask_part));
        strcpy(dir_part, ".");
    }

    if (mask_part[0] == '\0' || strcmp(mask_part, "*.*") == 0) {
        strcpy(mask_part, "*");
    }

    if (!resolve_os2_path_via_wine(dir_part, &oa, &us_dir)) {
        return 3; /* ERROR_PATH_NOT_FOUND */
    }

    status = NtOpenFile(&hDir, FILE_LIST_DIRECTORY | SYNCHRONIZE, &oa, &io_status,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_DIRECTORY_FILE);
    RtlFreeHeap(GetProcessHeap(), 0, us_dir.Buffer);

    if (status != STATUS_SUCCESS) {
        return 3; /* ERROR_PATH_NOT_FOUND */
    }

    RtlInitAnsiString(&ansi_mask, mask_part);
    if (RtlAnsiStringToUnicodeString(&us_mask, &ansi_mask, TRUE) != STATUS_SUCCESS) {
        NtClose(hDir);
        return 8;
    }

    ULONG buf_size = 4096;
    BYTE* nt_buf = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, buf_size);
    if (!nt_buf) {
        RtlFreeUnicodeString(&us_mask);
        NtClose(hDir);
        return 8;
    }

    BOOLEAN restart = TRUE;
    while (1) {
        status = NtQueryDirectoryFile(hDir, NULL, NULL, NULL, &io_status, nt_buf, buf_size,
                                      FileBothDirectoryInformation, TRUE, &us_mask, restart);
        restart = FALSE;

        if (status != STATUS_SUCCESS) {
            break;
        }

        FILE_BOTH_DIR_INFORMATION* nt_info = (FILE_BOTH_DIR_INFORMATION*)nt_buf;
        if (os2_attr_matches(nt_info->FileAttributes, ulAttribute)) {
            PFILEFINDBUF3 os2_buf = (PFILEFINDBUF3)pFindBuf;
            memset(os2_buf, 0, sizeof(FILEFINDBUF3));
            fill_ffb3_from_nt(nt_info, os2_buf);

            os2_store_find_attr(hDir, ulAttribute);
            *phDir = (ULONG)(uintptr_t)hDir;
            *pcFindCount = 1;

            RtlFreeUnicodeString(&us_mask);
            RtlFreeHeap(GetProcessHeap(), 0, nt_buf);
            return NO_ERROR;
        }
    }

    RtlFreeUnicodeString(&us_mask);
    RtlFreeHeap(GetProcessHeap(), 0, nt_buf);
    NtClose(hDir);
    return 18; /* ERROR_NO_MORE_FILES */
}

APIRET CDECL os2_DosFindNext(ULONG hDir, PVOID pFindBuf, ULONG cbFindBuf, PULONG pcFindCount) {
    IO_STATUS_BLOCK io_status;
    ULONG buf_size = 4096;
    HANDLE nt_dir = (HANDLE)(uintptr_t)hDir;

    if (!pFindBuf || !pcFindCount || *pcFindCount == 0) {
        return 87;
    }

    BYTE* nt_buf = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, buf_size);
    if (!nt_buf) return 8;

    ULONG req_attr = os2_get_find_attr(nt_dir);

    while (1) {
        NTSTATUS status = NtQueryDirectoryFile(nt_dir, NULL, NULL, NULL, &io_status, nt_buf,
                                               buf_size, FileBothDirectoryInformation, TRUE, NULL, FALSE);
        if (status != STATUS_SUCCESS) {
            break;
        }

        FILE_BOTH_DIR_INFORMATION* nt_info = (FILE_BOTH_DIR_INFORMATION*)nt_buf;
        if (os2_attr_matches(nt_info->FileAttributes, req_attr)) {
            PFILEFINDBUF3 os2_buf = (PFILEFINDBUF3)pFindBuf;
            memset(os2_buf, 0, sizeof(FILEFINDBUF3));
            fill_ffb3_from_nt(nt_info, os2_buf);

            *pcFindCount = 1;
            RtlFreeHeap(GetProcessHeap(), 0, nt_buf);
            return NO_ERROR;
        }
    }

    RtlFreeHeap(GetProcessHeap(), 0, nt_buf);
    return 18; /* ERROR_NO_MORE_FILES */
}

                        
                                                       APIRET CDECL os2_DosSetFilePtr(ULONG hFile, LONG ib, ULONG method, PULONG ibActual) {
                                                           IO_STATUS_BLOCK io_status;
                                                           NTSTATUS status;
                                                           FILE_POSITION_INFORMATION pos_info;
                                                           HANDLE nt_handle = (HANDLE)(uintptr_t)hFile;
                                                           if (hFile <= 2) return 1;
                                                           if (method == 0) {       /* FILE_BEGIN */
                                                               pos_info.CurrentByteOffset.QuadPart = ib;
                                                           } else if (method == 1) { /* FILE_CURRENT */
                                                               FILE_POSITION_INFORMATION curr_pos;
                                                               status = NtQueryInformationFile(nt_handle, &io_status, &curr_pos, sizeof(curr_pos), FilePositionInformation);
                                                               if (status != STATUS_SUCCESS) return 6;
                                                               pos_info.CurrentByteOffset.QuadPart = curr_pos.CurrentByteOffset.QuadPart + ib;
                                                           } else if (method == 2) { /* FILE_END */
                                                               FILE_STANDARD_INFORMATION std_info;
                                                               status = NtQueryInformationFile(nt_handle, &io_status, &std_info, sizeof(std_info), FileStandardInformation);
                                                               if (status != STATUS_SUCCESS) return 6;
                                                               pos_info.CurrentByteOffset.QuadPart = std_info.EndOfFile.QuadPart + ib;
                                                           } else {
                                                               return 87;
                                                           }
                                                           status = NtSetInformationFile(nt_handle, &io_status, &pos_info, sizeof(pos_info), FilePositionInformation);
                                                           if (status == STATUS_SUCCESS) {
                                                               /* FIX: Dereferenced pointer assignation typecast fixes */
                                                               if (ibActual) *ibActual = (ULONG)pos_info.CurrentByteOffset.QuadPart;
                                                               return NO_ERROR;
                                                           }
                                                           /* FIX: Closed missing comment tags syntax block */
                                                           return 6; /* ERROR_INVALID_HANDLE */
                                                       }
                                                       APIRET CDECL os2_DosSetFileSize(ULONG hFile, ULONG cbSize) {
                                                           IO_STATUS_BLOCK io_status;
                                                           FILE_END_OF_FILE_INFORMATION eof_info;
                                                           NTSTATUS status;
                                                           HANDLE nt_handle = (HANDLE)(uintptr_t)hFile;
                                                           if (hFile <= 2) return 5;
                                                           eof_info.EndOfFile.QuadPart = cbSize;
                                                           status = NtSetInformationFile(nt_handle, &io_status, &eof_info, sizeof(eof_info), FileEndOfFileInformation);
                                                           return (status == STATUS_SUCCESS) ? NO_ERROR : 5;
                                                       }
                                                       APIRET CDECL os2_DosQueryFileInfo(ULONG hFile, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf) {
                                                           IO_STATUS_BLOCK io_status;
                                                           NTSTATUS status;
                                                           HANDLE nt_handle = (HANDLE)(uintptr_t)hFile;
                                                           if (!pBuf || cbBuf == 0) return 87;
                                                           if (ulInfoLevel == 1) { /* FIL_STANDARD */
                                                               FILE_STANDARD_INFORMATION std_info;
                                                               FILE_BASIC_INFORMATION bas_info;
                                                               status = NtQueryInformationFile(nt_handle, &io_status, &std_info, sizeof(std_info), FileStandardInformation);
                                                               if (status != STATUS_SUCCESS) return 6;
                                                               status = NtQueryInformationFile(nt_handle, &io_status, &bas_info, sizeof(bas_info), FileBasicInformation);
                                                               if (status != STATUS_SUCCESS) return 6;
                                                               memset(pBuf, 0, cbBuf);
                                                               /* FIX: Corrected dereferenced pointer type lvalue assignment layouts */
                                                               *(ULONG*)((BYTE*)pBuf + 12) = (ULONG)std_info.EndOfFile.QuadPart; /* cbFile */
                                                               *(ULONG*)((BYTE*)pBuf + 20) = (ULONG)bas_info.FileAttributes; /* attrFile */
                                                                return NO_ERROR;
                                                           }
                                                           /* FIX: Repaired open comment block layout expression errors */
                                                           return 124; /* ERROR_INVALID_LEVEL */
                                                           }
                                                           APIRET CDECL os2_DosQueryFileMode(const char* pszFileName, PULONG pulAttribute, ULONG ulReserved) {
                                                               OBJECT_ATTRIBUTES oa;
                                                               UNICODE_STRING us;
                                                               IO_STATUS_BLOCK io_status;
                                                               FILE_BASIC_INFORMATION bas_info;
                                                               NTSTATUS status;
                                                               HANDLE hFile;
                                                               if (!pszFileName || !pulAttribute) return 87;
                                                               if (!resolve_os2_path_via_wine(pszFileName, &oa, &us)) return 2;
                                                               status = NtOpenFile(&hFile, FILE_READ_ATTRIBUTES | SYNCHRONIZE, &oa, &io_status,
                                                                                   FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_SYNCHRONOUS_IO_NONALERT);
                                                               RtlFreeHeap(GetProcessHeap(), 0, us.Buffer);
                                                               if (status != STATUS_SUCCESS) return 2;
                                                               status = NtQueryInformationFile(hFile, &io_status, &bas_info, sizeof(bas_info), FileBasicInformation);
                                                               NtClose(hFile);
                                                               if (status == STATUS_SUCCESS) {
                                                                   *pulAttribute = (ULONG)bas_info.FileAttributes;
                                                                   return NO_ERROR;
                                                               }
                                                               return 5;
                                                           }
                                                           APIRET CDECL os2_DosSetFileMode(const char* pszFileName, ULONG ulAttribute, ULONG ulReserved) {
                                                               OBJECT_ATTRIBUTES oa;
                                                               UNICODE_STRING us;
                                                               IO_STATUS_BLOCK io_status;
                                                               FILE_BASIC_INFORMATION bas_info;
                                                               NTSTATUS status;
                                                               HANDLE hFile;
                                                               if (!pszFileName) return 87;
                                                               if (!resolve_os2_path_via_wine(pszFileName, &oa, &us)) return 2;
                                                               status = NtOpenFile(&hFile, FILE_WRITE_ATTRIBUTES | SYNCHRONIZE, &oa, &io_status,
                                                                                   FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_SYNCHRONOUS_IO_NONALERT);
                                                               RtlFreeHeap(GetProcessHeap(), 0, us.Buffer);
                                                               if (status != STATUS_SUCCESS) return 2;
                                                               memset(&bas_info, 0, sizeof(bas_info));
                                                               bas_info.FileAttributes = ulAttribute;
                                                               status = NtSetInformationFile(hFile, &io_status, &bas_info, sizeof(bas_info), FileBasicInformation);
                                                               NtClose(hFile);
                                                               return (status == STATUS_SUCCESS) ? NO_ERROR : 5;
                                                           }
                                                           APIRET CDECL os2_DosSetFileInfo(ULONG hFile, ULONG ulInfoLevel, PVOID pBuf, ULONG cbBuf) {
                                                               IO_STATUS_BLOCK io_status;
                                                               FILE_BASIC_INFORMATION bas_info;
                                                               NTSTATUS status;
                                                               HANDLE nt_handle = (HANDLE)(uintptr_t)hFile;
                                                               if (!pBuf || cbBuf == 0) return 87;
                                                               if (ulInfoLevel != 1) return 124;
                                                               memset(&bas_info, 0, sizeof(bas_info));
                                                               status = NtSetInformationFile(nt_handle, &io_status, &bas_info, sizeof(bas_info), FileBasicInformation);
                                                               return (status == STATUS_SUCCESS) ? NO_ERROR : 5;
                                                           }
                                                           APIRET CDECL os2_DosQueryHType(ULONG hFile, PULONG pulHandleType, PULONG pulFlagWord) {
                                                               IO_STATUS_BLOCK io_status;
                                                               FILE_FS_DEVICE_INFORMATION fs_dev;
                                                               NTSTATUS status;
                                                               HANDLE nt_handle;

                                                               if (!pulHandleType || !pulFlagWord) return 87; /* ERROR_INVALID_PARAMETER */

                                                                   /*
                                                                    * FIRST MODEL: Standard Handles Mapping on OS/2
                                                                    * No OS/2, 0=stdin, 1=stdout, 2=stderr. Need to obtain real Win32 host
                                                                    * hanbles from NT subsystem to query the correct information
                                                                    */
                                                                   if (hFile == 0) {
                                                                       nt_handle = GetStdHandle(STD_INPUT_HANDLE);
                                                                   } else if (hFile == 1) {
                                                                       nt_handle = GetStdHandle(STD_OUTPUT_HANDLE);
                                                                   } else if (hFile == 2) {
                                                                       nt_handle = GetStdHandle(STD_ERROR_HANDLE);
                                                                   } else {
                                                                       nt_handle = (HANDLE)(uintptr_t)hFile;
                                                                   }

                                                                   /* Safeguard: If Windows confirm sthat is a characters device (Console) */
                                                                   if (GetFileType(nt_handle) == FILE_TYPE_CHAR) {
                                                                       *pulHandleType = 1; /* HANDTYPE_DEVICE (Console/VIO) */
                                                                       *pulFlagWord = 0;
                                                                       return NO_ERROR;
                                                                   }

                                                                   /* Search using NTDLL Pipeline to Handles of Ficheiros/Pipes */
                                                                   status = NtQueryVolumeInformationFile(nt_handle, &io_status, &fs_dev, sizeof(fs_dev), 1); /* FileFsDeviceInformation = 1 */

                                                                   if (status == STATUS_SUCCESS) {
                                                                       if (fs_dev.DeviceType == FILE_DEVICE_DISK || fs_dev.DeviceType == FILE_DEVICE_DISK_FILE_SYSTEM) {
                                                                           *pulHandleType = 0; /* HANDTYPE_FILE (Disk File) */
                                                                       } else {
                                                                           *pulHandleType = 1; /* Secure fallback to console pipes  (Ex: wineconsole) */
                                                                       }
                                                                       *pulFlagWord = 0;
                                                                       return NO_ERROR;
                                                                   }

                                                                   /* If the handle are invalid or the query fails, try a last fallback using heuristics */
                                                                   if (hFile <= 2) {
                                                                       *pulHandleType = 1; /* Force Device to normal flux if NT fails */
                                                                       *pulFlagWord = 0;
                                                                       return NO_ERROR;
                                                                   }
                                                                   return 6; /* ERROR_INVALID_HANDLE */
                                                           }


/* DosSetPathInfo (#219) */
APIRET CDECL os2_DosSetPathInfo(const char* pszPathName, ULONG ulInfoLevel,
                                PVOID pInfoBuf, ULONG cbInfoBuf, ULONG flOptions) {
    if (!pszPathName || !pInfoBuf) return 87; /* ERROR_INVALID_PARAMETER */
    if (ulInfoLevel != 1) return 124;         /* ERROR_INVALID_LEVEL (FIL_STANDARD) */
    if (cbInfoBuf < 22) return 111;

            PFILESTATUS3 fs = (PFILESTATUS3)pInfoBuf;

    if (!SetFileAttributesA(pszPathName, fs->attrFile & 0x37)) {
        DWORD err = GetLastError();
        if (err == ERROR_PATH_NOT_FOUND) return 3;
        if (err == ERROR_ACCESS_DENIED)  return 5;
        return 2; /* ERROR_FILE_NOT_FOUND */
    }

    HANDLE hFile = CreateFileA(pszPathName, FILE_WRITE_ATTRIBUTES,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (hFile != INVALID_HANDLE_VALUE) {
        FILETIME ftCreate = {0}, ftAccess = {0}, ftWrite = {0};
        os2_dos_to_filetime(fs->fdateCreation,   fs->ftimeCreation,   &ftCreate);
        os2_dos_to_filetime(fs->fdateLastAccess, fs->ftimeLastAccess, &ftAccess);
        os2_dos_to_filetime(fs->fdateLastWrite,  fs->ftimeLastWrite,  &ftWrite);

        SetFileTime(hFile,
                    (ftCreate.dwLowDateTime || ftCreate.dwHighDateTime) ? &ftCreate : NULL,
                    (ftAccess.dwLowDateTime || ftAccess.dwHighDateTime) ? &ftAccess : NULL,
                    (ftWrite.dwLowDateTime  || ftWrite.dwHighDateTime)  ? &ftWrite  : NULL);
        CloseHandle(hFile);
    }

    return NO_ERROR;
}

/* DosQueryPathInfo (#223) */
APIRET CDECL os2_DosQueryPathInfo(const char* pszPathName, ULONG ulInfoLevel,
                                  PVOID pInfoBuf, ULONG cbInfoBuf) {

    WIN32_FILE_ATTRIBUTE_DATA fad;

    if (!pszPathName || !pInfoBuf) return 87; /* ERROR_INVALID_PARAMETER */
    if (ulInfoLevel != 1) return 124;         /* ERROR_INVALID_LEVEL (FIL_STANDARD) */
    if (cbInfoBuf < 22) return 111;         /* Accept FILESTATUS (22B) and FILESTATUS3 (24B) */

    if (!GetFileAttributesExA(pszPathName, GetFileExInfoStandard, &fad)) {
        DWORD err = GetLastError();
        if (err == ERROR_PATH_NOT_FOUND) return 3;
        return 2; /* ERROR_FILE_NOT_FOUND */
    }

    PFILESTATUS3 fs = (PFILESTATUS3)pInfoBuf;
    memset(pInfoBuf, 0, (cbInfoBuf >= sizeof(FILESTATUS3)) ? sizeof(FILESTATUS3) : 22);

    os2_filetime_to_dos(&fad.ftCreationTime,   &fs->fdateCreation,   &fs->ftimeCreation);
    os2_filetime_to_dos(&fad.ftLastAccessTime, &fs->fdateLastAccess, &fs->ftimeLastAccess);
    os2_filetime_to_dos(&fad.ftLastWriteTime,  &fs->fdateLastWrite,  &fs->ftimeLastWrite);

    fs->cbFile      = fad.nFileSizeLow;
    fs->cbFileAlloc = (fad.nFileSizeLow + 4095) & ~4095U;

    if (cbInfoBuf >= sizeof(FILESTATUS3)) {
        fs->attrFile = fad.dwFileAttributes & 0x37;
    } else {
        *(USHORT*)((BYTE*)pInfoBuf + 20) = (USHORT)(fad.dwFileAttributes & 0x37);
    }

    return NO_ERROR;
}


/* DosFindClose (#263) */
APIRET CDECL os2_DosFindClose(ULONG hDir) {
    if (!hDir || hDir == 0xFFFFFFFFU) return 6; /* ERROR_INVALID_HANDLE */
        os2_remove_find_attr((HANDLE)(uintptr_t)hDir);
        NTSTATUS status = NtClose((HANDLE)(uintptr_t)hDir);
    return (status == STATUS_SUCCESS) ? NO_ERROR : 6;
}

/* DosResetBuffer (#254) */
APIRET CDECL os2_DosResetBuffer(ULONG hFile) {
    if (hFile <= 2) return NO_ERROR;
    IO_STATUS_BLOCK io_status;
    NTSTATUS status = NtFlushBuffersFile((HANDLE)(uintptr_t)hFile, &io_status);
    return (status == STATUS_SUCCESS) ? NO_ERROR : 6;
}

/* DosCopy (#258) */
APIRET CDECL os2_DosCopy(const char* pszOld, const char* pszNew, ULONG option) {
    if (!pszOld || !pszNew) return 87; /* ERROR_INVALID_PARAMETER */
        /* Bit 0 (DCPY_EXISTING = 1): 1 = sobrescrever, 0 = falhar se existir */
        BOOL fail_if_exists = (option & 0x01) ? FALSE : TRUE;
    if (!CopyFileA(pszOld, pszNew, fail_if_exists)) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS) return 80;
        if (err == ERROR_ACCESS_DENIED) return 5;
        return 2; /* ERROR_FILE_NOT_FOUND */
    }
    return NO_ERROR;
}

/* DosMove (#271) */
APIRET CDECL os2_DosMove(const char* pszOld, const char* pszNew) {
    if (!pszOld || !pszNew) return 87; /* ERROR_INVALID_PARAMETER */
        if (!MoveFileA(pszOld, pszNew)) {
            DWORD err = GetLastError();
            if (err == ERROR_ALREADY_EXISTS) return 5;
            return 2; /* ERROR_FILE_NOT_FOUND */
        }
        return NO_ERROR;
}



                                                       /* =========================================================================
                                                        * 32-BIT EMULATED CORES (LX Subsystem File Operations Marshalling)
                                                        * ========================================================================= */

                                                       uint32_t os2_Dos32QueryFSInfo(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosQueryFSInfo(
                                                               args[0],                    /* ulDrive */
                                                               args[1],                    /* ulInfoLevel */
                                                               (PVOID)(uintptr_t)args[2],  /* pBuf */
                                                                                     args[3]                     /* cbBuf */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32Open(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosOpen(
                                                               (const char *)(uintptr_t)args[0], /* pszFileName */
                                                                              (PULONG)(uintptr_t)args[1],       /* phFile */
                                                                              (PULONG)(uintptr_t)args[2],       /* pulAction */
                                                                              args[3],                          /* cbFile */
                                                                              args[4],                          /* ulAttribute */
                                                                              args[5],                          /* fsOpenFlags */
                                                                              args[6],                          /* fsOpenMode */
                                                                              (PVOID)(uintptr_t)args[7]         /* pEABuf */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32Close(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosClose(args[0]);
                                                       }

                                                       uint32_t os2_Dos32Delete(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosDelete((const char *)(uintptr_t)args[0], args[1]);
                                                       }

                                                       uint32_t os2_Dos32FindFirst(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosFindFirst(
                                                               (const char *)(uintptr_t)args[0], /* pszFileSpec */
                                                                                   (PULONG)(uintptr_t)args[1],       /* phDir */
                                                                                   args[2],                          /* ulAttribute */
                                                                                   (PVOID)(uintptr_t)args[3],        /* pFindBuf */
                                                                                   args[4],                          /* cbFindBuf */
                                                                                   (PULONG)(uintptr_t)args[5],       /* pcFindCount */
                                                                                   args[6]                           /* ulInfoLevel */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32FindNext(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosFindNext(
                                                               args[0],                          /* hDir */
                                                               (PVOID)(uintptr_t)args[1],        /* pFindBuf */
                                                                                  args[2],                          /* cbFindBuf */
                                                                                  (PULONG)(uintptr_t)args[3]        /* pcFindCount */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32SetFilePtr(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosSetFilePtr(
                                                               args[0],                          /* hFile */
                                                               (LONG)args[1],                    /* ib */
                                                                                    args[2],                          /* method */
                                                                                    (PULONG)(uintptr_t)args[3]        /* ibActual */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32SetFileSize(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosSetFileSize(args[0], args[1]);
                                                       }

                                                       uint32_t os2_Dos32QueryFileInfo(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosQueryFileInfo(
                                                               args[0],                          /* hFile */
                                                               args[1],                          /* ulInfoLevel */
                                                               (PVOID)(uintptr_t)args[2],        /* pBuf */
                                                                                       args[3]                           /* cbBuf */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32QueryFileMode(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosQueryFileMode(
                                                               (const char *)(uintptr_t)args[0], /* pszFileName */
                                                                                       (PULONG)(uintptr_t)args[1],       /* pulAttribute */
                                                                                       args[2]                           /* ulReserved */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32SetFileMode(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosSetFileMode(
                                                               (const char *)(uintptr_t)args[0], /* pszFileName */
                                                                                     args[1],                          /* ulAttribute */
                                                                                     args[2]                           /* ulReserved */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32SetFileInfo(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosSetFileInfo(
                                                               args[0],                          /* hFile */
                                                               args[1],                          /* ulInfoLevel */
                                                               (PVOID)(uintptr_t)args[2],        /* pBuf */
                                                                                     args[3]                           /* cbBuf */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32QueryHType(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosQueryHType(
                                                               args[0],                          /* hFile */
                                                               (PULONG)(uintptr_t)args[1],       /* pulHandleType */
                                                                                    (PULONG)(uintptr_t)args[2]        /* pulFlagWord */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32SetPathInfo(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosSetPathInfo(
                                                               (const char *)(uintptr_t)args[0], /* pszPathName */
                                                                                     args[1],                          /* ulInfoLevel */
                                                                                     (PVOID)(uintptr_t)args[2],        /* pInfoBuf */
                                                                                     args[3],                          /* cbInfoBuf */
                                                                                     args[4]                           /* flOptions */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32QueryPathInfo(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosQueryPathInfo(
                                                               (const char *)(uintptr_t)args[0], /* pszPathName */
                                                                                       args[1],                          /* ulInfoLevel */
                                                                                       (PVOID)(uintptr_t)args[2],        /* pInfoBuf */
                                                                                       args[3]                           /* cbInfoBuf */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32FindClose(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosFindClose(args[0]);
                                                       }

                                                       uint32_t os2_Dos32ResetBuffer(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosResetBuffer(args[0]);
                                                       }

                                                       uint32_t os2_Dos32Copy(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosCopy(
                                                               (const char *)(uintptr_t)args[0], /* pszOld */
                                                                              (const char *)(uintptr_t)args[1], /* pszNew */
                                                                              args[2]                           /* option */
                                                           );
                                                       }

                                                       uint32_t os2_Dos32Move(CPU386_STATE *cpu) {
                                                           uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                           return os2_DosMove(
                                                               (const char *)(uintptr_t)args[0], /* pszOld */
                                                                              (const char *)(uintptr_t)args[1]  /* pszNew */
                                                           );
                                                       }


                                                       /* =========================================================================
                                                        * 16-BIT EMULATED CORES (NE Subsystem File Operations Marshalling)
                                                        * ========================================================================= */
                                                       uint16_t os2_Dos16Open(CPU286_Context* ctx) {
                                                           uint16_t name_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
                                                           uint16_t name_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
                                                           uint16_t hfile_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                                                           uint16_t hfile_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                                                           uint16_t action_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                                                           uint16_t action_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           uint32_t cbFile     = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t ulAttr     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t openFlags  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t openMode   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           const char* host_name = (const char*)mode16to32(name_sel, name_off);
                                                           uint16_t* host_hfile  = (uint16_t*)mode16to32(hfile_sel, hfile_off);
                                                           uint16_t* host_action = (uint16_t*)mode16to32(action_sel, action_off);
                                                           if (!host_name || !host_hfile || !host_action) return 87;
                                                           ULONG hfile32 = 0;
                                                           ULONG action32 = 0;
                                                           APIRET rc = os2_DosOpen(host_name, &hfile32, &action32, cbFile, (ULONG)ulAttr, (ULONG)openFlags, (ULONG)openMode, NULL);
                                                           if (rc == NO_ERROR) {
                                                               *host_hfile  = (uint16_t)hfile32;
                                                               *host_action = (uint16_t)action32;
                                                           }
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16Close(CPU286_Context* ctx) {
                                                           uint16_t hFile = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           APIRET rc = os2_DosClose((ULONG)hFile);
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16Delete(CPU286_Context* ctx) {
                                                           uint16_t name_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t name_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint32_t reserved = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           const char* host_name = (const char*)mode16to32(name_sel, name_off);
                                                           if (!host_name) return 87;
                                                           APIRET rc = os2_DosDelete(host_name, reserved);
                                                           return (uint16_t)rc;
                                                       }
                                                       /* Dos16FindFirst (#64) - Pascal: (PSZ pszFileSpec, PHDIR phDir, USHORT usAttribute,
                                                        * PFILEFINDBUF pFindBuf, USHORT cbBuf, PUSHORT pcSearch, ULONG ulReserved) -> 24 bytes */
                                                       uint16_t os2_Dos16FindFirst(CPU286_Context* ctx) {
                                                           uint16_t spec_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 22);
                                                           uint16_t spec_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
                                                           uint16_t hdir_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
                                                           uint16_t hdir_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                                                           uint16_t attr      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                                                           uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                                                           uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           uint16_t cbBuf     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t count_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t count_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint32_t reserved  = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                           if (reserved != 0) return 87; /* ERROR_INVALID_PARAMETER */

                                                               const char* host_spec = (const char*)mode16to32(spec_sel, spec_off);
                                                           uint16_t* host_hdir   = (uint16_t*)mode16to32(hdir_sel, hdir_off);
                                                           void* host_buf        = mode16to32(buf_sel, buf_off);
                                                           uint16_t* host_count  = (uint16_t*)mode16to32(count_sel, count_off);

                                                           if (!host_spec || !host_hdir || !host_buf || !host_count) return 87;

                                                           ULONG hdir32  = (*host_hdir == 0xFFFF) ? 0xFFFFFFFFUL : (ULONG)*host_hdir;
                                                           ULONG count32 = 1;
                                                           FILEFINDBUF3 tmp32 = { 0 };

                                                           APIRET rc = os2_DosFindFirst(host_spec, &hdir32, (ULONG)attr, &tmp32, sizeof(tmp32), &count32, 1);
                                                           if (rc == NO_ERROR) {
                                                               rc = convert_ffb3_to_ffb16(&tmp32, host_buf, cbBuf);
                                                               if (rc == NO_ERROR) {
                                                                   *host_hdir  = (uint16_t)hdir32;
                                                                   *host_count = (uint16_t)count32;
                                                               } else {
                                                                   os2_DosFindClose(hdir32);
                                                               }
                                                           }
                                                           return (uint16_t)rc;
                                                       }

                                                       /* Dos16FindNext (#65) - Pascal: (HDIR hDir, PFILEFINDBUF pFindBuf, USHORT cbBuf, PUSHORT pcSearch) -> 12 bytes */
                                                       uint16_t os2_Dos16FindNext(CPU286_Context* ctx) {
                                                           uint16_t hDir      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t cbBuf     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t count_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t count_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                           void* host_buf       = mode16to32(buf_sel, buf_off);
                                                           uint16_t* host_count = (uint16_t*)mode16to32(count_sel, count_off);
                                                           if (!host_buf || !host_count) return 87;

                                                           ULONG count32 = 1;
                                                           FILEFINDBUF3 tmp32 = { 0 };

                                                           APIRET rc = os2_DosFindNext((ULONG)hDir, &tmp32, sizeof(tmp32), &count32);
                                                           if (rc == NO_ERROR) {
                                                               rc = convert_ffb3_to_ffb16(&tmp32, host_buf, cbBuf);
                                                               if (rc == NO_ERROR) {
                                                                   *host_count = (uint16_t)count32;
                                                               }
                                                           }
                                                           return (uint16_t)rc;
                                                       }

                                                       uint16_t os2_Dos16ChgFilePtr(CPU286_Context* ctx) {
                                                           uint16_t hFile      = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           int32_t  ib         = *(int32_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t method     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t ibAct_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t ibAct_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           uint32_t* host_actual = (uint32_t*)mode16to32(ibAct_sel, ibAct_off);
                                                           ULONG actual32 = 0;
                                                           if (!host_actual) return 87;
                                                           APIRET rc = os2_DosSetFilePtr((ULONG)hFile, (LONG)ib, (ULONG)method, &actual32);
                                                           if (rc == NO_ERROR) {
                                                               *host_actual = (uint32_t)actual32;
                                                           }
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16NewSize(CPU286_Context* ctx) {
                                                           uint16_t hFile  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint32_t cbSize = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           APIRET rc = os2_DosSetFileSize((ULONG)hFile, (ULONG)cbSize);
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16QFHandState(CPU286_Context* ctx) {
                                                           uint16_t hFile     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t pStat_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t pStat_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           uint16_t* host_state = (uint16_t*)mode16to32(pStat_sel, pStat_off);
                                                           if (!host_state) return 87;
                                                           *host_state = 0x0000;
                                                           return 0;
                                                       }
                                                       uint16_t os2_Dos16QFileMode(CPU286_Context* ctx) {
                                                           uint16_t name_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           uint16_t name_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t attr_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t attr_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint32_t reserved  = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           const char* host_name = (const char*)mode16to32(name_sel, name_off);
                                                           uint16_t* host_attr   = (uint16_t*)mode16to32(attr_sel, attr_off);
                                                           ULONG attr32 = 0;
                                                           if (!host_name || !host_attr) return 87;
                                                           APIRET rc = os2_DosQueryFileMode(host_name, &attr32, reserved);
                                                           if (rc == NO_ERROR) *host_attr = (uint16_t)attr32;
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16SetFileMode(CPU286_Context* ctx) {
                                                           uint16_t name_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t name_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t attr     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint32_t reserved = *(uint32_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           const char* host_name = (const char*)mode16to32(name_sel, name_off);
                                                           if (!host_name) return 87;
                                                           APIRET rc = os2_DosSetFileMode(host_name, (ULONG)attr, reserved);
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16SetFileInfo(CPU286_Context* ctx) {
                                                           uint16_t hFile     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t level     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t buf_sel   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t buf_off   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t cbBuf     = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           void* host_buf = mode16to32(buf_sel, buf_off);
                                                           if (!host_buf) return 87;
                                                           APIRET rc = os2_DosSetFileInfo((ULONG)hFile, (ULONG)level, host_buf, (ULONG)cbBuf);
                                                           return (uint16_t)rc;
                                                       }
                                                       uint16_t os2_Dos16QHandType(CPU286_Context* ctx) {
                                                           uint16_t hFile    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t type_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t type_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t attr_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t attr_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                           uint16_t* host_type = (uint16_t*)mode16to32(type_sel, type_off);
                                                           uint16_t* host_attr = (uint16_t*)mode16to32(attr_sel, attr_off);

                                                           uint8_t check1 = (!host_type) ? 0 : 1;
                                                           uint8_t check2 = (!host_attr) ? 0 : 1;
                                                           uint8_t test = (!host_type || !host_attr);

                                                           if (!host_type || !host_attr) return 87;

                                                           ULONG type32 = 0;
                                                           ULONG attr32 = 0;
                                                           APIRET rc;

                                                           /* BUG FIX:
                                                            * If the program request the handle 0, 1 ou 2, prepare the NT subsystem
                                                            * while forcing the Console TTY mapping */
                                                           if (hFile <= 2) {
                                                               type32 = 1; /* HANDTYPE_DEVICE */
                                                               attr32 = (hFile == 0) ? 0x0081 : 0x0082; /* ISDEV | STDIN/STDOUT */
                                                               rc = NO_ERROR;
                                                           } else {
                                                               /* If it is a normal file, recall to the main API function */
                                                               rc = os2_DosQueryHType((ULONG)hFile, &type32, &attr32);
                                                           }

                                                           if (rc == NO_ERROR) {
                                                               *host_type = (uint16_t)type32;
                                                               *host_attr = (uint16_t)attr32;
                                                           }

                                                           /* FIX: Now the log will display the correct information */
                                                           printf("[DOSCALLS 16-BIT] Dos16QHandType called with return %i, host type 0x%04X and attribute 0x%04X\n", rc, *host_type, *host_attr);

                                                           return (uint16_t)rc;
                                                       }

                                                       /* Dos16Move (#67) - Pascal: (PSZ pszOld, PSZ pszNew, ULONG ulReserved) -> 12 bytes */
                                                       uint16_t os2_Dos16Move(CPU286_Context* ctx) {
                                                           uint16_t old_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                           uint16_t old_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t new_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t new_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           /* [sp + 0..3] = ulReserved (ULONG) */

                                                           const char* host_old = (const char*)mode16to32(old_sel, old_off);
                                                           const char* host_new = (const char*)mode16to32(new_sel, new_off);

                                                           if (!host_old || !host_new) return 87; /* ERROR_INVALID_PARAMETER */

                                                               return (uint16_t)os2_DosMove(host_old, host_new);
                                                       }

                                                       /* Ordinal #56: USHORT APIENTRY Dos16BufReset(HFILE hFile) -> 2 bytes */
                                                       uint16_t os2_Dos16BufReset(CPU286_Context* ctx) {
                                                           uint16_t hFile = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           return (uint16_t)os2_DosResetBuffer((ULONG)hFile);
                                                       }

                                                       /* Ordinal #63: USHORT APIENTRY Dos16FindClose(HDIR hDir) -> 2 bytes */
                                                       uint16_t os2_Dos16FindClose(CPU286_Context* ctx) {
                                                           uint16_t hDir = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                           return (uint16_t)os2_DosFindClose((ULONG)hDir);
                                                       }

                                                       /* Ordinal #76: USHORT APIENTRY Dos16QFSInfo(USHORT usDrive, USHORT usLevel, PBYTE pbBuf, USHORT cbBuf) -> 10 bytes */
                                                       uint16_t os2_Dos16QFSInfo(CPU286_Context* ctx) {
                                                           uint16_t usDrive = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                           uint16_t usLevel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                           uint16_t buf_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                           uint16_t buf_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                           uint16_t cbBuf   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                           void* host_buf = mode16to32(buf_sel, buf_off);
                                                           if (!host_buf) return 87;

                                                           return (uint16_t)os2_DosQueryFSInfo((ULONG)usDrive, (ULONG)usLevel, host_buf, (ULONG)cbBuf);
                                                       }
