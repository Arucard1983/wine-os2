/*
 *  os2types.h - Base Architectural Types for IBM OS/2 Subsystem Compatibility
 *  (c) Arucard 2026 - Wine-OS/2 Project
 */

#ifndef __WINE_OS2TYPES_H
#define __WINE_OS2TYPES_H

#include <stdint.h>

/* 1. BASE INTEGER TYPES */
typedef uint8_t        UCHAR;   /* 8 bits */
typedef char           CHAR;    /* 8 bits */
typedef uint8_t        BYTE;    /* 8 bits */
typedef uint16_t       USHORT;  /* 16 bits */
typedef int16_t        SHORT;   /* 16 bits (for APIs PM/VIO) */
typedef ULONG          BOOL32;
typedef BOOL32         *PBOOL32;
typedef ULONG          HSWITCH;

/* 2. RETURN CODES AND HANDLES */
typedef ULONG          APIRET;   /* Native 32-bit (LX) return code */
typedef USHORT         APIRET16; /* Native 16-bit (NE) return code */
typedef ULONG          HVIO;     /* VIO handle (0 = Default) */
typedef HVIO           *PHVIO;   /* VIO Pointer */
typedef USHORT         HVPS;     /* AVIO Presentation Space handle (16 bits) */
typedef HVPS           *PHVPS;   /* AVIO Pointer */
typedef ULONG          HKBD;     /* KBD handle */
typedef ULONG          HMOU;     /* MOU handle */
typedef ULONG          TID;      /* 32-bit Thread ID */
typedef TID            *PTID;    /* 32-bit Thread ID Pointer */
typedef USHORT         TID16;    /* 16-bit Thread ID */
typedef TID16          *PTID16;  /* 16-bit Thread ID Pointer */


/* Thread & Process Control Constants */
#define EXIT_THREAD            0L
#define EXIT_PROCESS           1L

#define CREATE_READY           0L
#define CREATE_SUSPENDED       1L
#define STACK_SPARSE           0L
#define STACK_COMMITTED        2L

/* Fix: Protected against duplicate definitions from windows.h / winerror.h */
#ifndef NO_ERROR
#define NO_ERROR       0L
#endif

#define ERROR_INVALID_THREADID     309L
#define ERROR_MAX_THRDS_REACHED    164L
#define ERROR_VIO_INVALID_PARAMS   421L
#define ERROR_VIO_INVALID_HANDLE   436L

/* 3. FLAT POINTERS (Emulator performs Map16to32 into these types) */
typedef void          *PVOID;
typedef CHAR          *PCH;
typedef CHAR          *PCHAR;
typedef char          *PSZ;
typedef uint32_t       OS2_SEGPTR;    /* Pointer of 16:16 (offset on lower 16 bits, selector on higher 16 bits) */
typedef uint32_t       OS2_FLATPTR32; /* Pointer of 32 bits (LX) */
typedef VOID           (APIENTRY *PFNTHREAD)(ULONG);

#pragma pack(push, 1)

/* 4. VIDEO INPUT/OUTPUT (VIO) STRUCTURES */
typedef struct _VIOCURSORINFO {
    USHORT yStart;   /* Cursor start line (scanline) */
    USHORT cEnd;     /* Cursor end line */
    USHORT cx;       /* Cursor width (0 = default) */
    USHORT attr;     /* Cursor attributes (-1 = Hidden) */
} VIOCURSORINFO, *PVIOCURSORINFO;

typedef struct _VIOMODEINFO {
    USHORT cb;       /* Structure size */
    UCHAR  fbType;   /* Display type (Mono, Color, Graphics) */
    UCHAR  color;    /* Number of colors (bits per pixel) */
    USHORT col;      /* Number of text columns */
    USHORT row;      /* Number of text rows */
    USHORT hres;     /* Horizontal resolution in pixels */
    USHORT vres;     /* Vertical resolution in pixels */
    UCHAR  fmt_ID;   /* Format identifier */
    UCHAR  attrib;   /* Additional attributes */
    ULONG  buf_addr; /* Physical address of videobuffer */
} VIOMODEINFO, *PVIOMODEINFO;

typedef struct _VIOFONTINFO {
    USHORT cb;
    USHORT type;
    USHORT cxCell;
    USHORT cyCell;
    PVOID  pFontData;
    USHORT cBytes;
} VIOFONTINFO, *PVIOFONTINFO;

/* Flags for VioQueryFonts (flOptions) */
#define VQF_PUBLIC  0x0001L
#define VQF_PRIVATE 0x0002L

/* Struct for Matrix Cell Size (used by VioQueryFonts and VioSetDeviceCellSize) */
typedef struct _VIOFONTCELLSIZE {
    LONG cx; /* length of cell in pixels */
    LONG cy; /* height of cell in pixels */
} VIOFONTCELLSIZE, *PVIOFONTCELLSIZE;


/* 5. KEYBOARD (KBD) STRUCTURES */
typedef struct _KBDKEYINFO {
    UCHAR  chChar;    /* ASCII character code */
    UCHAR  chScan;    /* Keyboard scan code */
    UCHAR  fbStatus;  /* State of character */
    UCHAR  bNlsShift; /* National Language Support shift status */
    USHORT fsState;   /* Shift, Ctrl, Alt key states */
    ULONG  time;      /* Event timestamp */
} KBDKEYINFO, *PKBDKEYINFO;

typedef struct _STRINGINBUF {
    USHORT cb;        /* Maximum buffer length allocated by app */
    USHORT cchIn;     /* Number of bytes read (returned) */
} STRINGINBUF, *PSTRINGINBUF;

typedef struct _KBDSTATUS {
    USHORT cb;           /* Structure size */
    USHORT fsMask;       /* Action mask */
    USHORT chTurnAround; /* Turnaround character */
    USHORT fsInterim;    /* Interim console flags */
    USHORT fsState;      /* Shift/Ctrl/Alt state flags */
} KBDSTATUS, *PKBDSTATUS;

/* --- Estruturas de Tempo e Data do OS/2 (Usadas em Sistemas de Ficheiros) --- */
typedef struct _FDATE {
    USHORT day   : 5;   /* 1-31 */
    USHORT month : 4;   /* 1-12 */
    USHORT year  : 7;   /* Ano desde 1980 */
} FDATE, *PFDATE;

typedef struct _FTIME {
    USHORT twosecs : 5; /* Segundos divididos por 2 */
    USHORT minutes : 6; /* 0-59 */
    USHORT hours   : 5; /* 0-23 */
} FTIME, *PFTIME;

typedef struct _FILESTATUS3 {
    FDATE  fdateCreation;
    FTIME  ftimeCreation;
    FDATE  fdateLastAccess;
    FTIME  ftimeLastAccess;
    FDATE  fdateLastWrite;
    FTIME  ftimeLastWrite;
    ULONG  cbFile;
    ULONG  cbFileAlloc;
    ULONG  attrFile;
} FILESTATUS3, *PFILESTATUS3;

/* --- Directory Structures (DOSCALLS) --- */
typedef struct _FILEFINDBUF3 {
    ULONG  oNextEntryOffset; /* Offset to next entry (0 if last) */
    FDATE  fdateCreation;    /* File creation Day */
    FTIME  ftimeCreation;    /* File creation Hour*/
    FDATE  fdateLastAccess;  /* Last Date access  */
    FTIME  ftimeLastAccess;  /* Last Hour access */
    FDATE  fdateLastWrite;   /* Last change date */
    FTIME  ftimeLastWrite;   /* Last change hour */
    ULONG  cbFile;           /* File size (End of File) */
    ULONG  cbFileAlloc;      /* File disk size */
    ULONG  attrFile;         /* File attributes (ReadOnly, Hidden, Dir, etc.) */
    UCHAR  cchName;          /* Name length (in bytes) */
    CHAR   achName[256];     /* Buffer with ASCIZ name file */
} FILEFINDBUF3, *PFILEFINDBUF3;

typedef struct _PTRLOC {
    USHORT row; /* Row (mouse X coordinate) */
    USHORT col; /* Column (mouse Y coordinate) */
} PTRLOC, *PPTRLOC;

/* =========================================================================
 * 6. 32-BIT OS/2 THREAD & PROCESS INFORMATION BLOCKS (TIB / PIB)
 * ========================================================================= */
typedef struct _OS2_TIB2 {
    ULONG  tib2_ultid;         /* 0x00: Thread ID (TID) */
    ULONG  tib2_ulpri;         /* 0x04: Thread priority */
    ULONG  tib2_version;       /* 0x08: TIB2 Version (20) */
    USHORT tib2_usMCCount;     /* 0x0C: Must-Complete count */
    USHORT tib2_usMCForceFlag; /* 0x0E: Must-Complete force flag */
} OS2_TIB2, *POS2_TIB2;

typedef struct _OS2_TIB {
    ULONG    tib_pexchain;     /* 0x00: Head of SEH (0xFFFFFFFF = end) */
    ULONG    tib_pstack;       /* 0x04: Base/top of stack */
    ULONG    tib_pstacklimit;  /* 0x08: Bottom boundary of stack */
    ULONG    tib_ptib2;        /* 0x0C: Linear Pointer (0:32) to OS2_TIB2 */
    ULONG    tib_version;      /* 0x10: TIB Version (20) */
    ULONG    tib_ordinal;      /* 0x14: Thread process Number */
    ULONG    tib_self;         /* 0x18: Linear Auto-pointer to this TIB (FS:[0x18]) */
    OS2_TIB2 tib2_inline;      /* 0x1C: Inline data of TIB2 */
} OS2_TIB, *POS2_TIB;

typedef struct _OS2_PIB {
    ULONG  pib_ulpid;          /* 0x00: Process ID (PID) */
    ULONG  pib_ulppid;         /* 0x04: Parent Process ID (PPID) */
    ULONG  pib_ulhmte;         /* 0x08: Module handle of the executable */
    PCH    pib_pchcmd;         /* 0x0C: Command line string flat pointer */
    PCH    pib_pchenv;         /* 0x10: Environment block flat pointer */
    ULONG  pib_flstatus;       /* 0x14: Process status flags */
    ULONG  pib_ultype;         /* 0x18: Process type (0 = FullScreen, 2 = VIO, 3 = PM) */
} OS2_PIB, *POS2_PIB;

typedef struct _SEMRECORD {
    ULONG hsemCur;
    ULONG ulUser;
} SEMRECORD, *PSEMRECORD;


#pragma pack(pop)

#endif /* __WINE_OS2TYPES_H */


