#ifndef __WINE_OS2_MMPM2_H
#define __WINE_OS2_MMPM2_H

#include "os2types.h"

/* MCI return codes */
#define MCIERR_SUCCESS                  0x00000000L
#define MCIERR_INVALID_DEVICE_ID        0x00001001L
#define MCIERR_UNSUPPORTED_FUNCTION     0x00001002L
#define MCIERR_OUT_OF_MEMORY            0x00001005L
#define MCI_SYSINFO_ITEM                0x00001000L
#define MAX_DEVICE_NAME                 20

/* MCI Commands used by OS/2 games (DART & CD Audio) */
#define MCI_OPEN                        0x0001
#define MCI_CLOSE                       0x0002
#define MCI_PLAY                        0x0004
#define MCI_STOP                        0x0008
#define MCI_PAUSE                       0x0009
#define MCI_SET                         0x000C
#define MCI_MASTERAUDIO                 0x0024
#define MCI_SYSINFO                     0x0013
#define MCI_MIXSETUP                    0x003F
#define MCI_BUFFER                      0x003E
#define MCI_MIXNOTIFY                   0x0041

/* Flags MCI_SYSINFO */
#define MCI_SYSINFO_QUANTITY            0x00000100L
#define MCI_SYSINFO_OPEN                0x00000200L
#define MCI_SYSINFO_NAME                0x00000400L
#define MCI_SYSINFO_INSTALLNAME         0x00000800L

/* Flags DART */
#define MCI_MIXSETUP_INIT               0x00010000L
#define MCI_MIXSETUP_DEINIT             0x00020000L
#define MCI_MIXSETUP_QUERYMODE          0x00040000L

#define MCI_ALLOCATE_MEMORY             0x00040000L
#define MCI_DEALLOCATE_MEMORY           0x00080000L

#define MCI_WAVE_FORMAT_PCM             0x0001
#define MCI_OPEN_SHAREABLE              0x00000100L
#define MCI_OPEN_TYPE_ID                0x00001000L
#define MCI_DEVTYPE_WAVEFORM_AUDIO      7

/* DART Callback Events */
#define MIX_STREAM_ERROR                0x00000001L
#define MIX_READ_COMPLETE               0x00000002L
#define MIX_WRITE_COMPLETE              0x00000004L

#pragma pack(push, 1)

typedef struct _MCI_OPEN_PARMS {
    HWND    hwndCallback;
    USHORT  usDeviceID;
    USHORT  usReserved0;
    PSZ     pszDeviceType;
    PSZ     pszElementName;
    PSZ     pszAlias;
} MCI_OPEN_PARMS, *PMCI_OPEN_PARMS;

typedef struct _MCI_SYSINFO_PARMS {
    PSZ     pszReturn;      /* Offset 0x00: return pointer */
    ULONG   ulRetSize;      /* Offset 0x04: buffer size(ex: 16 ou 256) */
    ULONG   ulNumber;       /* Offset 0x08: device number (1-based) */
    USHORT  usDeviceType;   /* Offset 0x0C: MCI_DEVTYPE_* */
    USHORT  usReserved0;    /* Offset 0x0E */
    ULONG   ulItem;         /* Offset 0x10: sub-coomand (ex: MCI_SYSINFO_ITEM) */
    PVOID   pSysInfoParm;   /* Offset 0x14: pointer to additional struct if MCI_SYSINFO_ITEM */
} MCI_SYSINFO_PARMS, *PMCI_SYSINFO_PARMS;


typedef struct _MCI_MIX_BUFFER {
    ULONG   ulStructLength;
    PVOID   pBuffer;
    ULONG   ulBufferLength;
    ULONG   ulFlags;
    ULONG   ulUserParm;
    ULONG   ulTime;
    ULONG   ulReserved1;
    ULONG   ulReserved2;
} MCI_MIX_BUFFER, *PMCI_MIX_BUFFER;

/* DART Callback signatures (32-bit _System) */
typedef LONG  (CDECL *PFN_MIXER_EVENT)(ULONG ulStatus, PMCI_MIX_BUFFER pBuffer, ULONG ulFlags);
typedef ULONG (CDECL *PFN_MIXER_PROC)(ULONG ulHandle, PMCI_MIX_BUFFER pBuffer, ULONG ulNumBuffers);

typedef struct _MCI_MIXSETUP_PARMS {
    HWND            hwndCallback;
    ULONG           ulBitsPerSample;
    ULONG           ulFormatTag;
    ULONG           ulSamplesPerSec;
    ULONG           ulChannels;
    ULONG           ulFormatMode;       /* MCI_PLAY or MCI_RECORD */
    ULONG           ulDeviceType;
    ULONG           ulMixHandle;        /* Return to game */
    PFN_MIXER_PROC  pmixWrite;          /* Return to game: function to write PCM */
    PFN_MIXER_PROC  pmixRead;
    PFN_MIXER_EVENT pmixEvent;          /* Pass by game event: enable callback buffer ends */
    PVOID           pExtendedInfo;
    ULONG           ulBufferSize;       /* Buffer Size advice (ex: 16384) */
    ULONG           ulNumBuffers;
} MCI_MIXSETUP_PARMS, *PMCI_MIXSETUP_PARMS;

typedef struct _MCI_BUFFER_PARMS {
    HWND            hwndCallback;
    ULONG           ulStructLength;
    ULONG           ulNumBuffers;
    ULONG           ulBufferSize;
    ULONG           ulMinToStart;
    ULONG           ulSrcStart;
    ULONG           ulDestStart;
    PMCI_MIX_BUFFER pBufList;           /* Array of MCI_MIX_BUFFER */
} MCI_BUFFER_PARMS, *PMCI_BUFFER_PARMS;


typedef struct _MCI_SYSINFO_QUERY_NAME {
    CHAR    szInstallName[MAX_DEVICE_NAME];
    CHAR    szLogicalName[MAX_DEVICE_NAME];
    CHAR    szAliasName[MAX_DEVICE_NAME];
    USHORT  usDeviceType;
    USHORT  usReserved0;
} MCI_SYSINFO_QUERY_NAME, *PMCI_SYSINFO_QUERY_NAME;


#pragma pack(pop)

#endif /* __WINE_OS2_MMPM2_H */
