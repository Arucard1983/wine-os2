# viocalls.spec - OS/2 Video Subsystem Ordinal Mapping Descriptor

# Master OS/2 Native Cores (Official OS/2 Ordinals)
19    cdecl VioWrtTTY(ptr long long) os2_VioWrtTTY
21    cdecl VioGetMode(ptr long) os2_VioGetMode
64    cdecl VioQueryFonts(ptr ptr long ptr str long long) os2_VioQueryFonts

# 16-bit Legacy OS/2 Thunks (NE - Offset 10000)
10019 cdecl Vio16WrtTTY(ptr) os2_Vio16WrtTTY
10021 cdecl Vio16GetMode(ptr) os2_Vio16GetMode
10064 cdecl Vio16QueryFonts(ptr) os2_Vio16QueryFonts

# 32-bit Native OS/2 Thunks (LX - Offset 20000)
20019 cdecl Vio32WrtTTY(ptr) os2_Vio32WrtTTY
20021 cdecl Vio32GetMode(ptr) os2_Vio32GetMode
20064 cdecl Vio32QueryFonts(ptr) os2_Vio32QueryFonts

