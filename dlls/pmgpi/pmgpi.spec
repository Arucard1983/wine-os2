# pmgpi.spec - OS/2 Presentation Manager Graphics Programming Interface
# (c) Arucard 2026 - Wine-OS/2 Project

# =========================================================================
# MASTER OS/2 NATIVE CORE FUNCTIONS (Official OS/2 32-bit Ordinals)
# =========================================================================
352 cdecl GpiBeginArea(long long) os2_GpiBeginArea
353 cdecl GpiBeginElement(long long ptr) os2_GpiBeginElement
356 cdecl GpiBox(long long ptr long long) os2_GpiBox
358 cdecl GpiCharString(long long ptr) os2_GpiCharString
361 cdecl GpiCharStringAt(long ptr long ptr) os2_GpiCharStringAt
368 cdecl GpiCreateLogFont(long ptr long ptr) os2_GpiCreateLogFont
370 cdecl GpiCreateRegion(long long ptr) os2_GpiCreateRegion
371 cdecl GpiDeleteBitmap(long) os2_GpiDeleteBitmap
377 cdecl GpiDeleteSegments(long long long) os2_GpiDeleteSegments
385 cdecl GpiEndArea(long) os2_GpiEndArea
393 cdecl GpiFullArc(long long long) os2_GpiFullArc
399 cdecl GpiLoadBitmap(long long long long long) os2_GpiLoadBitmap
402 cdecl GpiLine(long ptr) os2_GpiLine
404 cdecl GpiMove(long ptr) os2_GpiMove
409 cdecl GpiPaintRegion(long long) os2_GpiPaintRegion
412 cdecl GpiPointArc(long ptr) os2_GpiPointArc
502 cdecl GpiSetArcParams(long ptr) os2_GpiSetArcParams
510 cdecl GpiSetCharBox(long ptr) os2_GpiSetCharBox
511 cdecl GpiGetCharDirection(long) os2_GpiGetCharDirection
513 cdecl GpiSetCharSet(long long) os2_GpiSetCharSet
517 cdecl GpiSetColor(long long) os2_GpiSetColor
528 cdecl GpiSetLineEnd(long long) os2_GpiSetLineEnd
529 cdecl GpiSetLineJoin(long long) os2_GpiSetLineJoin
530 cdecl GpiSetLineType(long long) os2_GpiSetLineType
531 cdecl GpiSetLineWidth(long long) os2_GpiSetLineWidth
532 cdecl GpiSetLineWidthGeom(long long) os2_GpiSetLineWidthGeom
587 cdecl GpiQueryRegionRects(long long ptr ptr ptr) os2_GpiQueryRegionRects
588 cdecl GpiSetAttrs(long long long long ptr) os2_GpiSetAttrs
611 cdecl GpiDestroyRegion(long long) os2_GpiDestroyRegion

# =========================================================================
# 16-BIT NATIVE OS/2 THUNKS (NX Subsystem - Offset 10000)
# =========================================================================
10046 cdecl Gpi16CloseSegment(ptr) os2_Gpi16CloseSegment
10047 cdecl Gpi16DeleteSegments(ptr) os2_Gpi16DeleteSegments
10070 cdecl Gpi16BeginElement(ptr) os2_Gpi16BeginElement
10097 cdecl Gpi16SetAttrs(ptr) os2_Gpi16SetAttrs
10108 cdecl Gpi16SetColor(ptr) os2_Gpi16SetColor
10116 cdecl Gpi16SetLineType(ptr) os2_Gpi16SetLineType
10118 cdecl Gpi16SetLineWidth(ptr) os2_Gpi16SetLineWidth
10120 cdecl Gpi16SetLineWidthGeom(ptr) os2_Gpi16SetLineWidthGeom
10122 cdecl Gpi16SetLineEnd(ptr) os2_Gpi16SetLineEnd
10124 cdecl Gpi16SetLineJoin(ptr) os2_Gpi16SetLineJoin
10128 cdecl Gpi16Move(ptr) os2_Gpi16Move
10129 cdecl Gpi16Line(ptr) os2_Gpi16Line
10131 cdecl Gpi16Box(ptr) os2_Gpi16Box
10134 cdecl Gpi16SetArcParams(ptr) os2_Gpi16SetArcParams
10136 cdecl Gpi16PointArc(ptr) os2_Gpi16PointArc
10137 cdecl Gpi16FullArc(ptr) os2_Gpi16FullArc
10150 cdecl Gpi16BeginArea(ptr) os2_Gpi16BeginArea
10151 cdecl Gpi16EndArea(ptr) os2_Gpi16EndArea
10154 cdecl Gpi16CreateLogFont(ptr) os2_Gpi16CreateLogFont
10168 cdecl Gpi16SetCharSet(ptr) os2_Gpi16SetCharSet
10170 cdecl Gpi16SetCharBox(ptr) os2_Gpi16SetCharBox
10177 cdecl Gpi16GetCharDirection(ptr) os2_Gpi16GetCharDirection
10180 cdecl Gpi16CharString(ptr) os2_Gpi16CharString
10181 cdecl Gpi16CharStringAt(ptr) os2_Gpi16CharStringAt
10197 cdecl Gpi16DeleteBitmap(ptr) os2_Gpi16DeleteBitmap
10208 cdecl Gpi16CreateRegion(ptr) os2_Gpi16CreateRegion
10210 cdecl Gpi16DestroyRegion(ptr) os2_Gpi16DestroyRegion
10217 cdecl Gpi16QueryRegionRects(ptr) os2_Gpi16QueryRegionRects
10224 cdecl Gpi16PaintRegion(ptr) os2_Gpi16PaintRegion
10399 cdecl Gpi16LoadBitmap(ptr) os2_Gpi16LoadBitmap

# =========================================================================
# 32-BIT NATIVE OS/2 THUNKS (LX Subsystem - Offset 20000)
# =========================================================================
20352 cdecl Gpi32BeginArea(ptr) os2_Gpi32BeginArea
20353 cdecl Gpi32BeginElement(ptr) os2_Gpi32BeginElement
20356 cdecl Gpi32Box(ptr) os2_Gpi32Box
20358 cdecl Gpi32CharString(ptr) os2_Gpi32CharString
20359 cdecl Gpi32CharStringAt(ptr) os2_Gpi32CharStringAt
20361 cdecl Gpi32CloseSegment(ptr) os2_Gpi32CloseSegment
20368 cdecl Gpi32CreateLogFont(ptr) os2_Gpi32CreateLogFont
20370 cdecl Gpi32CreateRegion(ptr) os2_Gpi32CreateRegion
20371 cdecl Gpi32DeleteBitmap(ptr) os2_Gpi32DeleteBitmap
20377 cdecl Gpi32DeleteSegments(ptr) os2_Gpi32DeleteSegments
20385 cdecl Gpi32EndArea(ptr) os2_Gpi32EndArea
20393 cdecl Gpi32FullArc(ptr) os2_Gpi32FullArc
20398 cdecl Gpi32Line(ptr) os2_Gpi32Line
20399 cdecl Gpi32LoadBitmap(ptr) os2_Gpi32LoadBitmap
20404 cdecl Gpi32Move(ptr) os2_Gpi32Move
20409 cdecl Gpi32PaintRegion(ptr) os2_Gpi32PaintRegion
20412 cdecl Gpi32PointArc(ptr) os2_Gpi32PointArc
20502 cdecl Gpi32SetArcParams(ptr) os2_Gpi32SetArcParams
20510 cdecl Gpi32SetCharBox(ptr) os2_Gpi32SetCharBox
20511 cdecl Gpi32GetCharDirection(ptr) os2_Gpi32GetCharDirection
20513 cdecl Gpi32SetCharSet(ptr) os2_Gpi32SetCharSet
20517 cdecl Gpi32SetColor(ptr) os2_Gpi32SetColor
20528 cdecl Gpi32SetLineEnd(ptr) os2_Gpi32SetLineEnd
20529 cdecl Gpi32SetLineJoin(ptr) os2_Gpi32SetLineJoin
20530 cdecl Gpi32SetLineType(ptr) os2_Gpi32SetLineType
20531 cdecl Gpi32SetLineWidth(ptr) os2_Gpi32SetLineWidth
20532 cdecl Gpi32SetLineWidthGeom(ptr) os2_Gpi32SetLineWidthGeom
20587 cdecl Gpi32QueryRegionRects(ptr) os2_Gpi32QueryRegionRects
20588 cdecl Gpi32SetAttrs(ptr) os2_Gpi32SetAttrs
20611 cdecl Gpi32DestroyRegion(ptr) os2_Gpi32DestroyRegion