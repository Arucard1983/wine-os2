/*
 *  msg.c - OS/2 16/32-bit Message Management Subsystem Simulation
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
#include "wineos2_msgdb.h"

OS2_LDT_ENTRY* virtual_ldt = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

#define ERROR_MR_MSG_TOO_LONG      316
#define ERROR_MR_MID_NOT_FOUND     317
#define ERROR_MR_UN_ACC_MSGF       318
#define ERROR_MR_INV_MSGF_FORMAT   319
#define ERROR_MR_INV_IVCOUNT       320

/* =========================================================================
 * INTERNAL HELPER: OS/2 .MSG FILE PARSER & %1..%9 SUBSTITUTION ENGINE
 * ========================================================================= */

/* Extracts raw message text and component prefix from an IBM OS/2 .MSG file (\xFFMKMSGF) */
static BOOL msg_lookup_in_file(const char* filename, ULONG msg_id,
                               char* out_comp, char* out_type,
                               char* out_raw, size_t max_out) {
    char full_path[MAX_PATH];
    if (!filename || !out_raw || max_out == 0) return FALSE;

    if (SearchPathA(NULL, filename, NULL, MAX_PATH, full_path, NULL) == 0) {
        if (SearchPathA("C:\\OS2\\SYSTEM;.;C:\\OS2", filename, NULL, MAX_PATH, full_path, NULL) == 0) {
            return FALSE;
        }
    }

    FILE* f = fopen(full_path, "rb");
    if (!f) return FALSE;

    uint8_t hdr[32];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return FALSE;
    }

    /* Official OS/2 Message File signature: 0xFF "MKMSGF\0" */
    if (hdr[0] != 0xFF || memcmp(&hdr[1], "MKMSGF", 6) != 0) {
        fclose(f);
        return FALSE;
    }

    if (out_comp) {
        memcpy(out_comp, &hdr[8], 3);
        out_comp[3] = '\0';
    }

    uint16_t num_msgs   = *(uint16_t*)&hdr[11];
    uint16_t first_msg  = *(uint16_t*)&hdr[13];
    uint8_t  is_16bit   = hdr[15]; /* 0 = 32-bit offsets, 1 = 16-bit offsets */
    uint16_t version    = *(uint16_t*)&hdr[16];
    uint16_t table_off  = (version >= 2) ? *(uint16_t*)&hdr[18] : 32;

    if (msg_id < first_msg || msg_id >= (ULONG)(first_msg + num_msgs)) {
        fclose(f);
        return FALSE;
    }

    ULONG idx = msg_id - first_msg;
    uint32_t msg_offset = 0;
    uint32_t next_offset = 0;

    if (is_16bit) {
        fseek(f, table_off + (idx * 2), SEEK_SET);
        uint16_t off16 = 0, next16 = 0;
        if (fread(&off16, 2, 1, f) != 1) { fclose(f); return FALSE; }
        msg_offset = off16;
        if (idx + 1 < num_msgs && fread(&next16, 2, 1, f) == 1) {
            next_offset = next16;
        }
    } else {
        fseek(f, table_off + (idx * 4), SEEK_SET);
        if (fread(&msg_offset, 4, 1, f) != 1) { fclose(f); return FALSE; }
        if (idx + 1 < num_msgs && fread(&next_offset, 4, 1, f) == 1) {
            /* next_offset loaded */
        }
    }

    fseek(f, msg_offset, SEEK_SET);
    char type_char = 0;
    if (fread(&type_char, 1, 1, f) != 1 || type_char == '?') {
        fclose(f);
        return FALSE;
    }
    if (out_type) *out_type = type_char;

    size_t to_read = max_out - 1;
    if (next_offset > msg_offset + 1) {
        size_t exact_len = (size_t)(next_offset - (msg_offset + 1));
        if (exact_len < to_read) to_read = exact_len;
    }

    size_t read_len = fread(out_raw, 1, to_read, f);
    out_raw[read_len] = '\0';
    fclose(f);
    return (read_len > 0);
}


/* Replaces %1..%9 placeholders in src_msg using pTable[0..cTable-1] */
static ULONG msg_format_insert(const char* src_msg, ULONG src_len,
                               char** pTable, ULONG cTable,
                               PBYTE pBuf, ULONG cbBuf) {
    ULONG out_pos = 0;
    for (ULONG i = 0; i < src_len && out_pos < cbBuf; i++) {
        if (src_msg[i] == '%' && (i + 1) < src_len) {
            char next = src_msg[i + 1];
            if (next >= '1' && next <= '9') {
                ULONG arg_idx = (ULONG)(next - '1');
                if (pTable && arg_idx < cTable && pTable[arg_idx]) {
                    const char* ins = pTable[arg_idx];
                    size_t ins_len = strlen(ins);
                    size_t to_copy = (out_pos + ins_len <= cbBuf) ? ins_len : (cbBuf - out_pos);
                    memcpy(pBuf + out_pos, ins, to_copy);
                    out_pos += (ULONG)to_copy;
                }
                i++; /* Skip digit */
                continue;
            } else if (next == '0') {
                /* %0 suppresses trailing CR/LF in OS/2 messages */
                i++;
                break;
            }
        }
        pBuf[out_pos++] = (BYTE)src_msg[i];
    }
    return out_pos;
                               }

                               /* =========================================================================
                                * 32-BIT NATIVE CORES (LX Subsystem - Official MSG APIs)
                                * ========================================================================= */

                               /* DosInsertMessage (#5) */
                               APIRET CDECL os2_DosInsertMessage(char** pTable, ULONG cTable, const char* pszMsg,
                                                                 ULONG cbMsg, PBYTE pBuf, ULONG cbBuf, PULONG pcbMsg) {
                                   if (!pszMsg || !pBuf || cbBuf == 0 || !pcbMsg) return 87; /* ERROR_INVALID_PARAMETER */
                                       if (cTable > 9) return ERROR_MR_INV_IVCOUNT;

                                       ULONG written = msg_format_insert(pszMsg, cbMsg, pTable, cTable, pBuf, cbBuf);
                                   *pcbMsg = written;
                                   if (written < cbBuf) pBuf[written] = '\0';
                                   return NO_ERROR;
                              }

 /* DosTrueGetMessage (#6) */
APIRET CDECL os2_DosTrueGetMessage(char** pTable, ULONG cTable, PBYTE pBuf, ULONG cbBuf,
                                   ULONG msgnumber, const char* pszFileName, PULONG pcbMsg) {
    if (!pBuf || cbBuf == 0 || !pcbMsg) return 87;
    if (cTable > 9) return ERROR_MR_INV_IVCOUNT;

    char comp[4] = "SYS";
    char msg_type = 'E';
    char file_text[1024] = {0};
    char raw_msg[1100] = {0};

    if (msg_lookup_in_file(pszFileName, msgnumber, comp, &msg_type, file_text, sizeof(file_text))) {
        /* OS/2 prepends "SYS0002: " for Error/Warning/Info messages (types E, W, I) */
        if (msg_type == 'E' || msg_type == 'W' || msg_type == 'I') {
            snprintf(raw_msg, sizeof(raw_msg), "%s%04lu: %s", comp, msgnumber, file_text);
        } else {
            lstrcpynA(raw_msg, file_text, sizeof(raw_msg));
        }
    } else {
        const OS2_BUILTIN_MSG *builtin = os2_lookup_builtin_msg("SYS", msgnumber);
        if (builtin) {
            lstrcpynA(raw_msg, builtin->short_msg, sizeof(raw_msg));
        } else {
            int pos = snprintf(raw_msg, sizeof(raw_msg), "SYS%04lu: ", msgnumber);
            for (ULONG i = 0; i < cTable && pos < (int)sizeof(raw_msg) - 16; i++) {
                if (pTable && pTable[i]) {
                    pos += snprintf(raw_msg + pos, sizeof(raw_msg) - pos, "[%lu]=%s ", i + 1, pTable[i]);
                }
            }
            snprintf(raw_msg + pos, sizeof(raw_msg) - pos, "\r\n");
        }
    }

    ULONG written = msg_format_insert(raw_msg, (ULONG)strlen(raw_msg), pTable, cTable, pBuf, cbBuf);
    *pcbMsg = written;
    if (written < cbBuf) pBuf[written] = '\0';

    return NO_ERROR;
}

                                                                 

                                                                                                /* DosPutMessage (#4) */
                                                                                                APIRET CDECL os2_DosPutMessage(ULONG hFile, ULONG cbMsg, PBYTE pBuf) {
                                                                                                    if (!pBuf && cbMsg > 0) return 87;
                                                                                                    if (cbMsg == 0) return NO_ERROR;

                                                                                                    HANDLE hOut = (hFile == 1) ? GetStdHandle(STD_OUTPUT_HANDLE) :
                                                                                                    (hFile == 2) ? GetStdHandle(STD_ERROR_HANDLE) :
                                                                                                    (HANDLE)(uintptr_t)hFile;

                                                                                                    DWORD written = 0;
                                                                                                    if (WriteFile(hOut, pBuf, cbMsg, &written, NULL)) {
                                                                                                        return NO_ERROR;
                                                                                                    }
                                                                                                    return 5; /* ERROR_ACCESS_DENIED */
                                                                                                }

                                                                                                /* =========================================================================
                                                                                                 * 16-BIT EMULATED CORES (NE Subsystem - Pascal Stack Marshalling)
                                                                                                 * ========================================================================= */

                                                                                                /* Dos16GetMessage (#4) - Pascal: (PCHAR* pTable, USHORT cTable, PBYTE pBuf, USHORT cbBuf, USHORT msgNum, PSZ pszFile, PUSHORT pcbMsg) -> 22 bytes */
                                                                                                uint16_t os2_Dos16TrueGetMessage(CPU286_Context* ctx) {
                                                                                                    uint16_t tbl_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
                                                                                                    uint16_t tbl_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
                                                                                                    uint16_t cTable   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                                                                                                    uint16_t buf_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                                                                                                    uint16_t buf_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                                                                                                    uint16_t cbBuf    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                                                                    uint16_t msgNum   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                                                                    uint16_t file_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                                                                    uint16_t file_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                                                                    uint16_t pcb_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                                                                    uint16_t pcb_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                                                                    BYTE* host_buf        = (BYTE*)mode16to32(buf_sel, buf_off);
                                                                                                    const char* host_file = file_sel ? (const char*)mode16to32(file_sel, file_off) : NULL;
                                                                                                    uint16_t* host_pcb    = (uint16_t*)mode16to32(pcb_sel, pcb_off);

                                                                                                    if (!host_buf || !host_pcb || cTable > 9) return 87;

                                                                                                    /* Convert 16:16 far pointer array pTable into flat host pointers */
                                                                                                    char* flat_table[9] = {0};
                                                                                                    if (tbl_sel && cTable > 0) {
                                                                                                        OS2_SEGPTR* tbl16 = (OS2_SEGPTR*)mode16to32(tbl_sel, tbl_off);
                                                                                                        if (tbl16) {
                                                                                                            for (uint16_t i = 0; i < cTable; i++) {
                                                                                                                uint16_t s = (uint16_t)(tbl16[i] >> 16);
                                                                                                                uint16_t o = (uint16_t)(tbl16[i] & 0xFFFF);
                                                                                                                flat_table[i] = s ? (char*)mode16to32(s, o) : NULL;
                                                                                                            }
                                                                                                        }
                                                                                                    }

                                                                                                    ULONG cbMsg32 = 0;
                                                                                                    APIRET rc = os2_DosTrueGetMessage(flat_table, (ULONG)cTable, host_buf, (ULONG)cbBuf, (ULONG)msgNum, host_file, &cbMsg32);
                                                                                                    if (rc == NO_ERROR) *host_pcb = (uint16_t)cbMsg32;
                                                                                                    return (uint16_t)rc;
                                                                                                }

                                                                                                /* Dos16InsertMessage (#5) - Pascal: (PCHAR* pTable, USHORT cTable, PSZ pszMsg, USHORT cbMsg, PBYTE pBuf, USHORT cbBuf, PUSHORT pcbMsg) -> 22 bytes */
                                                                                                uint16_t os2_Dos16InsMessage(CPU286_Context* ctx) {
                                                                                                    uint16_t tbl_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 20);
                                                                                                    uint16_t tbl_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 18);
                                                                                                    uint16_t cTable   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 16);
                                                                                                    uint16_t msg_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 14);
                                                                                                    uint16_t msg_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 12);
                                                                                                    uint16_t cbMsg    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 10);
                                                                                                    uint16_t buf_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 8);
                                                                                                    uint16_t buf_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                                                                    uint16_t cbBuf    = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                                                                    uint16_t pcb_sel  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                                                                    uint16_t pcb_off  = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);

                                                                                                    const char* host_msg = (const char*)mode16to32(msg_sel, msg_off);
                                                                                                    BYTE* host_buf       = (BYTE*)mode16to32(buf_sel, buf_off);
                                                                                                    uint16_t* host_pcb   = (uint16_t*)mode16to32(pcb_sel, pcb_off);

                                                                                                    if (!host_msg || !host_buf || !host_pcb || cTable > 9) return 87;
                                                                                                    char* flat_table[9] = {0};
                                                                                                    if (tbl_sel && cTable > 0) {
                                                                                                        OS2_SEGPTR* tbl16 = (OS2_SEGPTR*)mode16to32(tbl_sel, tbl_off);
                                                                                                        if (tbl16) {
                                                                                                            for (uint16_t i = 0; i < cTable; i++) {
                                                                                                                uint16_t s = (uint16_t)(tbl16[i] >> 16);
                                                                                                                uint16_t o = (uint16_t)(tbl16[i] & 0xFFFF);
                                                                                                                flat_table[i] = s ? (char*)mode16to32(s, o) : NULL;
                                                                                                            }
                                                                                                        }
                                                                                                    }
                                                                                                    ULONG cbOut32 = 0;
                                                                                                    APIRET rc = os2_DosInsertMessage(flat_table, (ULONG)cTable, host_msg, (ULONG)cbMsg, host_buf, (ULONG)cbBuf, &cbOut32);
                                                                                                    if (rc == NO_ERROR) *host_pcb = (uint16_t)cbOut32;
                                                                                                    return (uint16_t)rc;
                                                                                                }
                                                                                                /* Dos16PutMessage (#6) - Pascal: (HFILE hFile, USHORT cbMsg, PBYTE pBuf) -> 8 bytes */
                                                                                                 uint16_t os2_Dos16PutMessage(CPU286_Context* ctx) {
                                                                                                 uint16_t hFile   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 6);
                                                                                                 uint16_t cbMsg   = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 4);
                                                                                                 uint16_t buf_sel = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 2);
                                                                                                 uint16_t buf_off = *(uint16_t*)mode16to32(ctx->ss, ctx->sp + 0);
                                                                                                 BYTE* host_buf = (BYTE*)mode16to32(buf_sel, buf_off);
                                                                                                 if (!host_buf && cbMsg > 0) return 87;
                                                                                                 return (uint16_t)os2_DosPutMessage((ULONG)hFile, (ULONG)cbMsg, host_buf);
                                                                                                 }
                                                                                                 /* =========================================================================
                                                                                                  • * 32-BIT EMULATED CORES (LX Subsystem - _System Stack Marshalling)
                                                                                                  • ========================================================================= */
                                                                                                 uint32_t os2_Dos32TrueGetMessage(CPU386_STATE *cpu) {
                                                                                                     uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                                                                     return os2_DosTrueGetMessage(
                                                                                                         (char **)(uintptr_t)args[0],
                                                                                                                              args[1],
                                                                                                                              (PBYTE)(uintptr_t)args[2],
                                                                                                                              args[3],
                                                                                                                              args[4],
                                                                                                                              (const char *)(uintptr_t)args[5],
                                                                                                                              (PULONG)(uintptr_t)args[6]
                                                                                                     );
                                                                                                 }
                                                                                                 uint32_t os2_Dos32InsertMessage(CPU386_STATE *cpu) {
                                                                                                     uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                                                                     return os2_DosInsertMessage(
                                                                                                         (char **)(uintptr_t)args[0],
                                                                                                                                 args[1],
                                                                                                                                 (const char *)(uintptr_t)args[2],
                                                                                                                                 args[3],
                                                                                                                                 (PBYTE)(uintptr_t)args[4],
                                                                                                                                 args[5],
                                                                                                                                 (PULONG)(uintptr_t)args[6]
                                                                                                     );
                                                                                                 }
                                                                                                 uint32_t os2_Dos32PutMessage(CPU386_STATE *cpu) {
                                                                                                     uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
                                                                                                     return os2_DosPutMessage(args[0], args[1], (PBYTE)(uintptr_t)args[2]);
                                                                                                 }
                                                                                                 /* =========================================================================
                                                                                                  • * SUBSYSTEM INITIALIZATION - AUTONOMOUS BOOTSTRAP PIPELINE
                                                                                                  • ========================================================================= */
                                                                                                 BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
                                                                                                     if (fdwReason == DLL_PROCESS_ATTACH) {
                                                                                                         HMODULE hCore;
                                                                                                         PFN_wineos2_register_callgate pfnRegister;
                                                                                                         PFN_wineos2_get_ldt_ptr pfnGetLdt;
                                                                                                         PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
                                                                                                         PFN_wineos2_register_syscall32 pfnRegister32;
                                                                                                         DisableThreadLibraryCalls(hinstDLL);
                                                                                                         hCore = GetModuleHandleA(NULL);
                                                                                                         if (!hCore) return FALSE;
                                                                                                         pfnGetLdt = (PFN_wineos2_get_ldt_ptr)GetProcAddress(hCore, "wineos2_get_ldt_ptr");
                                                                                                         if (pfnGetLdt) virtual_ldt = (OS2_LDT_ENTRY*)pfnGetLdt();
                                                                                                         pfnRegister = (PFN_wineos2_register_callgate)GetProcAddress(hCore, "wineos2_register_callgate");
                                                                                                         if (!pfnRegister) return FALSE;
                                                                                                         pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
                                                                                                         if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();
                                                                                                         pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
                                                                                                         if (!pfnRegister32) return FALSE;

                                                                                                         /* 16-bit NE Callgates (Official MSG Ordinals) */
                                                                                                         pfnRegister("MSG", 1, "DOSPUTMESSAGE",    8,  os2_Dos16PutMessage);
                                                                                                         pfnRegister("MSG", 2, "DOSTRUEGETMESSAGE",22, os2_Dos16TrueGetMessage);
                                                                                                         pfnRegister("MSG", 3, "DOSINSERTMESSAGE", 22, os2_Dos16InsMessage);

                                                                                                         /* 32-bit LX Syscalls (Official MSG Ordinals) */
                                                                                                         pfnRegister32("MSG", 4, "DOSINSERTMESSAGE", os2_Dos32InsertMessage);
                                                                                                         pfnRegister32("MSG", 5, "DOSPUTMESSAGE",    os2_Dos32PutMessage);
                                                                                                         pfnRegister32("MSG", 6, "DOSTRUEGETMESSAGE",    os2_Dos32TrueGetMessage);
                                                                                                         printf("[Msg] Autonomous 16/32-bit Message Subsystem registration completed.\n");
                                                                                                         fflush(stdout);
                                                                                                     }
                                                                                                     return TRUE;
                                                                                                 }
