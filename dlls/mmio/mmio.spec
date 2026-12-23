# mmio.spec - OS/2 Multimedia I/O Subsystem
27    cdecl mmioOpen(str ptr long) os2_mmioOpen
32    cdecl mmioClose(long long) os2_mmioClose

# 32-bits thunks
20027 cdecl mmio32Open(ptr) os2_mmio32Open
20032 cdecl mmio32Close(ptr) os2_mmio32Close
