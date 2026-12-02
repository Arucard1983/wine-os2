# sesmgr.spec - OS/2 Session Manager Subsystem Ordinal Mapping Descriptor
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORES (Official OS/2 SESMGR Ordinals)
# =========================================================================
37    cdecl DosStartSession(ptr ptr ptr) os2_DosStartSession
38    cdecl DosSelectSession(long) os2_DosSelectSession
40    cdecl DosStopSession(long long) os2_DosStopSession

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10008 cdecl Dos16StopSession(ptr) os2_Dos16StopSession
10014 cdecl Dos16SetSession(ptr) os2_Dos16SetSession
10017 cdecl Dos16StartSession(ptr) os2_Dos16StartSession

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20037 cdecl Dos32StartSession(ptr) os2_Dos32StartSession
20038 cdecl Dos32SelectSession(ptr) os2_Dos32SelectSession
20040 cdecl Dos32StopSession(ptr) os2_Dos32StopSession

