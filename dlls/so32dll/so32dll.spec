# so32dll.spec - OS/2 32-bit BSD Socket API
# Wine-OS/2 Project

2  cdecl os2_so32_bind(long ptr long)
8  cdecl os2_so32_ioctl(long long ptr)
11 cdecl os2_so32_recvfrom(long ptr long long ptr ptr)
14 cdecl os2_so32_sendto(long ptr long long ptr long)
16 cdecl os2_so32_socket(long long long)
17 cdecl os2_so32_soclose(long)
20 cdecl os2_so32_sock_errno()
26 cdecl os2_so32_sock_init()

20002 cdecl os2_So32_bind(ptr)
20008 cdecl os2_So32_ioctl(ptr)
20011 cdecl os2_So32_recvfrom(ptr)
20014 cdecl os2_So32_sendto(ptr)
20016 cdecl os2_So32_socket(ptr)
20017 cdecl os2_So32_soclose(ptr)
20020 cdecl os2_So32_sock_errno(ptr)
20026 cdecl os2_So32_sock_init(ptr)
