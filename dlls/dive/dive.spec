# dive.spec - OS/2 Direct Interface Video Extensions (Direct3D9 Backend)
# Wine-OS/2 Project

# =========================================================================
# NATIVE CORE FUNCTIONS
# =========================================================================
1  cdecl DiveQueryCaps(ptr long) os2_DiveQueryCaps
2  cdecl DiveOpen(ptr long ptr) os2_DiveOpen
3  cdecl DiveClose(long) os2_DiveClose
4  cdecl DiveSetupBlitter(long ptr) os2_DiveSetupBlitter
5  cdecl DiveBlitImage(long long long) os2_DiveBlitImage
6  cdecl DiveAcquireFrameBuffer(long ptr) os2_DiveAcquireFrameBuffer
7  cdecl DiveSwitchBank(long long) os2_DiveSwitchBank
8  cdecl DiveDeacquireFrameBuffer(long) os2_DiveDeacquireFrameBuffer
9  cdecl DiveSetDestinationPalette(long long long ptr) os2_DiveSetDestinationPalette
10 cdecl DiveSetSourcePalette(long long long ptr) os2_DiveSetSourcePalette
11 cdecl DiveCalcFrameBufferAddress(long ptr ptr ptr) os2_DiveCalcFrameBufferAddress
12 cdecl DiveAllocImageBuffer(long ptr long long long long ptr) os2_DiveAllocImageBuffer
13 cdecl DiveFreeImageBuffer(long long) os2_DiveFreeImageBuffer
14 cdecl DiveBeginImageBufferAccess(long long ptr ptr ptr) os2_DiveBeginImageBufferAccess
15 cdecl DiveEndImageBufferAccess(long long) os2_DiveEndImageBufferAccess
16 cdecl DiveFullScreenInit(long long) os2_DiveFullScreenInit
17 cdecl DiveFullScreenTerm(long) os2_DiveFullScreenTerm
18 cdecl DiveSetTransparentBlitMode(long long long) os2_DiveSetTransparentBlitMode
19 cdecl DiveBlitImageLines(long long long long long) os2_DiveBlitImageLines

# =========================================================================
# 32-BIT LX SYSCALL THUNKS (Offset 20000)
# =========================================================================
20001 cdecl Dive32QueryCaps(ptr) os2_Dive32QueryCaps
20002 cdecl Dive32Open(ptr) os2_Dive32Open
20003 cdecl Dive32Close(ptr) os2_Dive32Close
20004 cdecl Dive32SetupBlitter(ptr) os2_Dive32SetupBlitter
20005 cdecl Dive32BlitImage(ptr) os2_Dive32BlitImage
20006 cdecl Dive32AcquireFrameBuffer(ptr) os2_Dive32AcquireFrameBuffer
20007 cdecl Dive32SwitchBank(ptr) os2_Dive32SwitchBank
20008 cdecl Dive32DeacquireFrameBuffer(ptr) os2_Dive32DeacquireFrameBuffer
20009 cdecl Dive32SetDestinationPalette(ptr) os2_Dive32SetDestinationPalette
20010 cdecl Dive32SetSourcePalette(ptr) os2_Dive32SetSourcePalette
20011 cdecl Dive32CalcFrameBufferAddress(ptr) os2_Dive32CalcFrameBufferAddress
20012 cdecl Dive32AllocImageBuffer(ptr) os2_Dive32AllocImageBuffer
20013 cdecl Dive32FreeImageBuffer(ptr) os2_Dive32FreeImageBuffer
20014 cdecl Dive32BeginImageBufferAccess(ptr) os2_Dive32BeginImageBufferAccess
20015 cdecl Dive32EndImageBufferAccess(ptr) os2_Dive32EndImageBufferAccess
20016 cdecl Dive32FullScreenInit(ptr) os2_Dive32FullScreenInit
20017 cdecl Dive32FullScreenTerm(ptr) os2_Dive32FullScreenTerm
20018 cdecl Dive32SetTransparentBlitMode(ptr) os2_Dive32SetTransparentBlitMode
20019 cdecl Dive32BlitImageLines(ptr) os2_Dive32BlitImageLines
