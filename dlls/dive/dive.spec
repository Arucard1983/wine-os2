# dive.spec - OS/2 Direct Interface Video Extensions (Direct3D9 Backend)
# Wine-OS/2 Project

# =========================================================================
# NATIVE CORE FUNCTIONS
# =========================================================================
1  cdecl DiveQueryCaps(ptr long) os2_DiveQueryCaps
2  cdecl DiveOpen(ptr long ptr) os2_DiveOpen
3  cdecl DiveClose(long) os2_DiveClose
4  cdecl DiveBeginImageBufferAccess(long long ptr ptr ptr) os2_DiveBeginImageBufferAccess
5  cdecl DiveEndImageBufferAccess(long long) os2_DiveEndImageBufferAccess
6  cdecl DiveBlitImage(long long long) os2_DiveBlitImage
7  cdecl DiveAllocImageBuffer(long ptr long long long long ptr) os2_DiveAllocImageBuffer
8  cdecl DiveFreeImageBuffer(long long) os2_DiveFreeImageBuffer
9  cdecl DiveSetDestinationPalette(long long long ptr) os2_DiveSetDestinationPalette
10 cdecl DiveSetSourcePalette(long long long ptr) os2_DiveSetSourcePalette
11 cdecl DiveSetTransparentBlitMode(long long long) os2_DiveSetTransparentBlitMode
12 cdecl DiveSetupBlitter(long ptr) os2_DiveSetupBlitter
13 cdecl DiveCalcFrameRate(long ptr) os2_DiveCalcFrameRate
14 cdecl DiveAcquireFrameBuffer(long ptr) os2_DiveAcquireFrameBuffer
15 cdecl DiveDeacquireFrameBuffer(long) os2_DiveDeacquireFrameBuffer
16 cdecl DiveSwitchBank(long long) os2_DiveSwitchBank
17 cdecl DiveGetScanline(long ptr) os2_DiveGetScanline

# =========================================================================
# 32-BIT LX SYSCALL THUNKS (Offset 20000)
# =========================================================================
20001 cdecl Dive32QueryCaps(ptr) os2_Dive32QueryCaps
20002 cdecl Dive32Open(ptr) os2_Dive32Open
20003 cdecl Dive32Close(ptr) os2_Dive32Close
20004 cdecl Dive32BeginImageBufferAccess(ptr) os2_Dive32BeginImageBufferAccess
20005 cdecl Dive32EndImageBufferAccess(ptr) os2_Dive32EndImageBufferAccess
20006 cdecl Dive32BlitImage(ptr) os2_Dive32BlitImage
20007 cdecl Dive32AllocImageBuffer(ptr) os2_Dive32AllocImageBuffer
20008 cdecl Dive32FreeImageBuffer(ptr) os2_Dive32FreeImageBuffer
20009 cdecl Dive32SetDestinationPalette(ptr) os2_Dive32SetDestinationPalette
20010 cdecl Dive32SetSourcePalette(ptr) os2_Dive32SetSourcePalette
20011 cdecl Dive32SetTransparentBlitMode(ptr) os2_Dive32SetTransparentBlitMode
20012 cdecl Dive32SetupBlitter(ptr) os2_Dive32SetupBlitter
20013 cdecl Dive32CalcFrameRate(ptr) os2_Dive32CalcFrameRate
