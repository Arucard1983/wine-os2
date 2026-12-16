# pmshapi.spec - OS/2 Presentation Manager Shell API Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
115 cdecl PrfQueryProfileString(long ptr ptr ptr ptr long) os2_PrfQueryProfileString
116 cdecl PrfWriteProfileString(long ptr ptr ptr) os2_PrfWriteProfileString
117 cdecl PrfQueryProfileData(long ptr ptr ptr ptr) os2_PrfQueryProfileData
118 cdecl PrfWriteProfileData(long ptr ptr ptr long) os2_PrfWriteProfileData


# =========================================================================
# 16-BIT NATIVE OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
20033 cdecl Prf16QueryProfileString(ptr) os2_Prf16QueryProfileString
20034 cdecl Prf16WriteProfileString(ptr) os2_Prf16WriteProfileString
20037 cdecl Prf16QueryProfileData(ptr) os2_Prf16QueryProfileData
20038 cdecl Prf16WriteProfileData(ptr) os2_Prf16WriteProfileData

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20115 cdecl Prf32QueryProfileString(ptr) os2_Prf32QueryProfileString
20116 cdecl Prf32WriteProfileString(ptr) os2_Prf32WriteProfileString
20117 cdecl Prf32QueryProfileData(ptr) os2_Prf32QueryProfileData
20118 cdecl Prf32WriteProfileData(ptr) os2_Prf32WriteProfileData

