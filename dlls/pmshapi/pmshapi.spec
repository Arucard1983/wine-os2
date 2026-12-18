# pmshapi.spec - OS/2 Presentation Manager Shell API Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
115 cdecl PrfQueryProfileString(long ptr ptr ptr ptr long) os2_PrfQueryProfileString
116 cdecl PrfWriteProfileString(long ptr ptr ptr) os2_PrfWriteProfileString
117 cdecl PrfQueryProfileData(long ptr ptr ptr ptr) os2_PrfQueryProfileData
118 cdecl PrfWriteProfileData(long ptr ptr ptr long) os2_PrfWriteProfileData
102 cdecl PrfCloseProfile(long) os2_PrfCloseProfile
114 cdecl PrfOpenProfile(long ptr) os2_PrfOpenProfile
119 cdecl PrfQueryProfileSize(long ptr ptr ptr) os2_PrfQueryProfileSize

# =========================================================================
# 16-BIT NATIVE OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10033 cdecl Prf16QueryProfileString(ptr) os2_Prf16QueryProfileString
10034 cdecl Prf16WriteProfileString(ptr) os2_Prf16WriteProfileString
10037 cdecl Prf16QueryProfileData(ptr) os2_Prf16QueryProfileData
10038 cdecl Prf16WriteProfileData(ptr) os2_Prf16WriteProfileData
10031 cdecl Prf16CloseProfile(ptr) os2_Prf16CloseProfile
10032 cdecl Prf16OpenProfile(ptr) os2_Prf16OpenProfile
10036 cdecl Prf16QueryProfileSize(ptr) os2_Prf16QueryProfileSize

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20115 cdecl Prf32QueryProfileString(ptr) os2_Prf32QueryProfileString
20116 cdecl Prf32WriteProfileString(ptr) os2_Prf32WriteProfileString
20117 cdecl Prf32QueryProfileData(ptr) os2_Prf32QueryProfileData
20118 cdecl Prf32WriteProfileData(ptr) os2_Prf32WriteProfileData
20102 cdecl Prf32CloseProfile(ptr) os2_Prf32CloseProfile
20114 cdecl Prf32OpenProfile(ptr) os2_Prf32OpenProfile
20119 cdecl Prf32QueryProfileSize(ptr) os2_Prf32QueryProfileSize
