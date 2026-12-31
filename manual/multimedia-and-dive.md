# Multimedia (MMPM/2) & DIVE Hardware Acceleration

Wine-OS/2 provides native multimedia and direct-to-screen gaming capabilities by bridging OS/2's **Multimedia Presentation Manager/2 (MMPM/2)** and **Direct Interface Video Extensions (DIVE)** to Wine's WinMM and Direct3D 9 subsystems.

---

## 1. DIVE Graphics Subsystem (`dive.dll`)

In native OS/2, **DIVE** allows games and video players to bypass standard Presentation Manager (`PMGPI`) overhead and write directly into video memory (or perform hardware-accelerated blits). Under Wine-OS/2, `dive.dll` exposes ordinals `1..19` and translates framebuffer operations into hardware-accelerated **Direct3D 9** textures.

### Architecture & Rendering Pipeline
1. **Deferred Device Binding (`DiveOpen` / `DiveBlitImage`):**
   - `DiveOpen` initializes the `IDirect3D9` interface (`d3d9.dll`) without immediately binding to a window, avoiding race conditions when games initialize DIVE before their PM client window is visible.
   - On the first `DiveBlitImage` call, `ensure_d3d_device()` resolves the active Presentation Manager client `HWND` (via `os2_pm_get_active_client_hwnd` or process window enumeration) and creates a windowed `D3DDEVTYPE_HAL` device with `D3DSWAPEFFECT_DISCARD` and `D3DPRESENT_INTERVAL_IMMEDIATE`.
2. **Dynamic Texture Upload & Pixel Format Conversion:**
   - Game buffers allocated via `DiveAllocImageBuffer` (up to `MAX_DIVE_BUFFERS = 16`) are locked and converted on the CPU into a dynamic `D3DFMT_X8R8G8B8` Direct3D texture (`D3DUSAGE_DYNAMIC`).
   - **Supported Color Spaces:**
     - `FOURCC_LUT8`: 8-bit palettized graphics translated via an internal 256-entry BGRA lookup table updated through `DiveSetSourcePalette`.
     - `FOURCC_R565` & `FOURCC_R555`: 16-bit RGB formats expanded to 32-bit true color.
     - `FOURCC_BGR3` & `FOURCC_BGR4`: 24-bit and 32-bit linear framebuffers.
   - **Coordinate Inversion:** Honors the `fInvert` flag in `SETUP_BLITTER` (`DiveSetupBlitter`), flipping scanlines vertically when converting between OS/2 bottom-up buffers and top-down Direct3D textures.
3. **Hardware Upscaling (`StretchRect`):**
   - Instead of forcing low-resolution mode switches (e.g., 320×200 or 640×480) on modern displays, `DiveBlitImage` blits the texture onto the swapchain backbuffer using `IDirect3DDevice9::StretchRect` with bilinear filtering (`D3DTEXF_LINEAR`), providing smooth hardware upscaling inside the PM window.

### Direct Framebuffer Access Caveat
Because modern OS/2 titles running under Wine cannot safely map raw physical VRAM pointers, `DiveCalcFrameBufferAddress` intentionally returns `DIVE_ERR_NO_DIRECT_ACCESS`. Well-behaved DIVE applications automatically fall back to `DiveAllocImageBuffer` + `DiveBeginImageBufferAccess` + `DiveBlitImage`.

---

## 2. Media Device Manager & DART (`mdm.dll`)

`mdm.dll` implements the core **Media Device Manager** entry points (`mciSendCommand`, `mciSendString`, `mciGetErrorString`), focusing on low-latency digital audio for games and multimedia apps via **DART (Direct Audio RouTines)**.

### DART-to-WinMM Bridge
1. **Device Discovery (`MCI_SYSINFO` & `MCI_OPEN`):**
   - Reports a single waveform audio device (`WAVEAUDIO01` / `MCI_DEVTYPE_WAVEFORM_AUDIO`).
   - Explicitly rejects MIDI sequencer open requests (`DEVTYPE_SEQUENCER`, `"seq"`, `"mid"`) with `MCIERR_UNSUPPORTED_FUNCTION`, allowing games to cleanly fall back to digital PCM audio or software synthesis.
2. **Mixer & Buffer Setup (`MCI_MIXSETUP` & `MCI_BUFFER`):**
   - Configures a standard WinMM `waveOutOpen` handle (`WAVE_FORMAT_PCM`, defaulting to 44.1 kHz, 16-bit stereo if unspecified) using `CALLBACK_FUNCTION`.
   - Allocates up to `MAX_DART_BUFFERS` (32) heap-backed `MCI_MIX_BUFFER` blocks and exposes the `dart_mixer_write` function pointer directly in `pMix->pmixWrite`.
3. **WoW64-Safe Guest Callbacks (`os2_386_call_guest`):**
   - When WinMM finishes playing a `WAVEHDR` buffer and fires `WOM_DONE` on a native host thread, `waveOut_callback` cannot jump directly to a 32-bit OS/2 function pointer.
   - Instead, it invokes the game's `pmixEvent` callback through `os2_386_call_guest()`, passing `MIX_WRITE_COMPLETE` and the pointer to the completed `MCI_MIX_BUFFER` safely back into the emulated 32-bit LX guest context.

---

## 3. Multimedia File I/O (`mmio.dll`)

`mmio.dll` provides lightweight wrappers for OS/2's RIFF/multimedia file I/O APIs, forwarding calls directly to Wine's `winmm.dll`:

| Ordinal | OS/2 Export | Win32 Backend | Notes |
| :--- | :--- | :--- | :--- |
| `27` | `mmioOpen` | `mmioOpenA` | Opens multimedia streams in read mode (`MMIO_READ`) and returns an `HMMIO` handle. |
| `32` | `mmioClose` | `mmioClose` | Releases the underlying WinMM file handle. |
