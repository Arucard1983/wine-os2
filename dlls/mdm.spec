# mdm.spec - OS/2 Media Device Manager (DART over WinMM waveOut)

1     cdecl mciSendCommand(long long long ptr long) os2_mciSendCommand
2     cdecl mciSendString(str ptr long long long) os2_mciSendString
3     cdecl mciGetErrorString(long ptr long) os2_mciGetErrorString

# 32-bits thunks
20001 cdecl mci32SendCommand(ptr) os2_mci32SendCommand
20002 cdecl mci32SendString(ptr) os2_mci32SendString
20003 cdecl mci32GetErrorString(ptr) os2_mci32GetErrorString
