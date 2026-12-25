/*
 *  os2view_main.c - OS/2 IPF (.INF / .HLP) Native Viewer for Wine-OS/2
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#define ID_TREEVIEW     101
#define ID_TEXTVIEW     102
#define IDM_FILE_OPEN   201
#define IDM_FILE_EXIT   202
#define IDM_HELP_ABOUT  301

#define MAX_IPF_TOPICS  2048
#define MAX_IPF_DICT    4096

/* =========================================================================
 * OS/2 IPF (.INF / .HLP) BINARY HEADER ("HSP")
 * ========================================================================= */
#pragma pack(push, 1)
typedef struct {
    char     magic[3];           /* 0x00: "HSP" (0x48 0x53 0x50) */
    uint8_t  version;            /* 0x03: 0x10 */
    uint16_t flags;              /* 0x04 */
    uint16_t reserved0;          /* 0x06 */
    uint16_t toc_count;          /* 0x08: Number of TOC entries */
    uint32_t toc_offset;         /* 0x0A: Offset to TOC entries data */
    uint32_t toc_len;            /* 0x0E: Total byte length of TOC entries data */
    uint32_t toc_table_offset;   /* 0x12: Offset to uint32_t[toc_count] entry offsets */
    uint16_t panel_count;        /* 0x16: Number of panels */
    uint32_t panel_id_offset;    /* 0x18: Offset to uint16_t[panel_count] IDs */
    uint16_t reserved1;          /* 0x1C */
    uint32_t reserved2;          /* 0x1E */
    uint16_t name_count;         /* 0x22 */
    uint32_t name_offset;        /* 0x24 */
    uint32_t name_len;           /* 0x28 */
    uint8_t  reserved3[10];      /* 0x2C..0x35 */
    uint32_t slot_table_offset;  /* 0x36: Offset to panel slot table */
    uint32_t slot_table_len;     /* 0x3A */
    uint16_t panel_blocks_count; /* 0x3E: Number of panel text blocks */
    uint32_t panel_blocks_offset;/* 0x40: Offset to uint32_t[] panel block offsets */
    uint32_t dict_len;           /* 0x44: Byte length of dictionary section */
    uint16_t dict_count;         /* 0x48: Number of dictionary words */
    uint32_t dict_offset;        /* 0x4A: Offset to dictionary word table */
    uint8_t  reserved5[29];      /* 0x4E..0x6A */
    char     title[48];          /* 0x6B..0x9A: Book / Help Title */
} IPF_HEADER;
#pragma pack(pop)


typedef struct {
    char     title[256];
    uint8_t  level;
    uint16_t panel_idx;
    char    *body_text;
} IPF_TOPIC;

typedef struct {
    uint8_t   *file_data;
    size_t     file_size;
    char       book_title[64];
    char      *dict[MAX_IPF_DICT];
    int        dict_count;
    IPF_TOPIC  topics[MAX_IPF_TOPICS];
    int        topic_count;
} IPF_DOCUMENT;

static IPF_DOCUMENT g_doc = {0};
static HWND g_hwndMain = NULL;
static HWND g_hwndTree = NULL;
static HWND g_hwndEdit = NULL;
static HFONT g_hFontMono = NULL;

/* =========================================================================
 * IPF DICTIONARY & DECOMPRESSION ENGINE
 * ========================================================================= */

static void ipf_free_document(void) {
    for (int i = 0; i < g_doc.topic_count; i++) {
        free(g_doc.topics[i].body_text);
    }
    for (int i = 0; i < g_doc.dict_count; i++) {
        free(g_doc.dict[i]);
    }
    free(g_doc.file_data);
    memset(&g_doc, 0, sizeof(g_doc));
}

static void ipf_load_dictionary(const uint8_t *buf, size_t sz, uint32_t offset, uint16_t count) {
    uint32_t pos = offset;
    int loaded = 0;

    /* Skip optional leading NUL padding byte before first dictionary entry */
    while (pos < sz && buf[pos] == 0) {
        pos++;
    }

    for (uint16_t i = 0; i < count && loaded < MAX_IPF_DICT; i++) {
        if (pos >= sz) break;
        uint8_t entry_len = buf[pos];
        if (entry_len == 0 || pos + entry_len > sz) break;

        size_t word_len = entry_len - 1;
        char *word = (char *)calloc(1, word_len + 1);
        if (word) {
            if (word_len > 0) {
                OemToCharBuffA((LPCSTR)(buf + pos + 1), word, (DWORD)word_len);
            }
            word[word_len] = '\0';
            g_doc.dict[loaded++] = word;
        }
        pos += entry_len;
    }
    g_doc.dict_count = loaded;
}


static char* ipf_decode_panel_block(const uint8_t *buf, size_t sz, uint32_t block_offset) {
    if (block_offset + 8 > sz) return _strdup("(Invalid panel offset)");

    const uint8_t *p = buf + block_offset;
    size_t avail = sz - block_offset;

    /* Cabeçalho de 8 bytes confirmado no dump:
     * [0..1]: uint16_t block_id / next_rel
     *:    uint8_t  flags / attr
     * [3..4]: uint16_t extra
     *:    uint8_t  local_dict_count
     * [6..7]: uint16_t stream_len */
    uint8_t  local_count = p[5];
    uint16_t stream_len  = *(const uint16_t *)(p + 6);
    const size_t hdr_len = 8;

    if (stream_len > 0 && local_count > 0 && (hdr_len + stream_len <= avail)) {
        const uint8_t *stream = p + hdr_len;
        size_t local_table_off = hdr_len + (size_t)stream_len;

        /* Pula marcador de fim de stream (0xFE ou 0xFF) se existir antes da tabela */
        if (local_table_off < avail && (p[local_table_off] == 0xFE || p[local_table_off] == 0xFF)) {
            local_table_off++;
        }

        if (local_table_off + (size_t)local_count * sizeof(uint16_t) <= avail) {
            const uint16_t *local_dict = (const uint16_t *)(p + local_table_off);
            size_t out_cap = (size_t)stream_len * 32 + 512;
            char *out = (char *)calloc(1, out_cap);
            if (!out) return NULL;

            size_t out_pos = 0;
            BOOL need_space = FALSE;

            for (uint16_t i = 0; i < stream_len && out_pos + 128 < out_cap; i++) {
                uint8_t tok = stream[i];

                if (tok == 0xFA) {
                    /* Nova linha / parágrafo */
                    out[out_pos++] = '\r';
                    out[out_pos++] = '\n';
                    need_space = FALSE;
                } else if (tok == 0xFD) {
                    /* Espaço explícito */
                    out[out_pos++] = ' ';
                    need_space = FALSE;
                } else if (tok == 0xFC) {
                    /* Comando de formatação de 2 bytes (0xFC + 1 byte) */
                    if (i + 1 < stream_len) i++;
                } else if (tok == 0xFF) {
                    /* Sequência de escape variável: stream[i+1] bytes após 0xFF */
                    if (i + 1 < stream_len) {
                        uint8_t esc_len = stream[i + 1];
                        if (esc_len >= 1) i += esc_len;
                    }
                } else if (tok == 0xFE) {
                    /* Marcador de fim de bloco */
                    break;
                } else if (tok < local_count) {
                    uint16_t dict_idx = local_dict[tok];
                    if (dict_idx < (uint16_t)g_doc.dict_count && g_doc.dict[dict_idx]) {
                        const char *w = g_doc.dict[dict_idx];
                        BOOL is_punct = (w[0] == '.' || w[0] == ',' || w[0] == ':' ||
                                         w[0] == ';' || w[0] == '!' || w[0] == '?' ||
                                         w[0] == ')' || w[0] == '\'');
                        if (need_space && !is_punct && out_pos > 0) {
                            out[out_pos++] = ' ';
                        }
                        size_t wlen = strlen(w);
                        memcpy(out + out_pos, w, wlen);
                        out_pos += wlen;
                        need_space = (w[0] != '(' && w[0] != '"' && w[0] != '\'' && w[0] != ' ');
                    }
                }
            }

            out[out_pos] = '\0';
            return out;
        }
    }

    return _strdup("(Uncompressed or unsupported panel format)");
}


static BOOL ipf_load_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return FALSE;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (sz < (long)sizeof(IPF_HEADER)) {
        fclose(f);
        return FALSE;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return FALSE;
    }

    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return FALSE;
    }
    fclose(f);

    const IPF_HEADER *hdr = (const IPF_HEADER *)buf;
    if (memcmp(hdr->magic, "HSP", 3) != 0) {
        free(buf);
        MessageBoxA(g_hwndMain, "Invalid OS/2 IPF (.INF / .HLP) signature (expected 'HSP').",
                    "OS/2 View Error", MB_ICONERROR | MB_OK);
        return FALSE;
    }

    ipf_free_document();
    g_doc.file_data = buf;
    g_doc.file_size = (size_t)sz;
    lstrcpynA(g_doc.book_title, hdr->title[0] ? hdr->title : path, sizeof(g_doc.book_title));

    /* 1. Load compression dictionary */
    ipf_load_dictionary(buf, g_doc.file_size, hdr->dict_offset, hdr->dict_count);

    /* 2. Locate panel block offset table directly via header offset 0x40 */
    const uint32_t *panel_blocks = NULL;
    uint16_t max_blocks = hdr->panel_blocks_count ? hdr->panel_blocks_count : hdr->panel_count;
    if (hdr->panel_blocks_offset > 0 &&
        hdr->panel_blocks_offset + (size_t)max_blocks * 4 <= g_doc.file_size) {
        panel_blocks = (const uint32_t *)(buf + hdr->panel_blocks_offset);
    }

    /* 3. Parse TOC entries using toc_table_offset */
    int loaded = 0;
    if (hdr->toc_table_offset + (size_t)hdr->toc_count * 4 <= g_doc.file_size) {
        const uint32_t *toc_offsets = (const uint32_t *)(buf + hdr->toc_table_offset);

        for (uint16_t i = 0; i < hdr->toc_count && loaded < MAX_IPF_TOPICS; i++) {
            uint32_t entry_off = toc_offsets[i];
            if (entry_off + 5 > g_doc.file_size) continue;

            uint8_t entry_len  = buf[entry_off];
            uint8_t level      = buf[entry_off + 2];
            uint16_t panel_idx = *(const uint16_t *)(buf + entry_off + 3);

            if (entry_len < 5 || entry_off + entry_len > g_doc.file_size) continue;

            IPF_TOPIC *tp = &g_doc.topics[loaded];
            tp->level     = (level > 0) ? level : 1;
            tp->panel_idx = panel_idx;

            size_t title_len = entry_len - 5;
            if (title_len > sizeof(tp->title) - 1) title_len = sizeof(tp->title) - 1;
            if (title_len > 0) {
                OemToCharBuffA((LPCSTR)(buf + entry_off + 5), tp->title, (DWORD)title_len);
                tp->title[title_len] = '\0';
            } else {
                snprintf(tp->title, sizeof(tp->title), "Topic #%u", i + 1);
            }

            if (panel_blocks && panel_idx < max_blocks) {
            tp->body_text = ipf_decode_panel_block(buf, g_doc.file_size, panel_blocks[panel_idx]);
} else {
tp->body_text = _strdup("(No text body associated with this topic)");
}
loaded++;
}
}
g_doc.topic_count = loaded;
return TRUE;
}
/* =========================================================================
 UI POPULATION & WINDOW PROCEDURE
 ========================================================================= */

static void ui_populate_tree(void) {
SendMessageA(g_hwndTree, TVM_DELETEITEM, 0, (LPARAM)TVI_ROOT);
HTREEITEM parent_stack[16] = {0};
parent_stack[0] = TVI_ROOT;
for (int i = 0; i < g_doc.topic_count; i++) {
IPF_TOPIC *tp = &g_doc.topics[i];
int lvl = (tp->level < 1) ? 1 : (tp->level > 15 ? 15 : tp->level);
TVINSERTSTRUCTA tvis;
memset(&tvis, 0, sizeof(tvis));
tvis.hParent      = parent_stack[lvl - 1] ? parent_stack[lvl - 1] : TVI_ROOT;
tvis.hInsertAfter = TVI_LAST;
tvis.item.mask    = TVIF_TEXT | TVIF_PARAM;
tvis.item.pszText = tp->title;
tvis.item.lParam  = (LPARAM)i;
HTREEITEM hItem = (HTREEITEM)SendMessageA(g_hwndTree, TVM_INSERTITEMA, 0, (LPARAM)&tvis);
parent_stack[lvl] = hItem;
}
char win_title[256];
snprintf(win_title, sizeof(win_title), "OS/2 View - %s (%d topics)",
g_doc.book_title, g_doc.topic_count);
SetWindowTextA(g_hwndMain, win_title);
if (g_doc.topic_count > 0) {
SetWindowTextA(g_hwndEdit, g_doc.topics[0].body_text);
} else {
SetWindowTextA(g_hwndEdit, "No topics found in IPF file.");
}
}

static void ui_open_file_dialog(HWND hwnd) {
    char file_buf[MAX_PATH] = {0};
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = hwnd;
    ofn.lpstrFilter = "OS/2 Help & Books (*.hlp;*.inf)\0*.hlp;*.HLP;*.inf;*.INF\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = file_buf;
    ofn.nMaxFile    = sizeof(file_buf);
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;

    if (GetOpenFileNameA(&ofn)) {
        if (ipf_load_file(file_buf)) {
            ui_populate_tree();
        }
    }
}


static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
switch (msg) {
case WM_CREATE: {
HMENU hMenuBar = CreateMenu();
HMENU hFileMenu = CreatePopupMenu();
HMENU hHelpMenu = CreatePopupMenu();
AppendMenuA(hFileMenu, MF_STRING, IDM_FILE_OPEN, "&Open .INF / .HLP...\tCtrl+O");
AppendMenuA(hFileMenu, MF_SEPARATOR, 0, NULL);
AppendMenuA(hFileMenu, MF_STRING, IDM_FILE_EXIT, "E&xit");
AppendMenuA(hHelpMenu, MF_STRING, IDM_HELP_ABOUT, "&About OS/2 View...");
AppendMenuA(hMenuBar, MF_POPUP, (UINT_PTR)hFileMenu, "&File");
AppendMenuA(hMenuBar, MF_POPUP, (UINT_PTR)hHelpMenu, "&Help");
SetMenu(hwnd, hMenuBar);
g_hwndTree = CreateWindowExA(
WS_EX_CLIENTEDGE, WC_TREEVIEWA, "",
WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS,
0, 0, 260, 500,
hwnd, (HMENU)ID_TREEVIEW, GetModuleHandleA(NULL), NULL
);
g_hwndEdit = CreateWindowExA(
WS_EX_CLIENTEDGE, "EDIT",
"OS/2 Information Presentation Facility (IPF) Viewer\r\n"
"Use File -> Open to load an OS/2 .INF or .HLP file.",
WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
264, 0, 520, 500,
hwnd, (HMENU)ID_TEXTVIEW, GetModuleHandleA(NULL), NULL
);
g_hFontMono = CreateFontA(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, "Courier New");
if (g_hFontMono) {
SendMessageA(g_hwndEdit, WM_SETFONT, (WPARAM)g_hFontMono, TRUE);
}
return 0;
}
case WM_SIZE: {
int w = LOWORD(lParam);
int h = HIWORD(lParam);
int split_x = (w > 500) ? 260 : (w / 3);
if (g_hwndTree) MoveWindow(g_hwndTree, 0, 0, split_x, h, TRUE);
if (g_hwndEdit) MoveWindow(g_hwndEdit, split_x + 4, 0, w - split_x - 4, h, TRUE);
return 0;
}
case WM_NOTIFY: {
LPNMHDR pnm = (LPNMHDR)lParam;
if (pnm && pnm->idFrom == ID_TREEVIEW && pnm->code == TVN_SELCHANGEDA) {
LPNMTREEVIEWA pnmtv = (LPNMTREEVIEWA)lParam;
int idx = (int)pnmtv->itemNew.lParam;
if (idx >= 0 && idx < g_doc.topic_count && g_doc.topics[idx].body_text) {
SetWindowTextA(g_hwndEdit, g_doc.topics[idx].body_text);
}
}
return 0;
}
case WM_COMMAND: {
switch (LOWORD(wParam)) {
case IDM_FILE_OPEN:
ui_open_file_dialog(hwnd);
return 0;
case IDM_FILE_EXIT:
PostMessageA(hwnd, WM_CLOSE, 0, 0);
return 0;
case IDM_HELP_ABOUT:
MessageBoxA(hwnd,
"OS/2 View (IPF Book & Help Viewer)\n"
"Wine-OS/2 Subsystem Utility\n\n"
"(c) Arucard 2026 - Wine-OS/2 Project",
"About OS/2 View",
MB_ICONINFORMATION | MB_OK);
return 0;
}
break;
}
case WM_DESTROY:
ipf_free_document();
if (g_hFontMono) DeleteObject(g_hFontMono);
PostQuitMessage(0);
return 0;
}
return DefWindowProcA(hwnd, msg, wParam, lParam);
}
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
(void)hPrevInstance;
INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_TREEVIEW_CLASSES };
InitCommonControlsEx(&icex);
WNDCLASSA wc;
memset(&wc, 0, sizeof(wc));
wc.lpfnWndProc   = MainWndProc;
wc.hInstance     = hInstance;
wc.hCursor       = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
wc.lpszClassName = "WineOS2ViewClass";
RegisterClassA(&wc);
g_hwndMain = CreateWindowExA(
0, "WineOS2ViewClass", "OS/2 View - IPF Book & Help Viewer",
WS_OVERLAPPEDWINDOW | WS_VISIBLE,
CW_USEDEFAULT, CW_USEDEFAULT, 820, 560,
NULL, NULL, hInstance, NULL
);
if (lpCmdLine && lpCmdLine[0]) {
char path[MAX_PATH];
const char *src = lpCmdLine;
while (*src == ' ' || *src == '"') src++;
lstrcpynA(path, src, sizeof(path));
size_t len = strlen(path);
while (len > 0 && (path[len - 1] == ' ' || path[len - 1] == '"')) {
path[--len] = '\0';
}
if (path[0] && ipf_load_file(path)) {
ui_populate_tree();
}
}
MSG msg;
while (GetMessageA(&msg, NULL, 0, 0) > 0) {
TranslateMessage(&msg);
DispatchMessageA(&msg);
}
return (int)msg.wParam;
}