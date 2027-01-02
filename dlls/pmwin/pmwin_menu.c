/*
 *  pmwin_menu.c - OS/2 32-bit Presentation Manager Menu Subsystem (RT_MENU)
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

#define OS2_RT_MENU         3
#define OS2_FID_MENU        0x8005U

/* OS/2 Menu Item Styles (MIS_*) */
#define OS2_MIS_TEXT        0x0001U
#define OS2_MIS_BITMAP      0x0002U
#define OS2_MIS_SEPARATOR   0x0004U
#define OS2_MIS_OWNERDRAW   0x0008U
#define OS2_MIS_SUBMENU     0x0010U
#define OS2_MIS_MULTMENU    0x0020U
#define OS2_MIS_SYSCOMMAND  0x0040U
#define OS2_MIS_HELP        0x0080U
#define OS2_MIS_STATIC      0x0100U
#define OS2_MIS_BUTTONSEP   0x0200U
#define OS2_MIS_BREAK       0x0400U
#define OS2_MIS_BREAKSEP    0x0800U

/* OS/2 Menu Item Attributes (MIA_*) */
#define OS2_MIA_NODISMISS   0x0020U
#define OS2_MIA_FRAMED      0x1000U
#define OS2_MIA_CHECKED     0x2000U
#define OS2_MIA_DISABLED    0x4000U
#define OS2_MIA_HILITED     0x8000U

/* OS/2 Menu Messages (MM_*) */
#define OS2_MM_INSERTITEM           0x0180U
#define OS2_MM_DELETEITEM           0x0181U
#define OS2_MM_QUERYITEM            0x0182U
#define OS2_MM_SETITEM              0x0183U
#define OS2_MM_QUERYITEMCOUNT       0x0184U
#define OS2_MM_STARTMENUMODE        0x0185U
#define OS2_MM_ENDMENUMODE          0x0186U
#define OS2_MM_DISMISSMENU          0x0187U
#define OS2_MM_SETITEMHANDLE        0x0188U
#define OS2_MM_QUERYITEMHANDLE      0x0189U
#define OS2_MM_SETITEMTEXT          0x018AU
#define OS2_MM_QUERYITEMTEXT        0x018BU
#define OS2_MM_QUERYITEMTEXTLENGTH  0x018CU
#define OS2_MM_SETITEMATTR          0x018DU
#define OS2_MM_QUERYITEMATTR        0x018EU
#define OS2_MM_ITEMIDFROMPOSITION   0x018FU
#define OS2_MM_ITEMPOSITIONFROMID   0x0190U

typedef const void* (CDECL *PFN_wineos2_find_lx_resource)(uint16_t type, uint16_t id, uint32_t *out_size);

#pragma pack(push, 1)
typedef struct {
    uint16_t cb;
    uint16_t version;
    uint16_t codepage;
    uint16_t iItem;
    uint16_t cItems;
} OS2_MENUTEMPLATE_HDR;

typedef struct {
    uint16_t afStyle;
    uint16_t afAttribute;
    uint16_t id;
} OS2_MENUITEM_HDR;

typedef struct {
    int16_t  iPosition;
    uint16_t afStyle;
    uint16_t afAttribute;
    uint16_t id;
    ULONG    hwndSubMenu;
    ULONG    hItem;
} OS2_MENUITEM32, *POS2_MENUITEM32;
#pragma pack(pop)

/* Track MIS_HELP item IDs so clicking Help menu items launches os2view.exe */
#define MAX_HELP_MENU_IDS 64
static uint16_t g_help_menu_ids[MAX_HELP_MENU_IDS];
static int g_help_menu_id_count = 0;

static void register_help_menu_id(uint16_t id) {
    if (id == 0) return;
    for (int i = 0; i < g_help_menu_id_count; i++) {
        if (g_help_menu_ids[i] == id) return;
    }
    if (g_help_menu_id_count < MAX_HELP_MENU_IDS) {
        g_help_menu_ids[g_help_menu_id_count++] = id;
    }
}

BOOL pmwin_is_help_menu_id(uint16_t id) {
    for (int i = 0; i < g_help_menu_id_count; i++) {
        if (g_help_menu_ids[i] == id) return TRUE;
    }
    return FALSE;
}

/* Convert OS/2 '~' mnemonic to Win32 '&' mnemonic and CP850 -> ANSI */
static void convert_os2_menu_text(const char *src, char *dst, size_t max_dst) {
    char oem_buf[256];
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 1 < sizeof(oem_buf); i++) {
        if (src[i] == '~') {
            oem_buf[j++] = '&';
        } else {
            oem_buf[j++] = src[i];
        }
    }
    oem_buf[j] = '\0';

    if (max_dst > 0) {
        size_t copy_len = (j < max_dst - 1) ? j : (max_dst - 1);
        OemToCharBuffA(oem_buf, dst, (DWORD)copy_len);
        dst[copy_len] = '\0';
    }
}

/* Recursive parser for OS/2 binary RT_MENU template */
static size_t parse_os2_menu_level(const uint8_t *buf, size_t size, size_t offset,
                                   HMENU hMenu, BOOL is_top_bar) {
    if (offset + sizeof(OS2_MENUTEMPLATE_HDR) > size) return size;

    const OS2_MENUTEMPLATE_HDR *hdr = (const OS2_MENUTEMPLATE_HDR *)(buf + offset);
    size_t pos = offset + sizeof(OS2_MENUTEMPLATE_HDR);

   
    for (uint16_t i = 0; i < hdr->cItems; i++) {
        if (pos + sizeof(OS2_MENUITEM_HDR) > size) break;

        const OS2_MENUITEM_HDR *item = (const OS2_MENUITEM_HDR *)(buf + pos);
        pos += sizeof(OS2_MENUITEM_HDR);

        uint16_t style = item->afStyle;
        uint16_t attr  = item->afAttribute;
        uint16_t id    = item->id;

        if (style & OS2_MIS_HELP) {
            register_help_menu_id(id);
        }

        UINT win_flags = 0;
        if (attr & OS2_MIA_CHECKED)  win_flags |= MF_CHECKED;
        if (attr & OS2_MIA_DISABLED) win_flags |= MF_GRAYED;
        if (style & OS2_MIS_BREAK)   win_flags |= MF_MENUBREAK;
        if (style & OS2_MIS_BREAKSEP) win_flags |= MF_MENUBARBREAK;

        if (style & OS2_MIS_SEPARATOR) {
            AppendMenuA(hMenu, MF_SEPARATOR | win_flags, 0, NULL);
            continue;
        }

        if (style & OS2_MIS_BITMAP) {
            if (pos + sizeof(uint16_t) <= size) {
                pos += sizeof(uint16_t);
            }
            if (style & OS2_MIS_SUBMENU) {
                HMENU hSub = CreatePopupMenu();
                pos = parse_os2_menu_level(buf, size, pos, hSub, FALSE);
                AppendMenuA(hMenu, MF_POPUP | MF_STRING | win_flags, (UINT_PTR)hSub, "System");
            }
            continue;
        }

        char raw_text[256] = {0};
        char win_text[256] = {0};

        if (pos < size) {
            size_t len = 0;
            while (pos + len < size && buf[pos + len] != '\0' && len < sizeof(raw_text) - 1) {
                raw_text[len] = (char)buf[pos + len];
                len++;
            }
            raw_text[len] = '\0';
            pos += len;
            if (pos < size && buf[pos] == '\0') pos++;
        }

        convert_os2_menu_text(raw_text, win_text, sizeof(win_text));
        if (win_text[0] == '\0') {
            snprintf(win_text, sizeof(win_text), "Item %u", id);
        }

        if (style & OS2_MIS_SUBMENU) {
            /* Alinha se houver 1 byte de padding antes do sub-template */
            if (pos + sizeof(OS2_MENUTEMPLATE_HDR) <= size) {
                const OS2_MENUTEMPLATE_HDR *sub = (const OS2_MENUTEMPLATE_HDR *)(buf + pos);
                if (sub->version != 0 && pos + 1 + sizeof(OS2_MENUTEMPLATE_HDR) <= size) {
                    const OS2_MENUTEMPLATE_HDR *sub_aligned = (const OS2_MENUTEMPLATE_HDR *)(buf + pos + 1);
                    if (sub_aligned->version == 0) pos += 1;
                }
            }
            HMENU hSub = CreatePopupMenu();
            pos = parse_os2_menu_level(buf, size, pos, hSub, FALSE);
            AppendMenuA(hMenu, MF_POPUP | MF_STRING | win_flags, (UINT_PTR)hSub, win_text);
        } else {
            AppendMenuA(hMenu, MF_STRING | win_flags, (UINT_PTR)id, win_text);
        }
    }

    (void)is_top_bar;
    return pos;
}

HMENU pmwin_build_hmenu_from_resource(ULONG hmod, ULONG idMenu) {
    HMODULE hCore = GetModuleHandleA(NULL);
    PFN_wineos2_find_lx_resource pfnFindRsrc = hCore
        ? (PFN_wineos2_find_lx_resource)GetProcAddress(hCore, "wineos2_find_lx_resource")
        : NULL;
    if (!pfnFindRsrc) return NULL;

    uint32_t rsrc_size = 0;
    const uint8_t *data = (const uint8_t *)pfnFindRsrc(OS2_RT_MENU, (uint16_t)idMenu, &rsrc_size);
    if (!data || rsrc_size < sizeof(OS2_MENUTEMPLATE_HDR)) {
        return NULL;
    }

    printf("[PMWIN RT_MENU DUMP] ");
    for (uint32_t k = 0; k < 48 && k < rsrc_size; k++) printf("%02X ", data[k]);
    printf("\n");
    fflush(stdout);


    HMENU hMenu = CreateMenu();
    if (!hMenu) return NULL;

    parse_os2_menu_level(data, rsrc_size, 0, hMenu, TRUE);
    printf("[PMWIN] Built HMENU=%p from RT_MENU id=%u (size=%u)\n", hMenu, idMenu, rsrc_size);
    fflush(stdout);
    return hMenu;
}

/* Handle OS/2 MM_* messages sent to a Menu HWND/HMENU */
ULONG pmwin_handle_menu_message(HMENU hMenu, HWND hwndOwner, ULONG msg, ULONG mp1, ULONG mp2) {
    if (!hMenu) return 0;

    switch (msg) {
        case OS2_MM_QUERYITEMCOUNT:
            return (ULONG)GetMenuItemCount(hMenu);

        case OS2_MM_DELETEITEM: {
            uint16_t id = (uint16_t)(mp1 & 0xFFFFU);
            BOOL rc = DeleteMenu(hMenu, id, MF_BYCOMMAND);
            if (hwndOwner) DrawMenuBar(hwndOwner);
            return rc ? TRUE : FALSE;
        }

        case OS2_MM_SETITEMATTR: {
            uint16_t id   = (uint16_t)(mp1 & 0xFFFFU);
            uint16_t mask = (uint16_t)(mp2 & 0xFFFFU);
            uint16_t val  = (uint16_t)((mp2 >> 16) & 0xFFFFU);

            if (mask & OS2_MIA_CHECKED) {
                CheckMenuItem(hMenu, id, MF_BYCOMMAND | ((val & OS2_MIA_CHECKED) ? MF_CHECKED : MF_UNCHECKED));
            }
            if (mask & OS2_MIA_DISABLED) {
                EnableMenuItem(hMenu, id, MF_BYCOMMAND | ((val & OS2_MIA_DISABLED) ? MF_GRAYED : MF_ENABLED));
            }
            if (hwndOwner) DrawMenuBar(hwndOwner);
            return TRUE;
        }

        case OS2_MM_QUERYITEMATTR: {
            uint16_t id   = (uint16_t)(mp1 & 0xFFFFU);
            uint16_t mask = (uint16_t)(mp2 & 0xFFFFU);
            UINT state = GetMenuState(hMenu, id, MF_BYCOMMAND);
            if (state == (UINT)-1) return 0;

            uint16_t res = 0;
            if ((mask & OS2_MIA_CHECKED) && (state & MF_CHECKED))   res |= OS2_MIA_CHECKED;
            if ((mask & OS2_MIA_DISABLED) && (state & MF_GRAYED))   res |= OS2_MIA_DISABLED;
            return (ULONG)res;
        }

        case OS2_MM_SETITEMTEXT: {
            uint16_t id = (uint16_t)(mp1 & 0xFFFFU);
            const char *psz = (const char *)(uintptr_t)mp2;
            char win_text[256] = {0};
            if (psz) convert_os2_menu_text(psz, win_text, sizeof(win_text));
            ModifyMenuA(hMenu, id, MF_BYCOMMAND | MF_STRING, id, win_text);
            if (hwndOwner) DrawMenuBar(hwndOwner);
            return TRUE;
        }

        case OS2_MM_QUERYITEMTEXT: {
            uint16_t id  = (uint16_t)(mp1 & 0xFFFFU);
            int max_len  = (int)((mp1 >> 16) & 0xFFFFU);
            char *psz    = (char *)(uintptr_t)mp2;
            if (!psz || max_len <= 0) return 0;
            return (ULONG)GetMenuStringA(hMenu, id, psz, max_len, MF_BYCOMMAND);
        }

        case OS2_MM_INSERTITEM: {
            POS2_MENUITEM32 pmi = (POS2_MENUITEM32)(uintptr_t)mp1;
            const char *psz = (const char *)(uintptr_t)mp2;
            if (!pmi) return 0;

            char win_text[256] = {0};
            if (psz) convert_os2_menu_text(psz, win_text, sizeof(win_text));

            UINT flags = MF_BYPOSITION | ((pmi->afStyle & OS2_MIS_SEPARATOR) ? MF_SEPARATOR : MF_STRING);
            if (pmi->afAttribute & OS2_MIA_CHECKED)  flags |= MF_CHECKED;
            if (pmi->afAttribute & OS2_MIA_DISABLED) flags |= MF_GRAYED;

            UINT pos = (pmi->iPosition < 0) ? (UINT)-1 : (UINT)pmi->iPosition;
            InsertMenuA(hMenu, pos, flags, pmi->id, win_text);
            if (hwndOwner) DrawMenuBar(hwndOwner);
             return (ULONG)pmi->iPosition;
            }
            default:
            return 0;
      }
}

/* Win32LoadMenu (#779) */
ULONG CDECL os2_WinLoadMenu(ULONG hwndParent, ULONG hmod, ULONG idMenu) {
HMENU hMenu = pmwin_build_hmenu_from_resource(hmod, idMenu);
if (!hMenu) return 0;
if (hwndParent > 2) {
HWND hwnd = (HWND)(uintptr_t)hwndParent;
SetMenu(hwnd, hMenu);
SetPropA(hwnd, "WineOS2HMenu", (HANDLE)hMenu);
DrawMenuBar(hwnd);
}
return (ULONG)(uintptr_t)hMenu;
}
uint32_t CDECL os2_Win32LoadMenu(CPU386_STATE *cpu) {
uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
return (uint32_t)os2_WinLoadMenu(args[0], args[1], args[2]);
}

/* Win16LoadMenu (Ord 100 / 10125 alias) -> 8 bytes */
uint32_t CDECL os2_Win16LoadMenu(CPU286_Context *ctx) {
uint32_t hwndParent = *(uint32_t *)mode16to32(ctx->ss, ctx->sp + 4);
uint16_t hmod       = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 2);
uint16_t idMenu     = *(uint16_t *)mode16to32(ctx->ss, ctx->sp + 0);
return cpu286_ret32(ctx, (uint32_t)os2_WinLoadMenu(hwndParent, (ULONG)hmod, (ULONG)idMenu));
}