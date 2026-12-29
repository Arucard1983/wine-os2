/*
 *  os2help_main.c - OS/2 System Message & Help Lookup Tool (Replacement for HELP.EXE)
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include "wineos2_msgdb.h"

/* =========================================================================
 * OS/2 .MSG FILE PARSER (\xFFMKMSGF)
 * ========================================================================= */

static BOOL lookup_os2_message(const char *msg_file, uint32_t msg_id,
                               char *out_buf, size_t max_out, char *out_type) {
    char full_path[MAX_PATH];
    if (!msg_file || !out_buf || max_out == 0) return FALSE;

    if (SearchPathA(NULL, msg_file, NULL, MAX_PATH, full_path, NULL) == 0) {
        if (SearchPathA("C:\\OS2\\SYSTEM;C:\\OS2;.", msg_file, NULL, MAX_PATH, full_path, NULL) == 0) {
            return FALSE;
        }
    }

    FILE *f = fopen(full_path, "rb");
    if (!f) return FALSE;

    uint8_t hdr[32];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        fclose(f);
        return FALSE;
    }

    /* Validate magic header: 0xFF "MKMSGF\0" */
    if (hdr[0] != 0xFF || memcmp(&hdr[1], "MKMSGF", 6) != 0) {
        fclose(f);
        return FALSE;
    }

    uint16_t num_msgs  = *(const uint16_t *)&hdr[11];
    uint16_t first_msg = *(const uint16_t *)&hdr[13];
    uint8_t  is_16bit  = hdr[15]; /* 1 = 16-bit offsets, 0 = 32-bit offsets */
    uint16_t version   = *(const uint16_t *)&hdr[16];
    uint16_t table_off = (version >= 2) ? *(const uint16_t *)&hdr[18] : 32;

    if (msg_id < first_msg || msg_id >= (uint32_t)(first_msg + num_msgs)) {
        fclose(f);
        return FALSE;
    }

    uint32_t idx = msg_id - first_msg;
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

    size_t read_len = fread(out_buf, 1, to_read, f);
    out_buf[read_len] = '\0';
    fclose(f);
    return (read_len > 0);
}


static void format_and_print_msg(const char *raw, char **params, int param_count) {
    for (size_t i = 0; raw[i] != '\0'; i++) {
        if (raw[i] == '%' && raw[i + 1] != '\0') {
            char next = raw[i + 1];
            if (next >= '1' && next <= '9') {
                int idx = next - '1';
                if (idx < param_count && params[idx]) {
                    fputs(params[idx], stdout);
                } else {
                    printf("%%%c", next);
                }
                i++;
                continue;
            } else if (next == '0') {
                i++;
                break;
            }
        }
        putchar(raw[i]);
    }
}

static void print_usage(void) {
    printf("OS/2 System Message Help Utility (Wine-OS/2)\n");
    printf("Usage: os2help [SYSnnnn | nnnn | PREFIXnnnn] [param1 ... param9]\n");
    printf("       os2help /F:<file.msg> <nnnn> [param1 ... param9]\n\n");
    printf("Examples:\n");
    printf("  os2help SYS0002\n");
    printf("  os2help 3175\n");
    printf("  os2help /F:OSO001.MSG 0003\n");
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    const char *custom_file = NULL;
    const char *code_arg = NULL;
    char *params[9] = {0};
    int param_count = 0;

    for (int i = 1; i < argc; i++) {
        if ((argv[i][0] == '/' || argv[i][0] == '-') &&
            (toupper((unsigned char)argv[i][1]) == 'F') && argv[i][2] == ':') {
            custom_file = &argv[i][3];
        } else if (strcmp(argv[i], "/?") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage();
            return 0;
        } else if (!code_arg) {
            code_arg = argv[i];
        } else if (param_count < 9) {
            params[param_count++] = argv[i];
        }
    }

    if (!code_arg) {
        print_usage();
        return 1;
    }

    /* Split optional 3-letter component prefix (e.g., SYS, REX, MSG) and numeric ID */
    char prefix[8] = "SYS";
    const char *num_str = code_arg;

    if (isalpha((unsigned char)code_arg[0]) &&
        isalpha((unsigned char)code_arg[1]) &&
        isalpha((unsigned char)code_arg[2])) {
        prefix[0] = (char)toupper((unsigned char)code_arg[0]);
        prefix[1] = (char)toupper((unsigned char)code_arg[1]);
        prefix[2] = (char)toupper((unsigned char)code_arg[2]);
        prefix[3] = '\0';
        num_str = code_arg + 3;
    }

    char *endptr = NULL;
    unsigned long msg_id = strtoul(num_str, &endptr, 10);
    if (endptr == num_str) {
        fprintf(stderr, "os2help: Invalid message number '%s'.\n", code_arg);
        return 1;
    }

    char main_file[64];
    char help_file[64];

    if (custom_file) {
        lstrcpynA(main_file, custom_file, sizeof(main_file));
        help_file[0] = '\0';
    } else if (strcmp(prefix, "SYS") == 0 || strcmp(prefix, "MSG") == 0 || strcmp(prefix, "DOS") == 0) {
        lstrcpynA(main_file, "OSO001.MSG", sizeof(main_file));
        lstrcpynA(help_file, "OSO001H.MSG", sizeof(help_file));
    } else {
        snprintf(main_file, sizeof(main_file), "%s.MSG", prefix);
        snprintf(help_file, sizeof(help_file), "%sH.MSG", prefix);
    }

    char raw_msg[4096] = {0};
    char msg_type = 'E';
    BOOL found_main = lookup_os2_message(main_file, (uint32_t)msg_id, raw_msg, sizeof(raw_msg), &msg_type);

      if (!found_main) {
        const OS2_BUILTIN_MSG *builtin = os2_lookup_builtin_msg(prefix, (uint32_t)msg_id);
        if (builtin) {
            printf("\n%s%04lu: ", builtin->prefix, msg_id);
            format_and_print_msg(builtin->short_msg, params, param_count);
            printf("------------------------------------------------------------\n");
            printf("EXPLANATION: %s\n\n", builtin->explanation);
            printf("ACTION:      %s\n", builtin->action);
            return 0;
        }

        fprintf(stderr, "%s%04lu: Message not found in %s or built-in database.\n",
                prefix, msg_id, main_file);
        return 1;
    }

    printf("\n%s%04lu: ", prefix, msg_id);
    format_and_print_msg(raw_msg, params, param_count);
    printf("\n");

    /* Look up extended Explanation & Action text in the *H.MSG companion file */
    if (help_file[0] != '\0') {
        char raw_help[8192] = {0};
        if (lookup_os2_message(help_file, (uint32_t)msg_id, raw_help, sizeof(raw_help), NULL)) {
            printf("------------------------------------------------------------\n");
            format_and_print_msg(raw_help, params, param_count);
            printf("\n");
        }
    }

    return 0;
}
