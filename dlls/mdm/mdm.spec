# mdm.spec - OS/2 Media Device Manager (DART over WinMM waveOut)

1     cdecl mciSendCommand(long long long ptr long) os2_mciSendCommand

# 32-bits thunks
20001 cdecl mci32SendCommand(ptr) os2_mci32SendCommand
