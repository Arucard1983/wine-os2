# nls.spec - OS/2 National Language Support Descriptor

# Master OS/2 Native Cores (Official OS/2 Ordinals)
5     cdecl DosQueryCollate(long ptr ptr ptr) os2_DosQueryCollate
6     cdecl DosQueryDBCSEnv(long ptr ptr) os2_DosQueryDBCSEnv

# 16-bit Legacy OS/2 Thunks (NE - Offset 10000)
10002 cdecl Dos16GetCollate(ptr) os2_Dos16GetCollate
10004 cdecl Dos16GetDBCSEv(ptr) os2_Dos16GetDBCSEv

# 32-bit Native OS/2 Thunks (LX - Offset 20000)
20005 cdecl Dos32QueryCollate(ptr) os2_Dos32QueryCollate
20006 cdecl Dos32QueryDBCSEnv(ptr) os2_Dos32QueryDBCSEnv

