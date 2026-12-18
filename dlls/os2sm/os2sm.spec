# os2sm.spec - OS/2 Session Manager & Window List Subsystem
# (c) Arucard 2026 - Wine-OS/2 Project

# Master 32-bit Native Cores
129 cdecl WinAddSwitchEntry(ptr) os2_WinAddSwitchEntry
130 cdecl WinRemoveSwitchEntry(long) os2_WinRemoveSwitchEntry
131 cdecl WinChangeSwitchEntry(long ptr) os2_WinChangeSwitchEntry
132 cdecl WinQuerySwitchHandle(long long) os2_WinQuerySwitchHandle
133 cdecl WinQuerySwitchEntry(long ptr) os2_WinQuerySwitchEntry

# NE 16-bit Thunks (Offset 10000)
10009 cdecl Win16AddSwitchEntry(ptr) os2_Win16AddSwitchEntry
10010 cdecl Win16RemoveSwitchEntry(ptr) os2_Win16RemoveSwitchEntry
10011 cdecl Win16ChangeSwitchEntry(ptr) os2_Win16ChangeSwitchEntry
10012 cdecl Win16QuerySwitchHandle(ptr) os2_Win16QuerySwitchHandle
10013 cdecl Win16QuerySwitchEntry(ptr) os2_Win16QuerySwitchEntry

# LX 32-bit Thunks (Offset 20000)
20129 cdecl Win32AddSwitchEntry(ptr) os2_Win32AddSwitchEntry
20130 cdecl Win32RemoveSwitchEntry(ptr) os2_Win32RemoveSwitchEntry
20131 cdecl Win32ChangeSwitchEntry(ptr) os2_Win32ChangeSwitchEntry
20132 cdecl Win32QuerySwitchHandle(ptr) os2_Win32QuerySwitchHandle
20133 cdecl Win32QuerySwitchEntry(ptr) os2_Win32QuerySwitchEntry
