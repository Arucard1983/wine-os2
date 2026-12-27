# Architecture Comparison: Windows NT OS/2 Subsystem vs. Wine-OS/2

Wine-OS/2 draws direct architectural inspiration from Microsoft's **Windows NT OS/2 Subsystem** (`os2ss.exe` / `os2srv.exe`), which allowed Windows NT 3.1 through Windows 2000 to run OS/2 applications alongside Win32 programs. However, because Wine-OS/2 targets modern Wine environments and 32-bit OS/2 Warp applications, its execution model differs in fundamental ways.

---

## 1. Architectural Overview

| Feature / Component | Windows NT OS/2 Subsystem (+ PM Add-On) | Wine-OS/2 |
| :--- | :--- | :--- |
| **Supported Binary Formats** | **16-bit NE only** (OS/2 1.x). 32-bit `LX`/`LE` binaries from OS/2 2.x/Warp were **never supported**. | **Both 16-bit `NE` (OS/2 1.x) and 32-bit `LX`/`LE` (OS/2 2.x/Warp)** via a unified executive loader. |
| **Execution Model** | Native x86 16-bit protected-mode execution using hardware LDT descriptors managed by the NT kernel (`PsSetLdtEntries`). | **Hybrid Engine:** Built-in **286 CPU & LDT/IDT interpreter** for 16-bit `NE` binaries + **Native x86-32 execution** with VEH/syscall trampolines for 32-bit `LX` binaries. |
| **Graphical Support (PM)** | **None out of the box** (character-mode VIO/KBD/MOU only). Required the separate, commercial **Windows NT Add-On Subsystem for Presentation Manager** (licensed from HP/Microsoft, NT 3.1–3.51 only). | **Built-in Presentation Manager (`PMWIN`, `PMGPI`, `PMSHAPI`, `HELPMGR`)** supporting both 16-bit and 32-bit GUI applications natively on top of Wine's `USER32`/`GDI32`. |
| **Subsystem Server Architecture** | Client-server LPC architecture (`os2ss.exe` + `os2srv.exe` + `os2.exe` session manager). | **In-process NT-style subsystem DLLs** (`DOSCALLS`, `PMWIN`, `PMGPI`, `PMSHAPI`, `VIOCALLS`, `KBDCALLS`, `MOUCALLS`, `REXX*`) routed directly to Wine's `NTDLL` and Win32 APIs. |
| **Configuration & `CONFIG.SYS`** | Parsed a pseudo-`CONFIG.SYS` stored inside the NT Registry (`HKLM\SOFTWARE\Microsoft\OS/2 Subsystem for NT\1.0\config.sys`). | Stores structured `CONFIG.SYS` directives, `Environment` variables, `OS2.INI`, `OS2SYS.INI`, and private `.INI` files under `Software\Wine\WineOS2`, managed via a dedicated **Control Panel Applet (`wineos2.cpl`)**. |
| **Compression Support** | Standard uncompressed 16-bit `NE` segments. | Full support for 32-bit `LX` **Iterated Data (`EXEPACK v1`)** and **LZ77/RLE (`EXEPACK v2`)** compressed pages. |
| **REXX & Help Subsystems** | Basic REXX support; lacked native `.INF` hypertext viewing unless third-party tools were installed. | Includes native Win32 tools: **`rexx.exe`**, **`rxqueue.exe`**, **`rxstack.exe`**, **`os2help.exe`**, and a graphical **`os2view.exe`** for `.INF`/`.HLP` files. |

---

## 2. Key Technical Differences

### A. Breaking the 16-Bit Barrier (`NE` + `LX`)
The biggest limitation of the original Windows NT OS/2 Subsystem—and even its Presentation Manager Add-On—was that it remained strictly locked to **OS/2 1.3 (16-bit `NE`)**. Any 32-bit OS/2 2.0 or Warp software (`LX` format) failed immediately with an unsupported executable error.

**Wine-OS/2** bridges both worlds in a single loader (`wineos2.exe`):
* **16-bit `NE` applications** run inside a self-contained 80286 instruction interpreter with a virtualized LDT/IDT, allowing 16-bit segmented code and `WndProc16` callbacks to execute safely even on modern 64-bit hosts/kernels where hardware LDT modification is restricted.
* **32-bit `LX` applications** map directly into flat 32-bit virtual memory with automatic page decompression (`EXEPACK` v1/v2) and dynamic syscall trampolines.

### B. Built-in Presentation Manager vs. The NT PM Add-On
On Windows NT, running graphical OS/2 applications required installing the separate **Presentation Manager Add-On** (which shipped with its own `PMWIN`/`PMGPI` server and display driver hooks, and broke in NT 4.0+).

In **Wine-OS/2**, Presentation Manager support is a first-class citizen:
* **Bidirectional Message & Coordinate Translation:** Translates OS/2 PM messages (`WM_PAINT`, `WM_COMMAND`, `WM_CHAR`, mouse, and timer events) and bottom-left origin coordinates into Win32 top-left coordinates in real time.
* **Re-entrant 16-Bit Window Procedures:** `pmwin_call_wndproc16` saves the active 286 CPU context, pushes Pascal-ordered arguments onto the 16-bit stack, executes the guest window procedure until a sentinel `RETF 14`, and captures the 32-bit `DX:AX` `MRESULT`.
* **Native Resource Parsing:** Directly extracts and converts OS/2 `RT_DIALOG`, `RT_MENU`, `RT_STRING`, and `RT_MESSAGE` resources into native Win32 dialogs, menus, and controls.

### C. Registry-Backed Profiles & Control Panel Integration
While the NT OS/2 Subsystem pioneered storing `CONFIG.SYS` inside the Registry, **Wine-OS/2** extends this model to the entire Presentation Manager profile system (`PMSHAPI`):
* `OS2.INI`, `OS2SYS.INI`, and private application `.INI` files are transparently persisted as `REG_BINARY` and `REG_SZ` values under `Software\Wine\WineOS2`.
* Users can inspect and edit `CONFIG.SYS` directives, environment variables, regional codepages (`COUNTRY`, `CODEPAGE`, `DEVINFO`), and binary `.INI` keys graphically using **`wineos2.cpl`** inside `wine control`. Advanced edition can be done using Wine's Registry Editor, which is useful for private *.ini.
