# pmwp.spec - OS/2 Workplace Shell (WPS) Object Management Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
250 cdecl WinSetObjectData(long ptr) os2_WinSetObjectData
281 cdecl WinCreateObject(ptr ptr ptr ptr long) os2_WinCreateObject

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20250 cdecl Win32SetObjectData(ptr) os2_Win32SetObjectData
20281 cdecl Win32CreateObject(ptr) os2_Win32CreateObject
