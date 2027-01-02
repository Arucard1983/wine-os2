/*
 *  pmgpi_main.c - OS/2 32-bit PMGPI Subsystem Bootstrap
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
typedef void* (CDECL *PFN_wineos2_get_ldt_ptr)(void);
typedef uint16_t (CDECL *PFN_wineos2_register_callgate)(const char* mod_name, uint16_t ordinal, const char* func_name, uint16_t param_bytes, void* thunk_ptr);

typedef void* (CDECL *PFN_wineos2_get_syscall32_ptr)(void);
typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

extern uint32_t CDECL os2_Gpi32Box(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32CharStringAt(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32CloseSegment(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32DeleteBitmap(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32DeleteSegments(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32LoadBitmap(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32Line(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32Move(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32PaintRegion(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32PointArc(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32GetCharDirection(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetColor(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32BeginElement(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32CharString(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32CreateLogFont(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32EndArea(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32FullArc(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetArcParams(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetCharBox(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetCharSet(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetAttrs(CPU386_STATE *cpu);

extern uint16_t CDECL os2_Gpi16DeleteBitmap(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16LoadBitmap(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16CharStringAt(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16Line(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16Move(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetColor(CPU286_Context *ctx);

extern uint16_t CDECL os2_Gpi16CloseSegment(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16DeleteSegments(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetLineType(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetLineWidth(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetLineWidthGeom(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetLineEnd(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetLineJoin(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16Box(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16PointArc(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16GetCharDirection(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16CreateRegion(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16DestroyRegion(CPU286_Context *ctx);
extern uint32_t CDECL os2_Gpi16PaintRegion(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16QueryRegionRects(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16BeginElement(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetAttrs(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetArcParams(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16FullArc(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16EndArea(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16CreateLogFont(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetCharSet(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16SetCharBox(CPU286_Context *ctx);
extern uint16_t CDECL os2_Gpi16CharString(CPU286_Context *ctx);

extern uint32_t os2_Gpi32CreateRegion(CPU386_STATE *cpu);
extern uint32_t os2_Gpi32QueryRegionRects(CPU386_STATE *cpu);
extern uint32_t os2_Gpi32DestroyRegion(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Gpi32SetLineEnd(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetLineJoin(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetLineType(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetLineWidth(CPU386_STATE *cpu);
extern uint32_t CDECL os2_Gpi32SetLineWidthGeom(CPU386_STATE *cpu);

extern uint32_t CDECL os2_Gpi32BeginArea(CPU386_STATE *cpu);
extern uint16_t CDECL os2_Gpi16BeginArea(CPU286_Context *ctx);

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

        /* 16-bit Callgates */
        pfnRegister("PMGPI", 46, "GPICLOSESEGMENT",     4,  os2_Gpi16CloseSegment);
        pfnRegister("PMGPI", 47, "GPIDELETESEGMENTS",   12, os2_Gpi16DeleteSegments);
        pfnRegister("PMGPI", 70,  "GPIBEGINELEMENT",    12, os2_Gpi16BeginElement);
        pfnRegister("PMGPI", 97,  "GPISETATTRS",         18, os2_Gpi16SetAttrs);
        pfnRegister("PMGPI", 108, "GPISETCOLOR",         8,  os2_Gpi16SetColor);
        pfnRegister("PMGPI", 116, "GPISETLINETYPE",      8,  os2_Gpi16SetLineType);
        pfnRegister("PMGPI", 118, "GPISETLINEWIDTH",     8,  os2_Gpi16SetLineWidth);
        pfnRegister("PMGPI", 120, "GPISETLINEWIDTHGEOM", 8,  os2_Gpi16SetLineWidthGeom);
        pfnRegister("PMGPI", 122, "GPISETLINEEND",       8,  os2_Gpi16SetLineEnd);
        pfnRegister("PMGPI", 124, "GPISETLINEJOIN",      8,  os2_Gpi16SetLineJoin);
        pfnRegister("PMGPI", 128, "GPIMOVE",             8,  os2_Gpi16Move);
        pfnRegister("PMGPI", 129, "GPILINE",             8,  os2_Gpi16Line);
        pfnRegister("PMGPI", 131, "GPIBOX",              20, os2_Gpi16Box);
        pfnRegister("PMGPI", 134, "GPISETARCPARAMS",   8, os2_Gpi16SetArcParams);
        pfnRegister("PMGPI", 136, "GPIPOINTARC",         8,  os2_Gpi16PointArc);
        pfnRegister("PMGPI", 137, "GPIFULLARC",       10, os2_Gpi16FullArc);
        pfnRegister("PMGPI", 150, "GPIBEGINAREA", 8, os2_Gpi16BeginArea);
        pfnRegister("PMGPI", 151, "GPIENDAREA",        4, os2_Gpi16EndArea);
        pfnRegister("PMGPI", 154, "GPICREATELOGFONT", 14, os2_Gpi16CreateLogFont);
        pfnRegister("PMGPI", 168, "GPISETCHARSET",     6, os2_Gpi16SetCharSet);
        pfnRegister("PMGPI", 170, "GPISETCHARBOX",     8, os2_Gpi16SetCharBox);
        pfnRegister("PMGPI", 177, "GPIGETCHARDIRECTION", 4,  os2_Gpi16GetCharDirection);
        pfnRegister("PMGPI", 180, "GPICHARSTRING",    12, os2_Gpi16CharString);
        pfnRegister("PMGPI", 181, "GPICHARSTRINGAT",     16, os2_Gpi16CharStringAt);
        pfnRegister("PMGPI", 197, "GPIDELETEBITMAP",      4,  os2_Gpi16DeleteBitmap);
        pfnRegister("PMGPI", 208, "GPICREATEREGION",     10, os2_Gpi16CreateRegion);
        pfnRegister("PMGPI", 210, "GPIDESTROYREGION",    8,  os2_Gpi16DestroyRegion);
        pfnRegister("PMGPI", 217, "GPIQUERYREGIONRECTS", 20, os2_Gpi16QueryRegionRects);
        pfnRegister("PMGPI", 224, "GPIPAINTREGION",      8,  os2_Gpi16PaintRegion);
        pfnRegister("PMGPI", 399, "GPILOADBITMAP",   16, os2_Gpi16LoadBitmap); /* No 16-bit ?*/


        /* 32-bit Syscalls (Official IBM OS/2 32-bit Ordinals) */
        pfnRegister32("PMGPI", 352, "GPIBEGINAREA", os2_Gpi32BeginArea);
        pfnRegister32("PMGPI", 353, "GPIBEGINELEMENT",  os2_Gpi32BeginElement);
        pfnRegister32("PMGPI", 356, "GPIBOX",              os2_Gpi32Box);
        pfnRegister32("PMGPI", 358, "GPICHARSTRING",    os2_Gpi32CharString);
        pfnRegister32("PMGPI", 359, "GPICHARSTRINGAT",     os2_Gpi32CharStringAt);
        pfnRegister32("PMGPI", 361, "GPICLOSESEGMENT",     os2_Gpi32CloseSegment);
        pfnRegister32("PMGPI", 368, "GPICREATELOGFONT", os2_Gpi32CreateLogFont);
        pfnRegister32("PMGPI", 370, "GPICREATEREGION",     os2_Gpi32CreateRegion);
        pfnRegister32("PMGPI", 371, "GPIDELETEBITMAP",     os2_Gpi32DeleteBitmap);
        pfnRegister32("PMGPI", 377, "GPIDELETESEGMENTS",   os2_Gpi32DeleteSegments);
        pfnRegister32("PMGPI", 385, "GPIENDAREA",       os2_Gpi32EndArea);
        pfnRegister32("PMGPI", 393, "GPIFULLARC",       os2_Gpi32FullArc);
        pfnRegister32("PMGPI", 398, "GPILINE",             os2_Gpi32Line);
        pfnRegister32("PMGPI", 399, "GPILOADBITMAP",       os2_Gpi32LoadBitmap);
        pfnRegister32("PMGPI", 404, "GPIMOVE",             os2_Gpi32Move);
        pfnRegister32("PMGPI", 409, "GPIPAINTREGION",      os2_Gpi32PaintRegion);
        pfnRegister32("PMGPI", 412, "GPIPOINTARC",         os2_Gpi32PointArc);
        pfnRegister32("PMGPI", 502, "GPISETARCPARAMS",  os2_Gpi32SetArcParams);
        pfnRegister32("PMGPI", 510, "GPISETCHARBOX",    os2_Gpi32SetCharBox);
        pfnRegister32("PMGPI", 511, "GPIGETCHARDIRECTION", os2_Gpi32GetCharDirection);
        pfnRegister32("PMGPI", 513, "GPISETCHARSET",    os2_Gpi32SetCharSet);
        pfnRegister32("PMGPI", 517, "GPISETCOLOR",         os2_Gpi32SetColor);
        pfnRegister32("PMGPI", 528, "GPISETLINEEND",       os2_Gpi32SetLineEnd);
        pfnRegister32("PMGPI", 529, "GPISETLINEJOIN",      os2_Gpi32SetLineJoin);
        pfnRegister32("PMGPI", 530, "GPISETLINETYPE",      os2_Gpi32SetLineType);
        pfnRegister32("PMGPI", 531, "GPISETLINEWIDTH",     os2_Gpi32SetLineWidth);
        pfnRegister32("PMGPI", 532, "GPISETLINEWIDTHGEOM", os2_Gpi32SetLineWidthGeom);
        pfnRegister32("PMGPI", 587, "GPIQUERYREGIONRECTS", os2_Gpi32QueryRegionRects);
        pfnRegister32("PMGPI", 588, "GPISETATTRS",      os2_Gpi32SetAttrs);
        pfnRegister32("PMGPI", 611, "GPIDESTROYREGION",    os2_Gpi32DestroyRegion);

        printf("[PmGpi] Autonomous 32-bit PMGPI registration completed.\n");
        fflush(stdout);
    }
    return TRUE;
}
