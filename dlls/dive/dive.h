#ifndef __WINE_OS2_DIVE_H
#define __WINE_OS2_DIVE_H

#include "os2types.h"

#define DIVE_SUCCESS                    0x00000000L
#define DIVE_ERR_INVALID_INSTANCE       0x00001001L
#define DIVE_ERR_INVALID_BUFFER_NUMBER  0x00001002L
#define DIVE_ERR_INVALID_PARAMETER      0x00001003L
#define DIVE_ERR_NO_DIRECT_ACCESS       0x00001008L
#define DIVE_ERR_ALLOCATION_ERROR       0x0000100BL

/* FOURCC formats of OS/2 pixel format */
#define MAKE_FOURCC(a,b,c,d) ((ULONG)(a) | ((ULONG)(b)<<8) | ((ULONG)(c)<<16) | ((ULONG)(d)<<24))
#define FOURCC_LUT8  MAKE_FOURCC('L','U','T','8')  /* 8-bit Paletizado (Doom/Hexen2) */
#define FOURCC_R565  MAKE_FOURCC('R','5','6','5')  /* 16-bit RGB 5:6:5 */
#define FOURCC_R555  MAKE_FOURCC('R','5','5','5')  /* 16-bit RGB 5:5:5 */
#define FOURCC_BGR3  MAKE_FOURCC('B','G','R','3')  /* 24-bit BGR */
#define FOURCC_BGR4  MAKE_FOURCC('B','G','R','4')  /* 32-bit BGRA */

#define DIVE_BUFFER_SCREEN      0
#define DIVE_BUFFER_GRAPHICS_PLANE 1

#pragma pack(push, 1)

typedef struct _DIVE_CAPS {
    ULONG  ulStructLen;         /* struct size(sizeof(DIVE_CAPS)) */
    ULONG  ulPlaneEncoding;     /* FOURCC screen (ex: FOURCC_BGR4 or FOURCC_LUT8) */
    BOOL32 fScreenDirect;       /* TRUE of accept direct acces */
    BOOL32 fBankSwitched;       /* FALSE to modern linear maps */
    ULONG  ulDepth;             /* Color Depth (8, 16, 24, 32) */
    ULONG  ulHorizontalResolution;
    ULONG  ulVerticalResolution;
    ULONG  ulScanLineBytes;
    ULONG  fccColorEncoding;    /* Formato preferido */
    ULONG  ulApertureSize;      /* Reported VRAM size */
    ULONG  ulInputFormats;      /* Number of suported formats */
    ULONG  ulOutputFormats;
    PVOID  pFormatData;         /* Optional pointer to FOURCCs array */
} DIVE_CAPS, *PDIVE_CAPS;

typedef struct _SETUP_BLITTER {
    ULONG  ulStructLen;
    ULONG  fInvert;             /* Bit 0: Y-Axis Inversion (origem bottom-left do OS/2 vs top-left) */
    ULONG  fccSrcColorFormat;
    ULONG  ulSrcWidth;
    ULONG  ulSrcHeight;
    ULONG  ulSrcPosX;
    ULONG  ulSrcPosY;
    ULONG  ulDitherType;
    ULONG  fccDstColorFormat;
    ULONG  ulDstWidth;
    ULONG  ulDstHeight;
    LONG   lDstPosX;
    LONG   lDstPosY;
    LONG   lScreenPosX;
    LONG   lScreenPosY;
    ULONG  ulNumDstRects;
    PRECTL pVisDstRects;
} SETUP_BLITTER, *PSETUP_BLITTER;

#pragma pack(pop)

#endif /* __WINE_OS2_DIVE_H */
