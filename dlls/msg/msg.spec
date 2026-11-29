# msg.spec - OS/2 Message Subsystem Ordinal Mapping Descriptor
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORES (Official OS/2 MSG Ordinals)
# =========================================================================
4     cdecl DosGetMessage(ptr long ptr long long str ptr) os2_DosGetMessage
5     cdecl DosInsertMessage(ptr long str long ptr long ptr) os2_DosInsertMessage
6     cdecl DosPutMessage(long long ptr) os2_DosPutMessage

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10004 cdecl Dos16GetMessage(ptr) os2_Dos16GetMessage
10005 cdecl Dos16InsertMessage(ptr) os2_Dos16InsertMessage
10006 cdecl Dos16PutMessage(ptr) os2_Dos16PutMessage

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20004 cdecl Dos32GetMessage(ptr) os2_Dos32GetMessage
20005 cdecl Dos32InsertMessage(ptr) os2_Dos32InsertMessage
20006 cdecl Dos32PutMessage(ptr) os2_Dos32PutMessage
