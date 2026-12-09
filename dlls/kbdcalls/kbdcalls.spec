# kbdcalls.spec - OS/2 Keyboard Subsystem Ordinal Mapping Descriptor

# Master OS/2 Native Cores (Official OS/2 Ordinals)
4   cdecl KbdCharIn(ptr long long) os2_KbdCharIn
9   cdecl KbdStringIn(ptr ptr long long) os2_KbdStringIn
10  cdecl KbdGetStatus(ptr long) os2_KbdGetStatus
11  cdecl KbdSetStatus(ptr long) os2_KbdSetStatus
13  cdecl KbdFlushBuffer(long) os2_KbdFlushBuffer
22  cdecl KbdPeek(ptr long) os2_KbdPeek

# 16-bit Legacy OS/2 Thunks (NE - Offset 10000)
10004 cdecl Kbd16CharIn(ptr) os2_Kbd16CharIn
10009 cdecl Kbd16StringIn(ptr) os2_Kbd16StringIn
10010 cdecl Kbd16GetStatus(ptr) os2_Kbd16GetStatus
10011 cdecl Kbd16SetStatus(ptr) os2_Kbd16SetStatus
10013 cdecl Kbd16FlushBuffer(ptr) os2_Kbd16FlushBuffer
10022 cdecl Kbd16Peek(ptr) os2_Kbd16Peek

# 32-bit Native OS/2 Thunks (LX - Offset 20000)
20004 cdecl Kbd32CharIn(ptr) os2_Kbd32CharIn
20009 cdecl Kbd32StringIn(ptr) os2_Kbd32StringIn
20010 cdecl Kbd32GetStatus(ptr) os2_Kbd32GetStatus
20011 cdecl Kbd32SetStatus(ptr) os2_Kbd32SetStatus
20013 cdecl Kbd32FlushBuffer(ptr) os2_Kbd32FlushBuffer
20022 cdecl Kbd32Peek(ptr) os2_Kbd32Peek
