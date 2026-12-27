# Wine-OS/2 Technical Manual

Welcome to the **Wine-OS/2** documentation. This manual covers building and configuring the subsystem, architectural design, Registry layout, native utilities, and debugging workflows for running 16-bit (`NE`) and 32-bit (`LX`) OS/2 applications under Wine.

---

## Table of Contents

1. **[Quick Start Guide](quickstart.md)**
   * Building Wine-OS/2 from source and initializing a dedicated `~/.wine-os2` prefix (`os2-setup.sh`).
   * Launching 16-bit (`NE`), 32-bit (`LX`), REXX, and Presentation Manager applications.
   * Installing WarpIN packages with **`wpi.exe`** and viewing `.INF`/`.HLP` documentation.

2. **[Architecture Comparison: Windows NT OS/2 Subsystem vs. Wine-OS/2](architecture-comparison.md)**
   * Side-by-side comparison with Microsoft's Windows NT OS/2 Subsystem and the Presentation Manager Add-On.
   * Key architectural differences: 16-bit `NE` + 32-bit `LX` support, built-in PM translation, and Registry-backed `PMSHAPI` profiles.

3. **[Registry Architecture & System Configuration](registry-and-configuration.md)**
   * Wine Registry hierarchy (`Config.Sys`, `Environment`, `OS2.INI`, `OS2SYS.INI`, and private profiles).
   * Supported `CONFIG.SYS` directives, compatibility decoys (`COUNTRY.SYS`, `KEYBOARD.DCP`, `DEVICE=`), and `LIBPATH` isolation.
   * Managing settings via the **Wine-OS/2 Control Panel Applet (`wineos2.cpl`)**.

4. **[Internal Programs & Native Win32 Utilities](internal-programs.md)**
   * Why core utilities are built as native Win32 (`PE`) binaries and how standard Wine tools (`cmd`, `notepad`, `help`) are reused.
   * Reference guide for exclusive Wine-OS/2 executables (`wineos2`, `pmshell`, `rexx`, `rxqueue`, `rxstack`, `os2help`, `os2view`, `wpi`).

5. **Executive Loader & Execution Engines** *(Planned)*
   * Unified `NE` (16-bit segmented LDT + 286 interpreter) and `LX` (32-bit flat + EXEPACK v1/v2 decompression) loader pipeline.
   * Native OS/2 DLL loading (`LIBPATH` resolution) vs. Wine subsystem DLL trampolines.

6. **Presentation Manager & Graphics (`PMWIN` / `PMGPI` / `PMSHAPI`)** *(Planned)*
   * 16-bit and 32-bit message loop bridging (`WinGetMsg`, `WinDispatchMsg`, `WndProc16` reentrancy).
   * Coordinate space conversion (OS/2 bottom-left origin to Win32 top-left origin) and resource loading (`RT_DIALOG`, `RT_MENU`, `RT_STRING`, `RT_MESSAGE`).

7. **Debugging & Crash Diagnostics (`SYS3175` / `WineDbg`)** *(Planned)*
   * Interpreting `SYS3175` access violation dialogs, vectored exception handling, and `WineDbg` stack traces.
   * Identifying missing ordinals via `[LX Auto-Stub]` and `[NE Auto-Stub]` logs.
