/*
 *  pmshapi_main.c - OS/2 32-bit PMSHAPI Subsystem Bootstrap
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
OS2_SYSCALL32_ENTRY* virtual_syscall32 = NULL;

typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

extern uint16_t CDECL os2_Prf16QueryProfileString(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16WriteProfileString(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16QueryProfileData(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16WriteProfileData(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16QueryProfileSize(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16CloseProfile(CPU286_Context *ctx);
extern uint32_t CDECL os2_Prf16OpenProfile(CPU286_Context *ctx);
extern uint16_t CDECL os2_Prf16QueryProfileInt(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16StartApp(CPU286_Context *ctx);
extern uint32_t CDECL os2_Win16AddSwitchEntry(CPU286_Context *ctx);
extern uint16_t CDECL os2_Win16RemoveSwitchEntry(CPU286_Context *ctx);

extern uint32_t CDECL os2_Prf32QueryProfileString(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32WriteProfileString(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32QueryProfileData(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32WriteProfileData(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32QueryProfileSize(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32CloseProfile(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32OpenProfile(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Prf32QueryProfileInt(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32StartApp(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32AddSwitchEntry(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Win32RemoveSwitchEntry(CPU386_STATE *cpu);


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

        pfnRegister = (PFN_wineos2_register_callgate)GetProcAddress(hCore, "wineos2_register_callgate");
        if (!pfnRegister) return FALSE;

        pfnGetLdt = (PFN_wineos2_get_ldt_ptr)GetProcAddress(hCore, "wineos2_get_ldt_ptr");
        if (pfnGetLdt) virtual_ldt = (OS2_LDT_ENTRY*)pfnGetLdt();

        pfnGetSyscall32 = (PFN_wineos2_get_syscall32_ptr)GetProcAddress(hCore, "wineos2_get_syscall32_ptr");
        if (pfnGetSyscall32) virtual_syscall32 = (OS2_SYSCALL32_ENTRY*)pfnGetSyscall32();

        pfnRegister32 = (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister("PMSHAPI", 32, "PRFQUERYPROFILEINT",    14, os2_Prf16QueryProfileInt);
        pfnRegister("PMSHAPI", 33, "PRFQUERYPROFILESTRING", 22, os2_Prf16QueryProfileString);
        pfnRegister("PMSHAPI", 34, "PRFWRITEPROFILESTRING", 16, os2_Prf16WriteProfileString);
        pfnRegister("PMSHAPI", 35, "PRFQUERYPROFILESIZE", 16, os2_Prf16QueryProfileSize);
        pfnRegister("PMSHAPI", 36, "PRFQUERYPROFILEDATA",   20, os2_Prf16QueryProfileData);
        pfnRegister("PMSHAPI", 37, "PRFWRITEPROFILEDATA",   18, os2_Prf16WriteProfileData);
        pfnRegister("PMSHAPI", 38, "PRFOPENPROFILE",      8,  os2_Prf16OpenProfile);
        pfnRegister("PMSHAPI", 39, "PRFCLOSEPROFILE",     4,  os2_Prf16CloseProfile);
        pfnRegister("PMSHAPI", 48, "WINADDSWITCHENTRY",     4,  os2_Win16AddSwitchEntry);
        pfnRegister("PMSHAPI", 68, "WINREMOVESWITCHENTRY",  4,  os2_Win16RemoveSwitchEntry);
        pfnRegister("PMSHAPI", 201, "WINSTARTAPP",           18, os2_Win16StartApp);

        pfnRegister32("PMSHAPI", 101, "PRFQUERYPROFILESIZE", os2_Prf32QueryProfileSize);
        pfnRegister32("PMSHAPI", 102, "PRFOPENPROFILE",        os2_Prf32OpenProfile);
        pfnRegister32("PMSHAPI", 103, "PRFCLOSEPROFILE",       os2_Prf32CloseProfile);
        pfnRegister32("PMSHAPI", 114, "PRFQUERYPROFILEINT",    os2_Prf32QueryProfileInt);
        pfnRegister32("PMSHAPI", 115, "PRFQUERYPROFILESTRING", os2_Prf32QueryProfileString);
        pfnRegister32("PMSHAPI", 116, "PRFWRITEPROFILESTRING", os2_Prf32WriteProfileString);
        pfnRegister32("PMSHAPI", 117, "PRFQUERYPROFILEDATA",   os2_Prf32QueryProfileData);
        pfnRegister32("PMSHAPI", 118, "PRFWRITEPROFILEDATA",   os2_Prf32WriteProfileData);
        pfnRegister32("PMSHAPI", 119, "WINSTARTAPP",           os2_Win32StartApp);
        pfnRegister32("PMSHAPI", 120, "WINADDSWITCHENTRY",     os2_Win32AddSwitchEntry);
        pfnRegister32("PMSHAPI", 129, "WINREMOVESWITCHENTRY",  os2_Win32RemoveSwitchEntry);

        printf("[PmShApi] Autonomous 32-bit PMSHAPI registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}

