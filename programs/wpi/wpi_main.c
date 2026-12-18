/*
 *  wpi_main.c - Win32 Command-Line WarpIN (.wpi) Extractor & Installer for Wine-OS/2
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <direct.h>
#include <bzlib.h>

#pragma pack(push, 1)
typedef struct {
    uint16_t pkg_index;
    uint16_t num_files;
    uint32_t comp_size;
    uint32_t orig_size;
    uint32_t crc_or_flags;
    char     pkg_name[32];
} WPI_PCK_HEADER;
#pragma pack(pop)

/* Recursively creates target directories on Win32/Wine */
static void ensure_parent_dirs(const char *filepath) {
    char tmp[MAX_PATH];
    lstrcpynA(tmp, filepath, sizeof(tmp));
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '\\' || *p == '/') {
            char saved = *p;
            *p = '\0';
            _mkdir(tmp);
            *p = saved;
        }
    }
}

/* Scans file for WarpIN magic number 0xBE020477 (bytes: 77 04 02 BE) */
static long find_warpin_signature(FILE *f) {
    uint8_t buf[65536];
    fseek(f, 0, SEEK_END);
    long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

    long pos = 0;
    while (pos < file_size) {
        fseek(f, pos, SEEK_SET);
        size_t n = fread(buf, 1, sizeof(buf), f);
        if (n < 8) break;

        for (size_t i = 0; i + 8 <= n; i++) {
            if (buf[i] == 0x77 && buf[i + 1] == 0x04 &&
                buf[i + 2] == 0x02 && buf[i + 3] == 0xBE) {
                return pos + (long)i;
                }
        }
        if (n < sizeof(buf)) break;
        pos += (long)(sizeof(buf) - 8);
    }
    return -1;
}

/* Registers installed package in WineOS2 Registry Database */
static void register_wpi_in_registry(const char *wpi_name, const char *target_dir) {
    HKEY hKey;
    char reg_path[512];
    snprintf(reg_path, sizeof(reg_path), "Software\\Wine\\WineOS2\\WarpIN\\Database\\%s", wpi_name);

    if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, reg_path, 0, NULL, REG_OPTION_NON_VOLATILE,
        KEY_WRITE | KEY_WOW64_64KEY, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        RegSetValueExA(hKey, "TargetPath", 0, REG_SZ,
                       (const BYTE *)target_dir, (DWORD)strlen(target_dir) + 1);
        RegCloseKey(hKey);
        }
}

/* Reads and decompresses a single BZip2 stream starting at current file offset,
 * advancing the file pointer to the exact byte after the BZ2 stream footer. */
static uint8_t *read_bz2_stream(FILE *f, size_t *out_size) {
    int bzerr = 0;
    size_t cap = 65536;
    size_t total = 0;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) return NULL;

    BZFILE *bz = BZ2_bzReadOpen(&bzerr, f, 0, 0, NULL, 0);
    if (!bz || bzerr != BZ_OK) {
        free(out);
        return NULL;
    }

    while (bzerr == BZ_OK) {
        if (total + 32768 > cap) {
            cap *= 2;
            uint8_t *tmp = (uint8_t *)realloc(out, cap);
            if (!tmp) {
                BZ2_bzReadClose(&bzerr, bz);
                free(out);
                return NULL;
            }
            out = tmp;
        }
        int n = BZ2_bzRead(&bzerr, bz, out + total, 32768);
        if (n > 0) total += (size_t)n;
    }

    void *unused_ptr = NULL;
    int n_unused = 0;
    BZ2_bzReadGetUnused(&bzerr, bz, &unused_ptr, &n_unused);
    long exact_next_pos = ftell(f) - n_unused;
    BZ2_bzReadClose(&bzerr, bz);
    fseek(f, exact_next_pos, SEEK_SET);

    if (out_size) *out_size = total;
    return out;
}

/* Unpacks concatenated WarpIN file entries inside a decompressed package blob:
 * Each file entry inside a package starts with a 24-byte header + filename + raw file data */
static void unpack_package_blob(const uint8_t *blob, size_t blob_size,
                                const char *pck_name, char mode, const char *dest_dir) {
    /* Dump first 64 bytes of first package blob on first run to confirm inner file entry layout */
    static int dumped = 0;
    if (!dumped && blob_size >= 64) {
        dumped = 1;
        printf("[WPI Inner Blob '%s' Hex] ", pck_name);
        for (int i = 0; i < 64; i++) printf("%02X ", blob[i]);
        printf("\n");
    }

    size_t pos = 0;
    int extracted = 0;
    while (pos + 24 < blob_size) {
        /* Scan/parse WarpIN inner file record:
         * [uint32_t name_len][uint32_t file_size][uint32_t ea_size][uint32_t date][uint32_t time][uint32_t attr][char name[name_len]][file_data][ea_data] */
        uint32_t name_len  = *(const uint32_t *)(blob + pos + 0);
        uint32_t file_size = *(const uint32_t *)(blob + pos + 4);
        uint32_t ea_size   = *(const uint32_t *)(blob + pos + 8);

        if (name_len == 0 || name_len > 260 || pos + 24 + name_len + file_size + ea_size > blob_size) {
            break;
        }

        char rel_name[264] = {0};
        memcpy(rel_name, blob + pos + 24, name_len);
        rel_name[name_len] = '\0';

        printf("  [%s] %s (%u bytes)\n", pck_name, rel_name, file_size);

        if (mode == 'x' || mode == 'i') {
            char full_out[MAX_PATH];
            snprintf(full_out, sizeof(full_out), "%s\\%s", dest_dir, rel_name);
            ensure_parent_dirs(full_out);

            FILE *fout = fopen(full_out, "wb");
            if (fout) {
                fwrite(blob + pos + 24 + name_len, 1, file_size, fout);
                fclose(fout);
                extracted++;
            }
        }

        pos += 24 + name_len + file_size + ea_size;
    }

    if (extracted > 0) {
        printf("[WPI] Extracted %d file(s) from %s\n", extracted, pck_name);
    }
}

static int process_wpi_archive(const char *wpi_path, char mode, const char *dest_dir) {
    FILE *f = fopen(wpi_path, "rb");
    if (!f) {
        fprintf(stderr, "[WPI Error] Cannot open file: %s\n", wpi_path);
        return 1;
    }

    fseek(f, 0, SEEK_END);
    long total_file_size = ftell(f);
    long sig_offset = find_warpin_signature(f);
    if (sig_offset < 0) {
        fprintf(stderr, "[WPI Error] WarpIN magic (0xBE020477) not found in %s\n", wpi_path);
        fclose(f);
        return 1;
    }

    printf("[WPI] Archive: %s (size=%ld bytes)\n", wpi_path, total_file_size);

    /* 1. Read and decompress embedded .WIS script at +0x214 */
    fseek(f, sig_offset + 0x214, SEEK_SET);
    size_t wis_size = 0;
    uint8_t *wis_data = read_bz2_stream(f, &wis_size);
    if (!wis_data || wis_size == 0) {
        fprintf(stderr, "[WPI Error] Failed to decompress embedded .WIS script.\n");
        free(wis_data);
        fclose(f);
        return 1;
    }

    printf("[WPI] .WIS Script: %zu bytes\n", wis_size);
    if (mode == 'x' || mode == 'i') {
        char wis_out[MAX_PATH];
        snprintf(wis_out, sizeof(wis_out), "%s\\install.wis", dest_dir);
        ensure_parent_dirs(wis_out);
        FILE *fwis = fopen(wis_out, "wb");
        if (fwis) {
            fwrite(wis_data, 1, wis_size, fwis);
            fclose(fwis);
        }
    }
    free(wis_data);

    /* 2. Read Sub-Package Directory Table immediately following the .WIS stream */
    WPI_PCK_HEADER pcks[128];
    int pck_count = 0;
    while (pck_count < 128) {
        long cur = ftell(f);
        WPI_PCK_HEADER hdr;
        if (fread(&hdr, sizeof(hdr), 1, f) != 1) break;

        if (hdr.pkg_index == 0 || hdr.pkg_index > 256 || hdr.pkg_name[0] < 0x20 || hdr.pkg_name[0] > 0x7E) {
            fseek(f, cur, SEEK_SET);
            break;
        }
        hdr.pkg_name[31] = '\0';
        pcks[pck_count++] = hdr;
        printf("[WPI Package #%u] '%s' -> %u files (data_offset=0x%08X)\n",
               hdr.pkg_index, hdr.pkg_name, hdr.num_files, hdr.comp_size);
    }

    /* 3. Walk all file entries across the archive */
    int total_extracted = 0;
    uint8_t *hdr_buf = (uint8_t *)malloc(65536);
    if (!hdr_buf) {
        fclose(f);
        return 1;
    }

    while (ftell(f) + 16 < total_file_size) {
        long entry_start = ftell(f);
        size_t n = fread(hdr_buf, 1, 65536, f);
        if (n < 16) break;

        /* Find the next 'BZh1'..'BZh9' signature */
        long bz_rel = -1;
        for (size_t k = 0; k + 4 <= n; k++) {
            if (hdr_buf[k] == 'B' && hdr_buf[k + 1] == 'Z' && hdr_buf[k + 2] == 'h' &&
                hdr_buf[k + 3] >= '1' && hdr_buf[k + 3] <= '9') {
                bz_rel = (long)k;
            break;
                }
        }
        if (bz_rel < 0) break;

        /* In WarpIN v3, the null-terminated relative filename sits immediately before
         * the 9-byte trailer (4B time1 + 4B time2 + 1B flags) preceding 'BZh'. */
        char rel_name[260] = {0};
        if (bz_rel >= 265) {
            memcpy(rel_name, hdr_buf + (bz_rel - 265), 255);
            rel_name[255] = '\0';
        }

        if (rel_name[0] < 0x20 || rel_name[0] > 0x7E) {
            snprintf(rel_name, sizeof(rel_name), "file_%04d.bin", total_extracted + 1);
        }

        /* Decompress the BZip2 file payload */
        fseek(f, entry_start + bz_rel, SEEK_SET);
        size_t file_out_size = 0;
        uint8_t *file_data = read_bz2_stream(f, &file_out_size);
        if (!file_data) break;

        printf("  [%03d] %-45s (%zu bytes)\n", total_extracted + 1, rel_name, file_out_size);

        if (mode == 'x' || mode == 'i') {
            char full_out[MAX_PATH];
            snprintf(full_out, sizeof(full_out), "%s\\%s", dest_dir, rel_name);
            ensure_parent_dirs(full_out);

            FILE *fout = fopen(full_out, "wb");
            if (fout) {
                fwrite(file_data, 1, file_out_size, fout);
                fclose(fout);
            }
        }
        free(file_data);
        total_extracted++;
    }
    free(hdr_buf);

    printf("[WPI] Total files %s: %d\n", (mode == 'l') ? "listed" : "extracted", total_extracted);

    if (mode == 'i') {
        const char *base = strrchr(wpi_path, '\\');
        base = base ? (base + 1) : wpi_path;
        register_wpi_in_registry(base, dest_dir);
        printf("[WPI] Registered '%s' in HKLM\\Software\\Wine\\WineOS2\\WarpIN\\Database\n", base);
    }

    fclose(f);
    return 0;
}


static void print_usage(void) {
    printf("Wine-OS/2 WarpIN Archive Utility (wpi.exe)\n");
    printf("Usage:\n");
    printf("  wpi.exe -l <package.wpi>              List packages & files\n");
    printf("  wpi.exe -x <package.wpi> [dest_dir]   Extract all files & .WIS script\n");
    printf("  wpi.exe -i <package.wpi> [dest_dir]   Install package into Wine-OS/2\n");
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        print_usage();
        return 1;
    }

    char mode = 0;
    if (strcmp(argv[1], "-l") == 0) mode = 'l';
    else if (strcmp(argv[1], "-x") == 0) mode = 'x';
    else if (strcmp(argv[1], "-i") == 0) mode = 'i';
    else {
        print_usage();
        return 1;
    }

    const char *wpi_file = argv[2];
    const char *dest_dir = (argc >= 4) ? argv[3] : "C:\\OS2\\APPS";

    return process_wpi_archive(wpi_file, mode, dest_dir);
}
