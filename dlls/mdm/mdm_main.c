#define WIN32_LEAN_AND_MEAN
#define WINEOS2_DLL_MODULE
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "os2types.h"
#include "wineos2_386cpu.h"
#include "mmpm2.h"

typedef uint32_t (CDECL *PFN_wineos2_register_syscall32)(const char* mod_name, uint32_t ordinal, const char* func_name, void* thunk_ptr);

#define MAX_DART_BUFFERS 32

typedef struct {
    BOOL            active;
    HWAVEOUT        hWaveOut;
    PFN_MIXER_EVENT pfnGameEvent;
    ULONG           ulBufferSize;
    ULONG           ulNumBuffers;
    WAVEHDR         waveHdrs[MAX_DART_BUFFERS];
    PMCI_MIX_BUFFER pGameBufList;
} DART_SESSION;

static DART_SESSION g_dart = { 0 };

/* Callback fired by WinMM of Wine when a buffer finish playing */
static void CALLBACK waveOut_callback(HWAVEOUT hwo, UINT uMsg, DWORD_PTR dwInstance, DWORD_PTR dwParam1, DWORD_PTR dwParam2) {
    if (uMsg == WOM_DONE && g_dart.active && g_dart.pfnGameEvent) {
        WAVEHDR* wh = (WAVEHDR*)dwParam1;
        ULONG idx = (ULONG)wh->dwUser;
        if (idx < g_dart.ulNumBuffers && g_dart.pGameBufList) {
            /* call the game to PCM write complete event */
            g_dart.pfnGameEvent(MIX_WRITE_COMPLETE, &g_dart.pGameBufList[idx], 0);
        }
    }
}

/* Function called to pmixWrite: some games call directly to use PCM */
ULONG CDECL dart_mixer_write(ULONG ulHandle, PMCI_MIX_BUFFER pBuffer, ULONG ulNumBuffers) {
    if (!g_dart.active || !g_dart.hWaveOut || !pBuffer) return MCIERR_INVALID_DEVICE_ID;

    for (ULONG i = 0; i < ulNumBuffers; i++) {
        /* Encontra o índice do buffer na lista alocada */
        ULONG idx = 0;
        if (g_dart.pGameBufList) {
            ptrdiff_t diff = &pBuffer[i] - g_dart.pGameBufList;
            if (diff >= 0 && diff < (ptrdiff_t)g_dart.ulNumBuffers) {
                idx = (ULONG)diff;
            }
        }

        WAVEHDR* wh = &g_dart.waveHdrs[idx];
        if (wh->dwFlags & WHDR_PREPARED) {
            waveOutUnprepareHeader(g_dart.hWaveOut, wh, sizeof(WAVEHDR));
        }

        memset(wh, 0, sizeof(WAVEHDR));
        wh->lpData         = (LPSTR)pBuffer[i].pBuffer;
        wh->dwBufferLength = pBuffer[i].ulBufferLength;
        wh->dwUser         = (DWORD_PTR)idx;

        if (waveOutPrepareHeader(g_dart.hWaveOut, wh, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
            waveOutWrite(g_dart.hWaveOut, wh, sizeof(WAVEHDR));
        }
    }
    return MCIERR_SUCCESS;
}

ULONG CDECL os2_mciSendCommand(USHORT usDeviceID, USHORT usMessage, ULONG ulParam1, PVOID pParam2, USHORT usUserParm) {
    switch (usMessage) {
            case MCI_OPEN: {
            PMCI_OPEN_PARMS pOpen = (PMCI_OPEN_PARMS)pParam2;
            /* If the tries to use MIDI/Sequencer (not PCM/Wave), refuse it */
            if (pOpen && !(ulParam1 & MCI_OPEN_TYPE_ID) && pOpen->pszDeviceType) {
                if (strstr((const char*)pOpen->pszDeviceType, "seq") ||
                    strstr((const char*)pOpen->pszDeviceType, "SEQ") ||
                    strstr((const char*)pOpen->pszDeviceType, "mid") ||
                    strstr((const char*)pOpen->pszDeviceType, "MID")) {
                    printf("[MDM] MCI_OPEN -> Rejecting MIDI device (%s)\n", (const char*)pOpen->pszDeviceType);
                    fflush(stdout);
                    return MCIERR_UNSUPPORTED_FUNCTION;
                }
            }
            if (pOpen && (ulParam1 & MCI_OPEN_TYPE_ID)) {
                USHORT devType = (USHORT)((uintptr_t)pOpen->pszDeviceType & 0xFFFF);
                /* MCI_DEVTYPE_SEQUENCER = 2 no OS/2 */
                if (devType == 2) {
                    printf("[MDM] MCI_OPEN -> Rejecting MIDI DEVTYPE_SEQUENCER\n");
                    fflush(stdout);
                    return MCIERR_UNSUPPORTED_FUNCTION;
                }
            }
            if (pOpen) pOpen->usDeviceID = 1;
            printf("[MDM] MCI_OPEN -> Assigned DeviceID=1\n");
            fflush(stdout);
            return MCIERR_SUCCESS;
        }


        case MCI_MIXSETUP: {
            PMCI_MIXSETUP_PARMS pMix = (PMCI_MIXSETUP_PARMS)pParam2;
            if (!pMix) return MCIERR_UNSUPPORTED_FUNCTION;

            if (ulParam1 & MCI_MIXSETUP_DEINIT) {
                if (g_dart.hWaveOut) {
                    waveOutReset(g_dart.hWaveOut);
                    waveOutClose(g_dart.hWaveOut);
                    g_dart.hWaveOut = NULL;
                }
                g_dart.active = FALSE;
                return MCIERR_SUCCESS;
            }

            WAVEFORMATEX wfx = { 0 };
            wfx.wFormatTag      = WAVE_FORMAT_PCM;
            wfx.nChannels       = (WORD)(pMix->ulChannels ? pMix->ulChannels : 2);
            wfx.nSamplesPerSec  = pMix->ulSamplesPerSec ? pMix->ulSamplesPerSec : 44100;
            wfx.wBitsPerSample  = (WORD)(pMix->ulBitsPerSample ? pMix->ulBitsPerSample : 16);
            wfx.nBlockAlign     = (wfx.nChannels * wfx.wBitsPerSample) / 8;
            wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;

            MMRESULT res = waveOutOpen(&g_dart.hWaveOut, WAVE_MAPPER, &wfx,
                                       (DWORD_PTR)waveOut_callback, 0, CALLBACK_FUNCTION);
            if (res != MMSYSERR_NOERROR) {
                printf("[MDM] Warning: waveOutOpen failed (%u)\n", res);
                return MCIERR_INVALID_DEVICE_ID;
            }

            g_dart.active       = TRUE;
            g_dart.pfnGameEvent = pMix->pmixEvent;
            pMix->ulMixHandle   = 1;
            pMix->pmixWrite     = dart_mixer_write;
            if (pMix->ulBufferSize == 0) pMix->ulBufferSize = 16384;

            printf("[MDM] MCI_MIXSETUP (DART) -> %luHz %ubit %uchannel(s) ready!\n",
                   wfx.nSamplesPerSec, wfx.wBitsPerSample, wfx.nChannels);
            fflush(stdout);
            return MCIERR_SUCCESS;
        }

        case MCI_BUFFER: {
            PMCI_BUFFER_PARMS pBuf = (PMCI_BUFFER_PARMS)pParam2;
            if (!pBuf || !pBuf->pBufList) return MCIERR_OUT_OF_MEMORY;

            if (ulParam1 & MCI_ALLOCATE_MEMORY) {
                ULONG count = (pBuf->ulNumBuffers > MAX_DART_BUFFERS) ? MAX_DART_BUFFERS : pBuf->ulNumBuffers;
                g_dart.ulNumBuffers = count;
                g_dart.ulBufferSize = pBuf->ulBufferSize;
                g_dart.pGameBufList = pBuf->pBufList;

                for (ULONG i = 0; i < count; i++) {
                    pBuf->pBufList[i].ulStructLength = sizeof(MCI_MIX_BUFFER);
                    pBuf->pBufList[i].ulBufferLength = pBuf->ulBufferSize;
                    pBuf->pBufList[i].pBuffer        = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, pBuf->ulBufferSize);
                }
                printf("[MDM] MCI_BUFFER -> Allocated %lu buffers x %lu bytes\n", count, pBuf->ulBufferSize);
                fflush(stdout);
                return MCIERR_SUCCESS;
            } else if (ulParam1 & MCI_DEALLOCATE_MEMORY) {
                for (ULONG i = 0; i < g_dart.ulNumBuffers; i++) {
                    if (pBuf->pBufList[i].pBuffer) {
                        HeapFree(GetProcessHeap(), 0, pBuf->pBufList[i].pBuffer);
                        pBuf->pBufList[i].pBuffer = NULL;
                    }
                }
                return MCIERR_SUCCESS;
            }
            return MCIERR_SUCCESS;
        }

        case MCI_CLOSE:
            if (g_dart.hWaveOut) {
                waveOutReset(g_dart.hWaveOut);
                waveOutClose(g_dart.hWaveOut);
                g_dart.hWaveOut = NULL;
            }
            return MCIERR_SUCCESS;

        case MCI_PLAY:
        case MCI_STOP:
        case MCI_PAUSE:
        case MCI_SET:
        case MCI_MASTERAUDIO:
            return MCIERR_SUCCESS;

        default:
            printf("[MDM] Unhandled MCI command: 0x%04X (param1=0x%08lX)\n", usMessage, ulParam1);
            fflush(stdout);
            return MCIERR_UNSUPPORTED_FUNCTION;
    }
}

/* Thunk 32-bit LX */
uint32_t os2_mci32SendCommand(CPU386_STATE *cpu) {
    uint32_t *args = (uint32_t *)(uintptr_t)cpu->esp;
    return os2_mciSendCommand(
        (USHORT)args[0],
        (USHORT)args[1],
        args[2],
        (PVOID)(uintptr_t)args[3],
        (USHORT)args[4]
    );
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        HMODULE hCore = GetModuleHandleA(NULL);
        if (!hCore) return FALSE;
        PFN_wineos2_register_syscall32 pfnRegister32 =
            (PFN_wineos2_register_syscall32)GetProcAddress(hCore, "wineos2_register_syscall32");
        if (!pfnRegister32) return FALSE;

        pfnRegister32("MDM", 1, "MCISENDCOMMAND", os2_mci32SendCommand);
        printf("[MDM] Media Device Manager (DART -> WinMM waveOut) initialized.\n");
        fflush(stdout);
    }
    return TRUE;
}
