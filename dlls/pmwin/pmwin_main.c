/*
 *  pmwin_main.c - OS/2 32-bit PMWIN Subsystem Bootstrap
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <stdio.h>

#include "os2types.h"
#include "wineos2_286cpu.h"
#include "wineos2_386cpu.h"

OS2_LDT_ENTRY* virtual_ldt = NULL;
OS2_IDT_ENTRY* virtual_idt = NULL;
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_idt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

/* pmwin_msg.c (7) */
extern uint32_t CDECL os2_Win16Initialize(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16Terminate(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16CreateMsgQueue(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DestroyMsgQueue(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetCp(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16GetMsg(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16DispatchMsg(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win32CreateMsgQueue(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DestroyMsgQueue(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32Initialize(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetCp(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32Terminate(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DispatchMsg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32GetMsg(CPU386_STATE *cpu);

/* pmwin_wnd.c (15) */
extern uint32_t CDECL os2_Win16CreateStdWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DestroyWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16ShowWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetWindowPos(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryWindowPos(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryWindowRect(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16WindowFromID(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetWindowText(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16IsWindowEnabled(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryWindowULong(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetWindowULong(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryWindowUShort(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetWindowUShort(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16DefWindowProc(CPU286_Context *ctx);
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
extern uint16_t CDECL os2_Win16CalcFrameRect(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DismissDlg(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16IsWindowVisible(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16LoadAccelTable(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16MessageBox(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryAnchorBlock(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QuerySysValue(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetAccelTable(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetFocus(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16SendMsg(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16PostMsg(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16SendDlgItemMsg(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16DefDlgProc(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetPresParam(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryPresParam(CPU286_Context *ctx);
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

extern uint16_t CDECL os2_Win16RegisterClass(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16BeginPaint(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16EndPaint(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win32RegisterClass(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32BeginPaint(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32EndPaint(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32FillRect(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32InvalidateRect(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowProcess(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetCapture(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32StartTimer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32StopTimer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32LoadPointer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DestroyPointer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetPointer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32DrawPointer(CPU386_STATE *cpu);

extern uint16_t CDECL os2_Win16FillRect(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16InvalidateRect(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryWindowProcess(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetCapture(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16StartTimer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16StopTimer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16LoadPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DestroyPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DrawPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16DlgBox(CPU286_Context *ctx);

extern uint32_t CDECL os2_Win32SetPointerPos(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryPointerPos(CPU386_STATE *cpu);
extern uint16_t CDECL os2_Win16SetPointerPos(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryPointerPos(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win32LoadString(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32QueryVisibleRegion(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetVisibleRegionNotify(CPU386_STATE *cpu);

extern uint32_t os2_Win32GetPS(CPU386_STATE *cpu);              
extern uint32_t os2_Win32MapWindowPoints(CPU386_STATE *cpu);    
extern uint32_t os2_Win32OpenWindowDC(CPU386_STATE *cpu);    
extern uint32_t os2_Win32QueryDesktopWindow(CPU386_STATE *cpu);  
extern uint32_t os2_Win32QuerySysPointer(CPU386_STATE *cpu); 
extern uint32_t os2_Win32QueryWindowDC(CPU386_STATE *cpu);    
extern uint32_t os2_Win32ReleasePS(CPU386_STATE *cpu);      
extern uint32_t os2_Win32ShowCursor(CPU386_STATE *cpu);          
extern uint32_t os2_Win32ShowPointer(CPU386_STATE *cpu);        
extern uint32_t os2_Win32StartTimer(CPU386_STATE *cpu);    
extern uint32_t os2_Win32StopTimer(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32ProcessDlg(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32Alarm(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32GetKeyState(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryCapture(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowText(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32LoadMenu(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win16LoadMenu(CPU286_Context *ctx);

extern uint32_t CDECL os2_Win32CreateWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32LoadMessage(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32EnableWindow(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32EnableWindowUpdate(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win32QueryDlgItemText(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetDlgItemText(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win16LoadDlg(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16CreateDlg(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16ProcessDlg(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetDlgItemShort(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryDlgItemShort(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16MapDlgPoints(CPU286_Context *ctx);

extern uint32_t CDECL os2_Win32CreateDlg(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetDlgItemShort(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryDlgItemShort(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32MapDlgPoints(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Win16CreateWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16EnableWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16EnableWindowUpdate(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryDesktopWindow(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryWindowDC(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16GetPS(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16ReleasePS(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryWindowText(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16ShowCursor(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryCapture(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16GetKeyState(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QuerySysPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16ShowPointer(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16MapWindowPoints(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16Alarm(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16OpenWindowDC(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16SubclassWindow(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16QueryDlgItemText(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetDlgItemText(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16LoadString(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16LoadMessage(CPU286_Context *ctx);

extern uint16_t CDECL os2_Win16DrawText(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16QueryWindowPtr(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16SetWindowPtr(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16InvalidateRegion(CPU286_Context *ctx);

extern uint32_t CDECL os2_Win32DrawText(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32QueryWindowPtr(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32SetWindowPtr(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32InvalidateRegion(CPU386_STATE *cpu);

extern uint16_t CDECL os2_Win16SetActiveWindow(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win32SetActiveWindow(CPU386_STATE *cpu);


BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        HMODULE hCore;
        PFN_wineos2_register_callgate pfnRegister;
        PFN_wineos2_register_syscall32 pfnRegister32;
        PFN_wineos2_get_ldt_ptr pfnGetLdt;
        PFN_wineos2_get_idt_ptr pfnGetIdt;
        PFN_wineos2_get_syscall32_ptr pfnGetSyscall32;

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

        /* =====================================================================
         * 16-BIT NE CALLGATES 
         * ===================================================================== */

        pfnRegister("PMWIN", 1,  "WINQUERYDESKTOPWINDOW", 4,  os2_Win16QueryDesktopWindow);
        pfnRegister("PMWIN", 3,   "WINREGISTERCLASS",      18, os2_Win16RegisterClass);
        pfnRegister("PMWIN", 6,   "WINCREATEWINDOW",       38, os2_Win16CreateWindow);
        pfnRegister("PMWIN", 7,   "WINDESTROYWINDOW",      4,  os2_Win16DestroyWindow);
        pfnRegister("PMWIN", 8,   "WINSETWINDOWPOS",       18, os2_Win16SetWindowPos);
        pfnRegister("PMWIN", 10,  "WINQUERYWINDOWPOS",     8,  os2_Win16QueryWindowPos);
        pfnRegister("PMWIN", 11,  "WINENABLEWINDOW",       6,  os2_Win16EnableWindow);
        pfnRegister("PMWIN", 12,  "WINISWINDOWENABLED",    4,  os2_Win16IsWindowEnabled);
        pfnRegister("PMWIN", 13,  "WINSHOWWINDOW",         6,  os2_Win16ShowWindow);
        pfnRegister("PMWIN", 14,  "WINENABLEWINDOWUPDATE", 8,  os2_Win16EnableWindowUpdate);
        pfnRegister("PMWIN", 15,  "WINISWINDOWVISIBLE",    4,  os2_Win16IsWindowVisible);
        pfnRegister("PMWIN", 16,  "WINSETWINDOWTEXT",      8,  os2_Win16SetWindowText);
        pfnRegister("PMWIN", 17,  "WINQUERYWINDOWTEXT",    10, os2_Win16QueryWindowText);
        pfnRegister("PMWIN", 19,  "WINWINDOWFROMID",       6,  os2_Win16WindowFromID);
        pfnRegister("PMWIN", 25,  "WINQUERYWINDOW",        8,  os2_Win16QueryWindow);
        pfnRegister("PMWIN", 26,  "WINQUERYWINDOWRECT",    8,  os2_Win16QueryWindowRect);
        pfnRegister("PMWIN", 27,  "WINQUERYWINDOWPROCESS", 12, os2_Win16QueryWindowProcess);
        pfnRegister("PMWIN", 28,  "WINSETWINDOWUSHORT",    8,  os2_Win16SetWindowUShort);
        pfnRegister("PMWIN", 29,  "WINQUERYWINDOWUSHORT",  6,  os2_Win16QueryWindowUShort);
        pfnRegister("PMWIN", 30,  "WINSETWINDOWULONG",     10, os2_Win16SetWindowULong);
        pfnRegister("PMWIN", 31,  "WINQUERYWINDOWULONG",   6,  os2_Win16QueryWindowULong);
        pfnRegister("PMWIN", 36, "WINMAPWINDOWPOINTS",    14, os2_Win16MapWindowPoints);
        pfnRegister("PMWIN", 37,  "WINSUBCLASSWINDOW",     8,  os2_Win16SubclassWindow);
        pfnRegister("PMWIN", 41, "WINOPENWINDOWDC",       4,  os2_Win16OpenWindowDC);
        pfnRegister("PMWIN", 43,  "WINGETPS",              4,  os2_Win16GetPS);
        pfnRegister("PMWIN", 44,  "WINRELEASEPS",          4,  os2_Win16ReleasePS);
        pfnRegister("PMWIN", 45,  "WINBEGINPAINT",         12, os2_Win16BeginPaint);
        pfnRegister("PMWIN", 46,  "WINENDPAINT",           4,  os2_Win16EndPaint);
        pfnRegister("PMWIN", 47,  "WININVALIDATERECT",     10, os2_Win16InvalidateRect);
        pfnRegister("PMWIN", 48,  "WININVALIDATEREGION", 10, os2_Win16InvalidateRegion);
        pfnRegister("PMWIN", 58,  "WINCREATEMSGQUEUE",     6,  os2_Win16CreateMsgQueue);
        pfnRegister("PMWIN", 59,  "WINDESTROYMSGQUEUE",    4,  os2_Win16DestroyMsgQueue);
        pfnRegister("PMWIN", 61,  "WINSENDMSG",            14, os2_Win16SendMsg);
        pfnRegister("PMWIN", 65,  "WINGETMSG",             16, os2_Win16GetMsg);
        pfnRegister("PMWIN", 68,  "WINDISPATCHMSG",        8,  os2_Win16DispatchMsg);
        pfnRegister("PMWIN", 69,  "WINPOSTMSG",            14, os2_Win16PostMsg);
        pfnRegister("PMWIN", 75,  "WINSETCAPTURE",         8,  os2_Win16SetCapture);
        pfnRegister("PMWIN", 76,  "WINQUERYCAPTURE",       4,  os2_Win16QueryCapture);
        pfnRegister("PMWIN", 77,  "WINSETFOCUS",           8,  os2_Win16SetFocus);
        pfnRegister("PMWIN", 79, "WINSETACTIVEWINDOW",     8, os2_Win16SetActiveWindow);
        pfnRegister("PMWIN", 84,  "WINSTARTTIMER",         12, os2_Win16StartTimer);
        pfnRegister("PMWIN", 85,  "WINSTOPTIMER",          10, os2_Win16StopTimer);
        pfnRegister("PMWIN", 87,  "WINLOADPOINTER",        8,  os2_Win16LoadPointer);
        pfnRegister("PMWIN", 89,  "WINDESTROYPOINTER",     4,  os2_Win16DestroyPointer);
        pfnRegister("PMWIN", 91,  "WINQUERYSYSPOINTER",    8,  os2_Win16QuerySysPointer);
        pfnRegister("PMWIN", 92,  "WINSETPOINTER",         8,  os2_Win16SetPointer);
        pfnRegister("PMWIN", 94,  "WINSHOWPOINTER",        6,  os2_Win16ShowPointer);
        pfnRegister("PMWIN", 95,  "WINSETPOINTERPOS",      8,  os2_Win16SetPointerPos);
        pfnRegister("PMWIN", 96,  "WINQUERYPOINTERPOS",    8,  os2_Win16QueryPointerPos);
        pfnRegister("PMWIN", 100,  "WINSHOWCURSOR",         6,  os2_Win16ShowCursor);
        pfnRegister("PMWIN", 102, "WINLOADACCELTABLE",     8,  os2_Win16LoadAccelTable);
        pfnRegister("PMWIN", 106, "WINSETACCELTABLE",      12, os2_Win16SetAccelTable);
        pfnRegister("PMWIN", 122, "WINLOADDLG",           22, os2_Win16LoadDlg);
        pfnRegister("PMWIN", 123, "WINCREATEDLG",         20, os2_Win16CreateDlg);
        pfnRegister("PMWIN", 124, "WINPROCESSDLG",        4,  os2_Win16ProcessDlg);
        pfnRegister("PMWIN", 125, "WINDLGBOX",             20, os2_Win16DlgBox);
        pfnRegister("PMWIN", 126, "WINDISMISSDLG",         6,  os2_Win16DismissDlg);
        pfnRegister("PMWIN", 127, "WINSENDDLGITEMMSG",     16, os2_Win16SendDlgItemMsg);
        pfnRegister("PMWIN", 128, "WINSETDLGITEMSHORT",   10, os2_Win16SetDlgItemShort);
        pfnRegister("PMWIN", 129, "WINQUERYDLGITEMSHORT", 12, os2_Win16QueryDlgItemShort);
        pfnRegister("PMWIN", 130, "WINMAPDLGPOINTS",      12, os2_Win16MapDlgPoints);
        pfnRegister("PMWIN", 134, "WINSETDLGITEMTEXT",     10, os2_Win16SetDlgItemText);
        pfnRegister("PMWIN", 135, "WINQUERYDLGITEMTEXT",   12, os2_Win16QueryDlgItemText);
        pfnRegister("PMWIN", 136, "WINLOADMENU",           8,  os2_Win16LoadMenu);
        pfnRegister("PMWIN", 138, "WINALARM",              6,  os2_Win16Alarm);
        pfnRegister("PMWIN", 139, "WINMESSAGEBOX",         20, os2_Win16MessageBox);
        pfnRegister("PMWIN", 140, "WINCREATESTDWINDOW",    32, os2_Win16CreateStdWindow);
        pfnRegister("PMWIN", 143, "WINCALCFRAMERECT",      10, os2_Win16CalcFrameRect);
        pfnRegister("PMWIN", 149, "WINQUERYSYSVALUE",      6,  os2_Win16QuerySysValue);
        pfnRegister("PMWIN", 157, "WINLOADSTRING",         14, os2_Win16LoadString);
        pfnRegister("PMWIN", 158, "WINLOADMESSAGE",        14, os2_Win16LoadMessage);
        pfnRegister("PMWIN", 173, "WINFILLRECT",           12, os2_Win16FillRect);
        pfnRegister("PMWIN", 177, "WINDRAWPOINTER",        14, os2_Win16DrawPointer);
        pfnRegister("PMWIN", 178, "WINDEFWINDOWPROC",      14, os2_Win16DefWindowProc);
        pfnRegister("PMWIN", 179, "WINDEFDLGPROC",         14, os2_Win16DefDlgProc);
        pfnRegister("PMWIN", 211,  "WINGETKEYSTATE",        6,  os2_Win16GetKeyState);
        pfnRegister("PMWIN", 215, "WINSETCP",              6,  os2_Win16SetCp);
        pfnRegister("PMWIN", 246, "WININITIALIZE",         2,  os2_Win16Initialize);
        pfnRegister("PMWIN", 247, "WINTERMINATE",          4,  os2_Win16Terminate);
        pfnRegister("PMWIN", 265,  "WINQUERYWINDOWDC",      4,  os2_Win16QueryWindowDC);
        pfnRegister("PMWIN", 267, "WINDRAWTEXT",         24, os2_Win16DrawText);
        pfnRegister("PMWIN", 269, "WINQUERYWINDOWPTR",    6, os2_Win16QueryWindowPtr);
        pfnRegister("PMWIN", 270, "WINSETWINDOWPTR",     10, os2_Win16SetWindowPtr);
        pfnRegister("PMWIN", 301, "WINSETPRESPARAM",       14, os2_Win16SetPresParam);
        pfnRegister("PMWIN", 302, "WINQUERYPRESPARAM",     24, os2_Win16QueryPresParam);
        pfnRegister("PMWIN", 609, "WINQUERYANCHORBLOCK",   4,  os2_Win16QueryAnchorBlock);

        /* =====================================================================
         * 32-BIT LX SYSCALLS 
         * ===================================================================== */
        pfnRegister32("PMWIN", 701,  "WINALARM",                  os2_Win32Alarm);
        pfnRegister32("PMWIN", 703,  "WINBEGINPAINT",             os2_Win32BeginPaint);
        pfnRegister32("PMWIN", 704,  "WINCALCFRAMERECT",          os2_Win32CalcFrameRect);
        pfnRegister32("PMWIN", 716,  "WINCREATEMSGQUEUE",         os2_Win32CreateMsgQueue);
        pfnRegister32("PMWIN", 726,  "WINDESTROYMSGQUEUE",        os2_Win32DestroyMsgQueue);
        pfnRegister32("PMWIN", 727,  "WINDESTROYPOINTER",         os2_Win32DestroyPointer);
        pfnRegister32("PMWIN", 728,  "WINDESTROYWINDOW",          os2_Win32DestroyWindow);
        pfnRegister32("PMWIN", 729,  "WINDISMISSDLG",             os2_Win32DismissDlg);
        pfnRegister32("PMWIN", 734,  "WINDRAWPOINTER",            os2_Win32DrawPointer);
        pfnRegister32("PMWIN", 735, "WINENABLEWINDOW",       os2_Win32EnableWindow);
        pfnRegister32("PMWIN", 736, "WINENABLEWINDOWUPDATE", os2_Win32EnableWindowUpdate);
        pfnRegister32("PMWIN", 738,  "WINENDPAINT",               os2_Win32EndPaint);
        pfnRegister32("PMWIN", 743,  "WINFILLRECT",               os2_Win32FillRect);
        pfnRegister32("PMWIN", 752,  "WINGETKEYSTATE",            os2_Win32GetKeyState);
        pfnRegister32("PMWIN", 766, "WININVALIDATEREGION", os2_Win32InvalidateRegion);
        pfnRegister32("PMWIN", 757,  "WINGETPS",                  os2_Win32GetPS);
        pfnRegister32("PMWIN", 763,  "WININITIALIZE",             os2_Win32Initialize);
        pfnRegister32("PMWIN", 765,  "WININVALIDATERECT",         os2_Win32InvalidateRect);
        pfnRegister32("PMWIN", 773,  "WINISWINDOWENABLED",        os2_Win32IsWindowEnabled);
        pfnRegister32("PMWIN", 775,  "WINISWINDOWVISIBLE",        os2_Win32IsWindowVisible);
        pfnRegister32("PMWIN", 776,  "WINLOADACCELTABLE",         os2_Win32LoadAccelTable);
        pfnRegister32("PMWIN", 778,  "WINLOADMENU",               os2_Win32LoadMenu);
        pfnRegister32("PMWIN", 779,  "WINLOADMESSAGE",            os2_Win32LoadMessage);
        pfnRegister32("PMWIN", 780,  "WINLOADPOINTER",            os2_Win32LoadPointer);
        pfnRegister32("PMWIN", 781,  "WINLOADSTRING",             os2_Win32LoadString);
        pfnRegister32("PMWIN", 787, "WINMAPDLGPOINTS",      os2_Win32MapDlgPoints);
        pfnRegister32("PMWIN", 788,  "WINMAPWINDOWPOINTS",        os2_Win32MapWindowPoints);
        pfnRegister32("PMWIN", 789,  "WINMESSAGEBOX",             os2_Win32MessageBox);
        pfnRegister32("PMWIN", 794,  "WINOPENWINDOWDC",           os2_Win32OpenWindowDC);
        pfnRegister32("PMWIN", 796,  "WINPROCESSDLG",             os2_Win32ProcessDlg);
        pfnRegister32("PMWIN", 800,  "WINQUERYANCHORBLOCK",       os2_Win32QueryAnchorBlock);
        pfnRegister32("PMWIN", 804,  "WINQUERYCAPTURE",           os2_Win32QueryCapture);
        pfnRegister32("PMWIN", 813,  "WINQUERYDESKTOPWINDOW",     os2_Win32QueryDesktopWindow);
        pfnRegister32("PMWIN", 814,  "WINQUERYDLGITEMSHORT",      os2_Win32QueryDlgItemShort);
        pfnRegister32("PMWIN", 815,  "WINQUERYDLGITEMTEXT",       os2_Win32QueryDlgItemText);
        pfnRegister32("PMWIN", 823,  "WINQUERYPOINTERPOS",        os2_Win32QueryPointerPos);
        pfnRegister32("PMWIN", 828,  "WINQUERYSYSPOINTER",        os2_Win32QuerySysPointer);
        pfnRegister32("PMWIN", 829,  "WINQUERYSYSVALUE",          os2_Win32QuerySysValue);
        pfnRegister32("PMWIN", 834,  "WINQUERYWINDOW",            os2_Win32QueryWindow);
        pfnRegister32("PMWIN", 835,  "WINQUERYWINDOWDC",          os2_Win32QueryWindowDC);
        pfnRegister32("PMWIN", 837,  "WINQUERYWINDOWPOS",         os2_Win32QueryWindowPos);
        pfnRegister32("PMWIN", 838,  "WINQUERYWINDOWPROCESS",     os2_Win32QueryWindowProcess);
        pfnRegister32("PMWIN", 839, "WINQUERYWINDOWPTR",   os2_Win32QueryWindowPtr);
        pfnRegister32("PMWIN", 840,  "WINQUERYWINDOWRECT",        os2_Win32QueryWindowRect);
        pfnRegister32("PMWIN", 841,  "WINQUERYWINDOWTEXT",        os2_Win32QueryWindowText);
        pfnRegister32("PMWIN", 843,  "WINQUERYWINDOWULONG",       os2_Win32QueryWindowULong);
        pfnRegister32("PMWIN", 844,  "WINQUERYWINDOWUSHORT",      os2_Win32QueryWindowUShort);
        pfnRegister32("PMWIN", 848,  "WINRELEASEPS",              os2_Win32ReleasePS);
        pfnRegister32("PMWIN", 850,  "WINSETACCELTABLE",          os2_Win32SetAccelTable);
        pfnRegister32("PMWIN", 851, "WINSETACTIVEWINDOW",         os2_Win32SetActiveWindow);
        pfnRegister32("PMWIN", 852,  "WINSETCAPTURE",             os2_Win32SetCapture);
        pfnRegister32("PMWIN", 853,  "WINSETCAPTURE",             os2_Win32SetCapture);
        pfnRegister32("PMWIN", 857,  "WINSETCP",                  os2_Win32SetCp);
        pfnRegister32("PMWIN", 858,  "WINSETDLGITEMSHORT",        os2_Win32SetDlgItemShort);
        pfnRegister32("PMWIN", 859,  "WINSETDLGITEMTEXT",         os2_Win32SetDlgItemText);
        pfnRegister32("PMWIN", 860,  "WINSETFOCUS",               os2_Win32SetFocus);
        pfnRegister32("PMWIN", 866,  "WINSETPOINTER",             os2_Win32SetPointer);
        pfnRegister32("PMWIN", 867,  "WINSETPOINTERPOS",          os2_Win32SetPointerPos);
        pfnRegister32("PMWIN", 875,  "WINSETWINDOWPOS",           os2_Win32SetWindowPos);
        pfnRegister32("PMWIN", 876, "WINSETWINDOWPTR",     os2_Win32SetWindowPtr);
        pfnRegister32("PMWIN", 877,  "WINSETWINDOWTEXT",          os2_Win32SetWindowText);
        pfnRegister32("PMWIN", 878,  "WINSETWINDOWULONG",         os2_Win32SetWindowULong);
        pfnRegister32("PMWIN", 879,  "WINSETWINDOWUSHORT",        os2_Win32SetWindowUShort);
        pfnRegister32("PMWIN", 880,  "WINSHOWCURSOR",             os2_Win32ShowCursor);
        pfnRegister32("PMWIN", 881,  "WINSHOWPOINTER",            os2_Win32ShowPointer);
        pfnRegister32("PMWIN", 883,  "WINSHOWWINDOW",             os2_Win32ShowWindow);
        pfnRegister32("PMWIN", 884,  "WINSTARTTIMER",             os2_Win32StartTimer);
        pfnRegister32("PMWIN", 885,  "WINSTOPTIMER",              os2_Win32StopTimer);
        pfnRegister32("PMWIN", 888,  "WINTERMINATE",              os2_Win32Terminate);
        pfnRegister32("PMWIN", 899,  "WINWINDOWFROMID",           os2_Win32WindowFromID);
        pfnRegister32("PMWIN", 903,  "WINSENDDLGITEMMSG",         os2_Win32SendDlgItemMsg);
        pfnRegister32("PMWIN", 908,  "WINCREATESTDWINDOW",        os2_Win32CreateStdWindow);
        pfnRegister32("PMWIN", 909,  "WINCREATEWINDOW",           os2_Win32CreateWindow);
        pfnRegister32("PMWIN", 910,  "WINDEFDLGPROC",             os2_Win32DefDlgProc);
        pfnRegister32("PMWIN", 911,  "WINDEFWINDOWPROC",          os2_Win32DefWindowProc);
        pfnRegister32("PMWIN", 912,  "WINDISPATCHMSG",            os2_Win32DispatchMsg);
        pfnRegister32("PMWIN", 913, "WINDRAWTEXT",         os2_Win32DrawText);
        pfnRegister32("PMWIN", 915,  "WINGETMSG",                 os2_Win32GetMsg);
        pfnRegister32("PMWIN", 919,  "WINPOSTMSG",                os2_Win32PostMsg);
        pfnRegister32("PMWIN", 920,  "WINSENDMSG",                os2_Win32SendMsg);
        pfnRegister32("PMWIN", 922,  "WINCREATEDLG",              os2_Win32CreateDlg);
        pfnRegister32("PMWIN", 923,  "WINDLGBOX",                 os2_Win32DlgBox);
        pfnRegister32("PMWIN", 924,  "WINLOADDLG",                os2_Win32LoadDlg);
        pfnRegister32("PMWIN", 926,  "WINREGISTERCLASS",          os2_Win32RegisterClass);
        pfnRegister32("PMWIN", 929,  "WINSUBCLASSWINDOW",         os2_Win32SubclassWindow);
        pfnRegister32("PMWIN", 938,  "WINSETPRESPARAM",           os2_Win32SetPresParam);
        pfnRegister32("PMWIN", 939,  "WINQUERYPRESPARAM",         os2_Win32QueryPresParam);
        pfnRegister32("PMWIN", 1000, "WINQUERYVISIBLEREGION",     os2_Win32QueryVisibleRegion);
        pfnRegister32("PMWIN", 1001, "WINSETVISIBLEREGIONNOTIFY", os2_Win32SetVisibleRegionNotify);


        printf("[PmWin] Autonomous 32-bit PMWIN registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}

