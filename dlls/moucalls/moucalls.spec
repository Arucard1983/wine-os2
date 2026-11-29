# moucalls.spec - OS/2 Mouse Subsystem Ordinal Mapping Descriptor

# Master OS/2 Native Cores (Official OS/2 Ordinals)
8     cdecl MouGetNumButtons(ptr long) os2_MouGetNumButtons
19    cdecl MouGetPtrPos(ptr long) os2_MouGetPtrPos

# 16-bit Legacy OS/2 Thunks (NE - Offset 10000)
10008 cdecl Mou16GetNumButtons(ptr) os2_Mou16GetNumButtons
10019 cdecl Mou16GetPtrPos(ptr) os2_Mou16GetPtrPos

# 32-bit Native OS/2 Thunks (LX - Offset 20000)
20008 cdecl Mou32GetNumButtons(ptr) os2_Mou32GetNumButtons
20019 cdecl Mou32GetPtrPos(ptr) os2_Mou32GetPtrPos
