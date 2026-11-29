# sesmgr.spec - OS/2 Session Manager Subsystem Ordinal Mapping Descriptor
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORES (Official OS/2 SESMGR Ordinals)
# =========================================================================
14    cdecl DosSelectSession(long) os2_DosSelectSession
15    cdecl DosStopSession(long long) os2_DosStopSession
17    cdecl DosStartSession(ptr ptr ptr) os2_DosStartSession

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10014 cdecl Dos16SelectSession(ptr) os2_Dos16SelectSession
10015 cdecl Dos16StopSession(ptr) os2_Dos16StopSession
10017 cdecl Dos16StartSession(ptr) os2_Dos16StartSession

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20014 cdecl Dos32SelectSession(ptr) os2_Dos32SelectSession
20015 cdecl Dos32StopSession(ptr) os2_Dos32StopSession
20017 cdecl Dos32StartSession(ptr) os2_Dos32StartSession
