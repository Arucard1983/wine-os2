# doscalls.spec - OS/2 Core Subsystem Ordinal Mapping using NTDLL Backends
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
49  cdecl DosGetMachineMode(ptr) os2_DosGetMachineMode
75  cdecl DosQueryFileMode(ptr ptr long) os2_DosQueryFileMode
84  cdecl DosSetFileMode(ptr long long) os2_DosSetFileMode
89  cdecl DosSetVec(long ptr ptr) os2_DosSetVec
92  cdecl DosGetVersion(ptr) os2_DosGetVersion
111 cdecl DosKillThread(long) os2_DosKillThread
218 cdecl DosSetFileInfo(long long ptr long) os2_DosSetFileInfo
224 cdecl DosQueryHType(long ptr ptr) os2_DosQueryHType
228 cdecl DosSearchPath(long ptr ptr ptr long) os2_DosSearchPath
229 cdecl DosSleep(long) os2_DosSleep
234 cdecl DosExit(long long) os2_DosExit
237 cdecl DosResumeThread(long) os2_DosResumeThread
238 cdecl DosSuspendThread(long) os2_DosSuspendThread
256 cdecl DosSetFilePtr(long long long ptr) os2_DosSetFilePtr
257 cdecl DosClose(long) os2_DosClose
259 cdecl DosDelete(ptr long) os2_DosDelete
264 cdecl DosFindFirst(ptr ptr long ptr long ptr long) os2_DosFindFirst
265 cdecl DosFindNext(long ptr long ptr) os2_DosFindNext
272 cdecl DosSetFileSize(long long) os2_DosSetFileSize
273 cdecl DosOpen(ptr ptr ptr long long long long ptr) os2_DosOpen
279 cdecl DosQueryFileInfo(long long ptr long) os2_DosQueryFileInfo
281 cdecl DosRead(long ptr long ptr) os2_DosRead
282 cdecl DosWrite(long ptr long ptr) os2_DosWrite
283 cdecl DosExecPgm(ptr long long ptr ptr ptr ptr) os2_DosExecPgm
299 cdecl DosAllocMem(ptr long long) os2_DosAllocMem
304 cdecl DosFreeMem(ptr) os2_DosFreeMem
311 cdecl DosCreateThread(ptr ptr long long long) os2_DosCreateThread
312 cdecl DosGetInfoBlocks(ptr ptr) os2_DosGetInfoBlocks
348 cdecl DosQuerySysInfo(long long ptr long) os2_DosQuerySysInfo

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10005 cdecl Dos16Exit(ptr) os2_Dos16Exit
10025 cdecl Dos16SuspendThread(ptr) os2_Dos16SuspendThread
10026 cdecl Dos16ResumeThread(ptr) os2_Dos16ResumeThread
10032 cdecl Dos16Sleep(ptr) os2_Dos16Sleep
10034 cdecl Dos16Allocseg(ptr) os2_Dos16Allocseg
10038 cdecl Dos16ReAllocseg(ptr) os2_Dos16ReAllocseg
10049 cdecl Dos16GetMachineMode(ptr) os2_Dos16GetMachineMode
10058 cdecl Dos16ChgFilePtr(ptr) os2_Dos16ChgFilePtr
10059 cdecl Dos16Close(ptr) os2_Dos16Close
10060 cdecl Dos16Delete(ptr) os2_Dos16Delete
10064 cdecl Dos16FindFirst(ptr) os2_Dos16FindFirst
10065 cdecl Dos16FindNext(ptr) os2_Dos16FindNext
10068 cdecl Dos16NewSize(ptr) os2_Dos16NewSize
10070 cdecl Dos16Open(ptr) os2_Dos16Open
10074 cdecl Dos16QFHandState(ptr) os2_Dos16QFHandState
10075 cdecl Dos16QFileMode(ptr) os2_Dos16QFileMode
10077 cdecl Dos16QHandType(ptr) os2_Dos16QHandType
10083 cdecl Dos16SetFileInfo(ptr) os2_Dos16SetFileInfo
10084 cdecl Dos16SetFileMode(ptr) os2_Dos16SetFileMode
10089 cdecl Dos16SetVec(ptr) os2_Dos16SetVec
10092 cdecl Dos16GetVersion(ptr) os2_Dos16GetVersion
10137 cdecl Dos16Read(ptr) os2_Dos16Read
10138 cdecl Dos16Write(ptr) os2_Dos16Write
10144 cdecl Dos16ExecPgm(ptr) os2_Dos16ExecPgm
10145 cdecl Dos16CreateThread(ptr) os2_Dos16CreateThread
10151 cdecl Dos16SearchPath(ptr) os2_Dos16SearchPath

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20049 cdecl Dos32GetMachineMode(ptr) os2_Dos32GetMachineMode
20075 cdecl Dos32QueryFileMode(ptr) os2_Dos32QueryFileMode
20084 cdecl Dos32SetFileMode(ptr) os2_Dos32SetFileMode
20089 cdecl Dos32SetVec(ptr) os2_Dos32SetVec
20092 cdecl Dos32GetVersion(ptr) os2_Dos32GetVersion
20111 cdecl Dos32KillThread(ptr) os2_Dos32KillThread
20218 cdecl Dos32SetFileInfo(ptr) os2_Dos32SetFileInfo
20224 cdecl Dos32QueryHType(ptr) os2_Dos32QueryHType
20228 cdecl Dos32SearchPath(ptr) os2_Dos32SearchPath
20229 cdecl Dos32Sleep(ptr) os2_Dos32Sleep
20234 cdecl Dos32Exit(ptr) os2_Dos32Exit
20237 cdecl Dos32ResumeThread(ptr) os2_Dos32ResumeThread
20238 cdecl Dos32SuspendThread(ptr) os2_Dos32SuspendThread
20256 cdecl Dos32SetFilePtr(ptr) os2_Dos32SetFilePtr
20257 cdecl Dos32Close(ptr) os2_Dos32Close
20259 cdecl Dos32Delete(ptr) os2_Dos32Delete
20264 cdecl Dos32FindFirst(ptr) os2_Dos32FindFirst
20265 cdecl Dos32FindNext(ptr) os2_Dos32FindNext
20272 cdecl Dos32SetFileSize(ptr) os2_Dos32SetFileSize
20273 cdecl Dos32Open(ptr) os2_Dos32Open
20279 cdecl Dos32QueryFileInfo(ptr) os2_Dos32QueryFileInfo
20281 cdecl Dos32Read(ptr) os2_Dos32Read
20282 cdecl Dos32Write(ptr) os2_Dos32Write
20283 cdecl Dos32ExecPgm(ptr) os2_Dos32ExecPgm
20299 cdecl Dos32AllocMem(ptr) os2_Dos32AllocMem
20304 cdecl Dos32FreeMem(ptr) os2_Dos32FreeMem
20311 cdecl Dos32CreateThread(ptr) os2_Dos32CreateThread
20312 cdecl Dos32GetInfoBlocks(ptr) os2_Dos32GetInfoBlocks
20348 cdecl Dos32QuerySysInfo(ptr) os2_Dos32QuerySysInfo

