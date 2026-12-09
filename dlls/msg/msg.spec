# msg.spec - OS/2 Message Subsystem Ordinal Mapping Descriptor
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORES (Official OS/2 MSG Ordinals)
# =========================================================================
4     cdecl DosPutMessage(long long ptr) os2_DosPutMessage
5     cdecl DosInsertMessage(ptr long str long ptr long ptr) os2_DosInsertMessage
6     cdecl DosTrueGetMessage(ptr long ptr long long str ptr) os2_DosTrueGetMessage

# =========================================================================
# 16-BIT LEGACY OS/2 THUNKS (NE Subsystem - Offset 10000)
# =========================================================================
10001 cdecl Dos16PutMessage(ptr) os2_Dos16PutMessage
10002 cdecl Dos16TrueGetMessage(ptr) os2_Dos16TrueGetMessage
10003 cdecl Dos16InsMessage(ptr) os2_Dos16InsMessage


# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20004 cdecl Dos32PutMessage(ptr) os2_Dos32PutMessage
20005 cdecl Dos32InsertMessage(ptr) os2_Dos32InsertMessage
20006 cdecl Dos32TrueGetMessage(ptr) os2_Dos32TrueGetMessage


