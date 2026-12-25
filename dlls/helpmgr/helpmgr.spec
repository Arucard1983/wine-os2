# helpmgr.spec - OS/2 Information Presentation Facility (Help Manager) Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
51 cdecl WinCreateHelpInstance(long ptr) os2_WinCreateHelpInstance
52 cdecl WinDestroyHelpInstance(long) os2_WinDestroyHelpInstance
53 cdecl WinQueryHelpInstance(long) os2_WinQueryHelpInstance
54 cdecl WinAssociateHelpInstance(long long) os2_WinAssociateHelpInstance

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20051 cdecl Win32CreateHelpInstance(ptr) os2_Win32CreateHelpInstance
20052 cdecl Win32DestroyHelpInstance(ptr) os2_Win32DestroyHelpInstance
20053 cdecl Win32QueryHelpInstance(ptr) os2_Win32QueryHelpInstance
20054 cdecl Win32AssociateHelpInstance(ptr) os2_Win32AssociateHelpInstance

@ cdecl helpmgr_launch_viewer(long) helpmgr_launch_viewer
