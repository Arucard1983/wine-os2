/*
 *  pmwin_main.c - OS/2 32-bit PMWIN Subsystem Bootstrap
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>

#include "os2types.h"
#include "wineos2_386cpu.h"

OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* pmwin_msg.c (7) */
extern uint32_t CDECL os2_Win32CreateMsgQueue(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DestroyMsgQueue(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32Initialize(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetCp(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32Terminate(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DispatchMsg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32GetMsg(CPU386_STATE *cpu);

/* pmwin_wnd.c (15) */
extern uint32_t CDECL os2_Win32DestroyWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32IsWindowEnabled(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowPos(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowRect(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowULong(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowUShort(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetWindowPos(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetWindowText(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetWindowULong(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetWindowUShort(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32ShowWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32WindowFromID(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32CreateStdWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DefWindowProc(CPU386_STATE *cpu);

/* pmwin_dlg.c (18) */
extern uint32_t CDECL os2_Win32CalcFrameRect(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DismissDlg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32IsWindowVisible(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32LoadAccelTable(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32MessageBox(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryAnchorBlock(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QuerySysValue(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetAccelTable(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetFocus(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SendDlgItemMsg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DefDlgProc(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32PostMsg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SendMsg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DlgBox(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32LoadDlg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SubclassWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetPresParam(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryPresParam(CPU386_STATE *cpu);

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;
        PFN_wineos2_register_syscall32 pfnRegister32;

        DisableThreadLibraryCalls(hinstDLL);

        hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        /* pmwin_msg.c */
        pfnRegister32("PMWIN", 716, "WINCREATEMSGQUEUE",  os2_Win32CreateMsgQueue);
        pfnRegister32("PMWIN", 726, "WINDESTROYMSGQUEUE", os2_Win32DestroyMsgQueue);
        pfnRegister32("PMWIN", 763, "WININITIALIZE",      os2_Win32Initialize);
        pfnRegister32("PMWIN", 857, "WINSETCP",           os2_Win32SetCp);
        pfnRegister32("PMWIN", 888, "WINTERMINATE",       os2_Win32Terminate);
        pfnRegister32("PMWIN", 912, "WINDISPATCHMSG",     os2_Win32DispatchMsg);
        pfnRegister32("PMWIN", 915, "WINGETMSG",          os2_Win32GetMsg);

        /* pmwin_wnd.c */
        pfnRegister32("PMWIN", 728, "WINDESTROYWINDOW",     os2_Win32DestroyWindow);
        pfnRegister32("PMWIN", 773, "WINISWINDOWENABLED",   os2_Win32IsWindowEnabled);
        pfnRegister32("PMWIN", 834, "WINQUERYWINDOW",       os2_Win32QueryWindow);
        pfnRegister32("PMWIN", 837, "WINQUERYWINDOWPOS",    os2_Win32QueryWindowPos);
        pfnRegister32("PMWIN", 840, "WINQUERYWINDOWRECT",   os2_Win32QueryWindowRect);
        pfnRegister32("PMWIN", 843, "WINQUERYWINDOWULONG",  os2_Win32QueryWindowULong);
        pfnRegister32("PMWIN", 844, "WINQUERYWINDOWUSHORT", os2_Win32QueryWindowUShort);
        pfnRegister32("PMWIN", 875, "WINSETWINDOWPOS",      os2_Win32SetWindowPos);
        pfnRegister32("PMWIN", 877, "WINSETWINDOWTEXT",     os2_Win32SetWindowText);
        pfnRegister32("PMWIN", 878, "WINSETWINDOWULONG",    os2_Win32SetWindowULong);
        pfnRegister32("PMWIN", 879, "WINSETWINDOWUSHORT",   os2_Win32SetWindowUShort);
        pfnRegister32("PMWIN", 883, "WINSHOWWINDOW",        os2_Win32ShowWindow);
        pfnRegister32("PMWIN", 899, "WINWINDOWFROMID",      os2_Win32WindowFromID);
        pfnRegister32("PMWIN", 908, "WINCREATESTDWINDOW",   os2_Win32CreateStdWindow);
        pfnRegister32("PMWIN", 911, "WINDEFWINDOWPROC",     os2_Win32DefWindowProc);

        /* pmwin_dlg.c */
        pfnRegister32("PMWIN", 704, "WINCALCFRAMERECT",   os2_Win32CalcFrameRect);
        pfnRegister32("PMWIN", 729, "WINDISMISSDLG",      os2_Win32DismissDlg);
        pfnRegister32("PMWIN", 775, "WINISWINDOWVISIBLE", os2_Win32IsWindowVisible);
        pfnRegister32("PMWIN", 776, "WINLOADACCELTABLE",  os2_Win32LoadAccelTable);
        pfnRegister32("PMWIN", 789, "WINMESSAGEBOX",      os2_Win32MessageBox);
        pfnRegister32("PMWIN", 800, "WINQUERYANCHORBLOCK", os2_Win32QueryAnchorBlock);
        pfnRegister32("PMWIN", 829, "WINQUERYSYSVALUE",   os2_Win32QuerySysValue);
        pfnRegister32("PMWIN", 850, "WINSETACCELTABLE",   os2_Win32SetAccelTable);
        pfnRegister32("PMWIN", 860, "WINSETFOCUS",        os2_Win32SetFocus);
        pfnRegister32("PMWIN", 903, "WINSENDDLGITEMMSG",  os2_Win32SendDlgItemMsg);
        pfnRegister32("PMWIN", 910, "WINDEFDLGPROC",      os2_Win32DefDlgProc);
        pfnRegister32("PMWIN", 919, "WINPOSTMSG",         os2_Win32PostMsg);
        pfnRegister32("PMWIN", 920, "WINSENDMSG",         os2_Win32SendMsg);
        pfnRegister32("PMWIN", 923, "WINDLGBOX",          os2_Win32DlgBox);
        pfnRegister32("PMWIN", 924, "WINLOADDLG",         os2_Win32LoadDlg);
        pfnRegister32("PMWIN", 929, "WINSUBCLASSWINDOW",  os2_Win32SubclassWindow);
        pfnRegister32("PMWIN", 938, "WINSETPRESPARAM",    os2_Win32SetPresParam);
        pfnRegister32("PMWIN", 939, "WINQUERYPRESPARAM",  os2_Win32QueryPresParam);

        printf("[PmWin] Autonomous 32-bit PMWIN registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}

