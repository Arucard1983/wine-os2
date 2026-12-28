# quecalls.spec - OS/2 IPC Queue Subsystem Ordinal Mapping Descriptor
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORES (Official OS/2 QUECALLS Ordinals)
# =========================================================================
9     cdecl DosCreateQueue(ptr long str) os2_DosCreateQueue
10    cdecl DosOpenQueue(ptr ptr str) os2_DosOpenQueue
11    cdecl DosCloseQueue(long) os2_DosCloseQueue
12    cdecl DosReadQueue(long ptr ptr ptr long long ptr long) os2_DosReadQueue
13    cdecl DosWriteQueue(long long long ptr long) os2_DosWriteQueue
14    cdecl DosQueryQueue(long ptr) os2_DosQueryQueue
15    cdecl DosPurgeQueue(long) os2_DosPurgeQueue
16    cdecl DosPeekQueue(long ptr ptr ptr ptr long ptr long) os2_DosPeekQueue

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10009 cdecl Dos16CreateQueue(ptr) os2_Dos16CreateQueue
10010 cdecl Dos16OpenQueue(ptr) os2_Dos16OpenQueue
10011 cdecl Dos16CloseQueue(ptr) os2_Dos16CloseQueue
10012 cdecl Dos16ReadQueue(ptr) os2_Dos16ReadQueue
10013 cdecl Dos16WriteQueue(ptr) os2_Dos16WriteQueue
10014 cdecl Dos16QueryQueue(ptr) os2_Dos16QueryQueue
10015 cdecl Dos16PurgeQueue(ptr) os2_Dos16PurgeQueue
10016 cdecl Dos16PeekQueue(ptr) os2_Dos16PeekQueue

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20009 cdecl Dos32CreateQueue(ptr) os2_Dos32CreateQueue
20010 cdecl Dos32OpenQueue(ptr) os2_Dos32OpenQueue
20011 cdecl Dos32CloseQueue(ptr) os2_Dos32CloseQueue
20012 cdecl Dos32ReadQueue(ptr) os2_Dos32ReadQueue
20013 cdecl Dos32WriteQueue(ptr) os2_Dos32WriteQueue
20014 cdecl Dos32QueryQueue(ptr) os2_Dos32QueryQueue
20015 cdecl Dos32PurgeQueue(ptr) os2_Dos32PurgeQueue
20016 cdecl Dos32PeekQueue(ptr) os2_Dos32PeekQueue
