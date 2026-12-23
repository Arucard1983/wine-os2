# tcp32dll.spec - OS/2 TCP/IP 32-bit Resolver & Helper Library
# Wine-OS/2 Project

3  cdecl os2_tcp32_lswap(long)
4  cdecl os2_tcp32_bswap(long)
5  cdecl os2_tcp32_inet_addr(str)
11 cdecl os2_tcp32_gethostbyname(str)
44 cdecl os2_tcp32_gethostname(ptr long)

20003 cdecl os2_Tcp32_lswap(ptr)
20004 cdecl os2_Tcp32_bswap(ptr)
20005 cdecl os2_Tcp32_inet_addr(ptr)
20011 cdecl os2_Tcp32_gethostbyname(ptr)
20044 cdecl os2_Tcp32_gethostname(ptr)
