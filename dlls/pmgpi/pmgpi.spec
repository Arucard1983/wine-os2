# pmgpi.spec - OS/2 Presentation Manager Graphics Programming Interface
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
356 cdecl GpiBox(long long ptr long long) os2_GpiBox
361 cdecl GpiCharStringAt(long ptr long ptr) os2_GpiCharStringAt
370 cdecl GpiCreateRegion(long long ptr) os2_GpiCreateRegion
371 cdecl GpiDeleteBitmap(long) os2_GpiDeleteBitmap
377 cdecl GpiDeleteSegments(long long long) os2_GpiDeleteSegments
399 cdecl GpiLoadBitmap(long long long long long) os2_GpiLoadBitmap
402 cdecl GpiLine(long ptr) os2_GpiLine
404 cdecl GpiMove(long ptr) os2_GpiMove
409 cdecl GpiPaintRegion(long long) os2_GpiPaintRegion
412 cdecl GpiPointArc(long ptr) os2_GpiPointArc
511 cdecl GpiGetCharDirection(long) os2_GpiGetCharDirection
517 cdecl GpiSetColor(long long) os2_GpiSetColor
528 cdecl GpiSetLineEnd(long long) os2_GpiSetLineEnd
529 cdecl GpiSetLineJoin(long long) os2_GpiSetLineJoin
530 cdecl GpiSetLineType(long long) os2_GpiSetLineType
531 cdecl GpiSetLineWidth(long long) os2_GpiSetLineWidth
532 cdecl GpiSetLineWidthGeom(long long) os2_GpiSetLineWidthGeom
587 cdecl GpiQueryRegionRects(long long ptr ptr ptr) os2_GpiQueryRegionRects
611 cdecl GpiDestroyRegion(long long) os2_GpiDestroyRegion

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
20356 cdecl Gpi32Box(ptr) os2_Gpi32Box
20359 cdecl Gpi32CharStringAt(ptr) os2_Gpi32CharStringAt
20361 cdecl Gpi32CloseSegment(ptr) os2_Gpi32CloseSegment
20370 cdecl Gpi32CreateRegion(ptr) os2_Gpi32CreateRegion
20371 cdecl Gpi32DeleteBitmap(ptr) os2_Gpi32DeleteBitmap
20377 cdecl Gpi32DeleteSegments(ptr) os2_Gpi32DeleteSegments
20398 cdecl Gpi32Line(ptr) os2_Gpi32Line
20399 cdecl Gpi32LoadBitmap(ptr) os2_Gpi32LoadBitmap
20404 cdecl Gpi32Move(ptr) os2_Gpi32Move
20409 cdecl Gpi32PaintRegion(ptr) os2_Gpi32PaintRegion
20412 cdecl Gpi32PointArc(ptr) os2_Gpi32PointArc
20511 cdecl Gpi32GetCharDirection(ptr) os2_Gpi32GetCharDirection
20517 cdecl Gpi32SetColor(ptr) os2_Gpi32SetColor
20528 cdecl Gpi32SetLineEnd(ptr) os2_Gpi32SetLineEnd
20529 cdecl Gpi32SetLineJoin(ptr) os2_Gpi32SetLineJoin
20530 cdecl Gpi32SetLineType(ptr) os2_Gpi32SetLineType
20531 cdecl Gpi32SetLineWidth(ptr) os2_Gpi32SetLineWidth
20532 cdecl Gpi32SetLineWidthGeom(ptr) os2_Gpi32SetLineWidthGeom
20587 cdecl Gpi32QueryRegionRects(ptr) os2_Gpi32QueryRegionRects
20611 cdecl Gpi32DestroyRegion(ptr) os2_Gpi32DestroyRegion