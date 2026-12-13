# pmgpi.spec - OS/2 Presentation Manager Graphics Programming Interface
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
377 cdecl GpiDeleteBitmap(long) os2_GpiDeleteBitmap
399 cdecl GpiLoadBitmap(long long long long long) os2_GpiLoadBitmap

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20377 cdecl Gpi32DeleteBitmap(ptr) os2_Gpi32DeleteBitmap
20399 cdecl Gpi32LoadBitmap(ptr) os2_Gpi32LoadBitmap

