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
219 cdecl DosSetPathInfo(ptr long ptr long long) os2_DosSetPathInfo
220 cdecl DosSetDefaultDisk(long) os2_DosSetDefaultDisk
223 cdecl DosQueryPathInfo(ptr long ptr long) os2_DosQueryPathInfo
224 cdecl DosQueryHType(long ptr ptr) os2_DosQueryHType
225 cdecl DosQueryVerify(ptr) os2_DosQueryVerify
226 cdecl DosDeleteDir(ptr) os2_DosDeleteDir
227 cdecl DosScanEnv(ptr ptr ptr) os2_DosScanEnv
228 cdecl DosSearchPath(long ptr ptr ptr long) os2_DosSearchPath
229 cdecl DosSleep(long) os2_DosSleep
230 cdecl DosGetDateTime(ptr) os2_DosGetDateTime
231 cdecl DosDevConfig(ptr long) os2_DosDevConfig
234 cdecl DosExit(long long) os2_DosExit
236 cdecl DosSetPriority(long long long long) os2_DosSetPriority
237 cdecl DosResumeThread(long) os2_DosResumeThread
238 cdecl DosSuspendThread(long) os2_DosSuspendThread
254 cdecl DosResetBuffer(long) os2_DosResetBuffer
255 cdecl DosSetCurrentDir(ptr) os2_DosSetCurrentDir
256 cdecl DosSetFilePtr(long long long ptr) os2_DosSetFilePtr
257 cdecl DosClose(long) os2_DosClose
258 cdecl DosCopy(ptr ptr long) os2_DosCopy
259 cdecl DosDelete(ptr long) os2_DosDelete
263 cdecl DosFindClose(long) os2_DosFindClose
264 cdecl DosFindFirst(ptr ptr long ptr long ptr long) os2_DosFindFirst
265 cdecl DosFindNext(long ptr long ptr) os2_DosFindNext
270 cdecl DosCreateDir(ptr ptr) os2_DosCreateDir
271 cdecl DosMove(ptr ptr) os2_DosMove
272 cdecl DosSetFileSize(long long) os2_DosSetFileSize
273 cdecl DosOpen(ptr ptr ptr long long long long ptr) os2_DosOpen
274 cdecl DosQueryCurrentDir(long ptr ptr) os2_DosQueryCurrentDir
275 cdecl DosQueryCurrentDisk(ptr ptr) os2_DosQueryCurrentDisk
278 cdecl DosQueryFSInfo(long long ptr long) os2_DosQueryFSInfo
279 cdecl DosQueryFileInfo(long long ptr long) os2_DosQueryFileInfo
281 cdecl DosRead(long ptr long ptr) os2_DosRead
282 cdecl DosWrite(long ptr long ptr) os2_DosWrite
283 cdecl DosExecPgm(ptr long long ptr ptr ptr ptr) os2_DosExecPgm
284 cdecl DosDevIOCtl(long long long ptr long ptr ptr long ptr) os2_DosDevIOCtl
286 cdecl DosBeep(long long) os2_DosBeep
291 cdecl DosQueryCp(long ptr ptr ptr) os2_DosQueryCp
296 cdecl DosExitList(long ptr) os2_DosExitList
299 cdecl DosAllocMem(ptr long long) os2_DosAllocMem
300 cdecl DosAllocSharedMem(ptr ptr long long) os2_DosAllocSharedMem
301 cdecl DosGetNamedSharedMem(ptr ptr long) os2_DosGetNamedSharedMem
302 cdecl DosGetSharedMem(ptr long) os2_DosGetSharedMem
303 cdecl DosGiveSharedMem(ptr long long) os2_DosGiveSharedMem
304 cdecl DosFreeMem(ptr) os2_DosFreeMem
305 cdecl DosSetMem(ptr long long) os2_DosSetMem
311 cdecl DosCreateThread(ptr ptr long long long) os2_DosCreateThread
312 cdecl DosGetInfoBlocks(ptr ptr) os2_DosGetInfoBlocks
318 cdecl DosLoadModule(ptr long ptr ptr) os2_DosLoadModule
319 cdecl DosQueryModuleHandle(ptr ptr) os2_DosQueryModuleHandle
320 cdecl DosQueryModuleName(long long ptr) os2_DosQueryModuleName
321 cdecl DosQueryProcAddr(long long ptr ptr) os2_DosQueryProcAddr
322 cdecl DosFreeModule(long) os2_DosFreeModule
323 cdecl DosQueryAppType(ptr ptr) os2_DosQueryAppType
324 cdecl DosCreateEventSem(ptr ptr long long) os2_DosCreateEventSem
325 cdecl DosOpenEventSem(ptr ptr) os2_DosOpenEventSem
326 cdecl DosCloseEventSem(long) os2_DosCloseEventSem
327 cdecl DosResetEventSem(long ptr) os2_DosResetEventSem
328 cdecl DosPostEventSem(long) os2_DosPostEventSem
329 cdecl DosWaitEventSem(long long) os2_DosWaitEventSem
330 cdecl DosQueryEventSem(long ptr) os2_DosQueryEventSem
331 cdecl DosCreateMutexSem(ptr ptr long long) os2_DosCreateMutexSem
332 cdecl DosOpenMutexSem(ptr ptr) os2_DosOpenMutexSem
333 cdecl DosCloseMutexSem(long) os2_DosCloseMutexSem
334 cdecl DosRequestMutexSem(long long) os2_DosRequestMutexSem
335 cdecl DosReleaseMutexSem(long) os2_DosReleaseMutexSem
336 cdecl DosQueryMutexSem(long ptr ptr ptr) os2_DosQueryMutexSem
337 cdecl DosCreateMuxWaitSem(ptr ptr long ptr long) os2_DosCreateMuxWaitSem
338 cdecl DosOpenMuxWaitSem(ptr ptr long ptr long) os2_DosOpenMuxWaitSem
339 cdecl DosCloseMuxWaitSem(long) os2_DosCloseMuxWaitSem
340 cdecl DosWaitMuxWaitSem(long long ptr) os2_DosWaitMuxWaitSem
341 cdecl DosAddMuxWaitSem(long ptr) os2_DosAddMuxWaitSem
342 cdecl DosDeleteMuxWaitSem(long long) os2_DosDeleteMuxWaitSem
343 cdecl DosQueryMuxWaitSem(long ptr ptr ptr) os2_DosQueryMuxWaitSem
348 cdecl DosQuerySysInfo(long long ptr long) os2_DosQuerySysInfo
354 cdecl DosSetExceptionHandler(ptr) os2_DosSetExceptionHandler
355 cdecl DosUnsetExceptionHandler(ptr) os2_DosUnsetExceptionHandler
356 cdecl DosRaiseException(ptr) os2_DosRaiseException
357 cdecl DosUnwindException(ptr ptr ptr) os2_DosUnwindException
378 cdecl DosSetSignalExceptionFocus(long ptr) os2_DosSetSignalExceptionFocus
382 cdecl DosError(long) os2_DosError
395 cdecl DosQueryCtryInfo(long ptr ptr ptr) os2_DosQueryCtryInfo
418 cdecl DosQueryModFromEIP(ptr ptr long ptr ptr long) os2_DosQueryModFromEIP
425 cdecl DosFlatToSel(long) os2_DosFlatToSel
426 cdecl DosSelToFlat(long) os2_DosSelToFlat
669 cdecl DosStartSession(ptr ptr ptr) os2_DosStartSession
670 cdecl DosSelectSession(long) os2_DosSelectSession
671 cdecl DosSetSession(long ptr) os2_DosSetSession
672 cdecl DosStopSession(long long) os2_DosStopSession

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10005 cdecl Dos16Exit(ptr) os2_Dos16Exit
10014 cdecl Dos16SetSigHandler(ptr) os2_Dos16SetSigHandler
10020 cdecl Dos16SemSetWait(ptr) os2_Dos16SemSetWait
10026 cdecl Dos16ResumeThread(ptr) os2_Dos16ResumeThread
10027 cdecl Dos16SuspendThread(ptr) os2_Dos16SuspendThread
10032 cdecl Dos16Sleep(ptr) os2_Dos16Sleep
10033 cdecl Dos16GetDateTime(ptr) os2_Dos16GetDateTime
10034 cdecl Dos16Allocseg(ptr) os2_Dos16Allocseg
10038 cdecl Dos16ReAllocseg(ptr) os2_Dos16ReAllocseg
10039 cdecl Dos16FreeSeg(ptr) os2_Dos16FreeSeg
10041 cdecl Dos16GetHugeShift(ptr) os2_Dos16GetHugeShift
10049 cdecl Dos16GetMachineMode(ptr) os2_Dos16GetMachineMode
10050 cdecl Dos16Beep(ptr) os2_Dos16Beep
10052 cdecl Dos16DevConfig(ptr) os2_Dos16DevConfig
10056 cdecl Dos16BufReset(ptr) os2_Dos16BufReset
10057 cdecl Dos16ChDir(ptr) os2_Dos16ChDir
10058 cdecl Dos16ChgFilePtr(ptr) os2_Dos16ChgFilePtr
10059 cdecl Dos16Close(ptr) os2_Dos16Close
10060 cdecl Dos16Delete(ptr) os2_Dos16Delete
10063 cdecl Dos16FindClose(ptr) os2_Dos16FindClose
10064 cdecl Dos16FindFirst(ptr) os2_Dos16FindFirst
10065 cdecl Dos16FindNext(ptr) os2_Dos16FindNext
10066 cdecl Dos16MkDir(ptr) os2_Dos16MkDir
10067 cdecl Dos16Move(ptr) os2_Dos16Move
10068 cdecl Dos16NewSize(ptr) os2_Dos16NewSize
10070 cdecl Dos16Open(ptr) os2_Dos16Open
10071 cdecl Dos16QCurDir(ptr) os2_Dos16QCurDir
10072 cdecl Dos16QCurDisk(ptr) os2_Dos16QCurDisk
10074 cdecl Dos16QFHandState(ptr) os2_Dos16QFHandState
10075 cdecl Dos16QFileMode(ptr) os2_Dos16QFileMode
10076 cdecl Dos16QFSInfo(ptr) os2_Dos16QFSInfo
10077 cdecl Dos16QHandType(ptr) os2_Dos16QHandType
10080 cdecl Dos16RmDir(ptr) os2_Dos16RmDir
10081 cdecl Dos16SelectDisk(ptr) os2_Dos16SelectDisk
10083 cdecl Dos16SetFileInfo(ptr) os2_Dos16SetFileInfo
10084 cdecl Dos16SetFileMode(ptr) os2_Dos16SetFileMode
10089 cdecl Dos16SetVec(ptr) os2_Dos16SetVec
10091 cdecl Dos16GetEnv(ptr) os2_Dos16GetEnv
10092 cdecl Dos16GetVersion(ptr) os2_Dos16GetVersion
10094 cdecl Dos16GetPID(ptr) os2_Dos16GetPID
10096 cdecl Dos16SelectDisk2(ptr) os2_Dos16SelectDisk
10127 cdecl Dos16MemAvail(ptr) os2_Dos16MemAvail
10130 cdecl Dos16GetCp(ptr) os2_Dos16GetCp
10137 cdecl Dos16Read(ptr) os2_Dos16Read
10138 cdecl Dos16Write(ptr) os2_Dos16Write
10140 cdecl Dos16SemRequest(ptr) os2_Dos16SemRequest
10141 cdecl Dos16SemClear(ptr) os2_Dos16SemClear
10142 cdecl Dos16SemWait(ptr) os2_Dos16SemWait
10143 cdecl Dos16SemSet(ptr) os2_Dos16SemSet
10144 cdecl Dos16ExecPgm(ptr) os2_Dos16ExecPgm
10145 cdecl Dos16CreateThread(ptr) os2_Dos16CreateThread
10151 cdecl Dos16SearchPath(ptr) os2_Dos16SearchPath
10152 cdecl Dos16ScanEnv(ptr) os2_Dos16ScanEnv
10423 cdecl Dos16FlatToSel(ptr) os2_Dos16FlatToSel
10424 cdecl Dos16SelToFlat(ptr) os2_Dos16SelToFlat
10693 cdecl Dos16StopSession(ptr) os2_Dos16StopSession
10694 cdecl Dos16SelectSession(ptr) os2_Dos16SelectSession
10699 cdecl Dos16SetSession(ptr) os2_Dos16SetSession
10702 cdecl Dos16StartSession(ptr) os2_Dos16StartSession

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
20219 cdecl Dos32SetPathInfo(ptr) os2_Dos32SetPathInfo
20220 cdecl Dos32SetDefaultDisk(ptr) os2_Dos32SetDefaultDisk
20223 cdecl Dos32QueryPathInfo(ptr) os2_Dos32QueryPathInfo
20224 cdecl Dos32QueryHType(ptr) os2_Dos32QueryHType
20225 cdecl Dos32QueryVerify(ptr) os2_Dos32QueryVerify
20226 cdecl Dos32DeleteDir(ptr) os2_Dos32DeleteDir
20227 cdecl Dos32ScanEnv(ptr) os2_Dos32ScanEnv
20228 cdecl Dos32SearchPath(ptr) os2_Dos32SearchPath
20229 cdecl Dos32Sleep(ptr) os2_Dos32Sleep
20230 cdecl Dos32GetDateTime(ptr) os2_Dos32GetDateTime
20231 cdecl Dos32DevConfig(ptr) os2_Dos32DevConfig
20234 cdecl Dos32Exit(ptr) os2_Dos32Exit
20236 cdecl Dos32SetPriority(ptr) os2_Dos32SetPriority
20237 cdecl Dos32ResumeThread(ptr) os2_Dos32ResumeThread
20238 cdecl Dos32SuspendThread(ptr) os2_Dos32SuspendThread
20254 cdecl Dos32ResetBuffer(ptr) os2_Dos32ResetBuffer
20255 cdecl Dos32SetCurrentDir(ptr) os2_Dos32SetCurrentDir
20256 cdecl Dos32SetFilePtr(ptr) os2_Dos32SetFilePtr
20257 cdecl Dos32Close(ptr) os2_Dos32Close
20258 cdecl Dos32Copy(ptr) os2_Dos32Copy
20259 cdecl Dos32Delete(ptr) os2_Dos32Delete
20263 cdecl Dos32FindClose(ptr) os2_Dos32FindClose
20264 cdecl Dos32FindFirst(ptr) os2_Dos32FindFirst
20265 cdecl Dos32FindNext(ptr) os2_Dos32FindNext
20270 cdecl Dos32CreateDir(ptr) os2_Dos32CreateDir
20271 cdecl Dos32Move(ptr) os2_Dos32Move
20272 cdecl Dos32SetFileSize(ptr) os2_Dos32SetFileSize
20273 cdecl Dos32Open(ptr) os2_Dos32Open
20274 cdecl Dos32QueryCurrentDir(ptr) os2_Dos32QueryCurrentDir
20275 cdecl Dos32QueryCurrentDisk(ptr) os2_Dos32QueryCurrentDisk
20278 cdecl Dos32QueryFSInfo(ptr) os2_Dos32QueryFSInfo
20279 cdecl Dos32QueryFileInfo(ptr) os2_Dos32QueryFileInfo
20281 cdecl Dos32Read(ptr) os2_Dos32Read
20282 cdecl Dos32Write(ptr) os2_Dos32Write
20283 cdecl Dos32ExecPgm(ptr) os2_Dos32ExecPgm
20284 cdecl Dos32DevIOCtl(ptr) os2_Dos32DevIOCtl
20286 cdecl Dos32Beep(ptr) os2_Dos32Beep
20291 cdecl Dos32QueryCp(ptr) os2_Dos32QueryCp
20296 cdecl Dos32ExitList(ptr) os2_Dos32ExitList
20299 cdecl Dos32AllocMem(ptr) os2_Dos32AllocMem
20300 cdecl Dos32AllocSharedMem(ptr) os2_Dos32AllocSharedMem
20301 cdecl Dos32GetNamedSharedMem(ptr) os2_Dos32GetNamedSharedMem
20302 cdecl Dos32GetSharedMem(ptr) os2_Dos32GetSharedMem
20303 cdecl Dos32GiveSharedMem(ptr) os2_Dos32GiveSharedMem
20304 cdecl Dos32FreeMem(ptr) os2_Dos32FreeMem
20305 cdecl Dos32SetMem(ptr) os2_Dos32SetMem
20311 cdecl Dos32CreateThread(ptr) os2_Dos32CreateThread
20312 cdecl Dos32GetInfoBlocks(ptr) os2_Dos32GetInfoBlocks
20318 cdecl Dos32LoadModule(ptr) os2_Dos32LoadModule
20319 cdecl Dos32QueryModuleHandle(ptr) os2_Dos32QueryModuleHandle
20320 cdecl Dos32QueryModuleName(ptr) os2_Dos32QueryModuleName
20321 cdecl Dos32QueryProcAddr(ptr) os2_Dos32QueryProcAddr
20322 cdecl Dos32FreeModule(ptr) os2_Dos32FreeModule
20323 cdecl Dos32QueryAppType(ptr) os2_Dos32QueryAppType
20324 cdecl Dos32CreateEventSem(ptr) os2_Dos32CreateEventSem
20325 cdecl Dos32OpenEventSem(ptr) os2_Dos32OpenEventSem
20326 cdecl Dos32CloseEventSem(ptr) os2_Dos32CloseEventSem
20327 cdecl Dos32ResetEventSem(ptr) os2_Dos32ResetEventSem
20328 cdecl Dos32PostEventSem(ptr) os2_Dos32PostEventSem
20329 cdecl Dos32WaitEventSem(ptr) os2_Dos32WaitEventSem
20330 cdecl Dos32QueryEventSem(ptr) os2_Dos32QueryEventSem
20331 cdecl Dos32CreateMutexSem(ptr) os2_Dos32CreateMutexSem
20332 cdecl Dos32OpenMutexSem(ptr) os2_Dos32OpenMutexSem
20333 cdecl Dos32CloseMutexSem(ptr) os2_Dos32CloseMutexSem
20334 cdecl Dos32RequestMutexSem(ptr) os2_Dos32RequestMutexSem
20335 cdecl Dos32ReleaseMutexSem(ptr) os2_Dos32ReleaseMutexSem
20336 cdecl Dos32QueryMutexSem(ptr) os2_Dos32QueryMutexSem
20337 cdecl Dos32CreateMuxWaitSem(ptr) os2_Dos32CreateMuxWaitSem
20338 cdecl Dos32OpenMuxWaitSem(ptr) os2_Dos32OpenMuxWaitSem
20339 cdecl Dos32CloseMuxWaitSem(ptr) os2_Dos32CloseMuxWaitSem
20340 cdecl Dos32WaitMuxWaitSem(ptr) os2_Dos32WaitMuxWaitSem
20341 cdecl Dos32AddMuxWaitSem(ptr) os2_Dos32AddMuxWaitSem
20342 cdecl Dos32DeleteMuxWaitSem(ptr) os2_Dos32DeleteMuxWaitSem
20343 cdecl Dos32QueryMuxWaitSem(ptr) os2_Dos32QueryMuxWaitSem
20348 cdecl Dos32QuerySysInfo(ptr) os2_Dos32QuerySysInfo
20354 cdecl Dos32SetExceptionHandler(ptr) os2_Dos32SetExceptionHandler
20355 cdecl Dos32UnsetExceptionHandler(ptr) os2_Dos32UnsetExceptionHandler
20356 cdecl Dos32RaiseException(ptr) os2_Dos32RaiseException
20357 cdecl Dos32UnwindException(ptr) os2_Dos32UnwindException
20378 cdecl Dos32SetSignalExceptionFocus(ptr) os2_Dos32SetSignalExceptionFocus
20382 cdecl Dos32Error(ptr) os2_Dos32Error
20395 cdecl Dos32QueryCtryInfo(ptr) os2_Dos32QueryCtryInfo
20418 cdecl Dos32QueryModFromEIP(ptr) os2_Dos32QueryModFromEIP
20425 cdecl Dos32FlatToSel(ptr) os2_Dos32FlatToSel
20426 cdecl Dos32SelToFlat(ptr) os2_Dos32SelToFlat
20669 cdecl Dos32StartSession(ptr) os2_Dos32StartSession
20670 cdecl Dos32SelectSession(ptr) os2_Dos32SelectSession
20671 cdecl Dos32SetSession(ptr) os2_Dos32SetSession
20672 cdecl Dos32StopSession(ptr) os2_Dos32StopSession