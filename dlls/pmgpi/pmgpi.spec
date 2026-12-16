# pmgpi.spec - OS/2 Presentation Manager Graphics Programming Interface
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
361 cdecl GpiCharStringAt(long ptr long ptr) os2_GpiCharStringAt
377 cdecl GpiDeleteBitmap(long) os2_GpiDeleteBitmap
399 cdecl GpiLoadBitmap(long long long long long) os2_GpiLoadBitmap
409 cdecl GpiLine(long ptr) os2_GpiLine
412 cdecl GpiMove(long ptr) os2_GpiMove
511 cdecl GpiSetColor(long long) os2_GpiSetColor

# =========================================================================
# 16-BIT NATIVE OS/2 THUNKS (NX Subsystem - Offset 10000)
# =========================================================================
10119 cdecl Gpi16DeleteBitmap(ptr) os2_Gpi16DeleteBitmap
10121 cdecl Gpi16LoadBitmap(ptr) os2_Gpi16LoadBitmap
10145 cdecl Gpi16SetColor(ptr) os2_Gpi16SetColor
10153 cdecl Gpi16Move(ptr) os2_Gpi16Move
10154 cdecl Gpi16Line(ptr) os2_Gpi16Line
10161 cdecl Gpi16CharStringAt(ptr) os2_Gpi16CharStringAt


# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20361 cdecl Gpi32CharStringAt(ptr) os2_Gpi32CharStringAt
20377 cdecl Gpi32DeleteBitmap(ptr) os2_Gpi32DeleteBitmap
20399 cdecl Gpi32LoadBitmap(ptr) os2_Gpi32LoadBitmap
20409 cdecl Gpi32Line(ptr) os2_Gpi32Line
20412 cdecl Gpi32Move(ptr) os2_Gpi32Move
20511 cdecl Gpi32SetColor(ptr) os2_Gpi32SetColor
