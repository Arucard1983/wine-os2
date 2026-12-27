# Internal Programs & Native Win32 Utilities

While Wine-OS/2 executes guest 16-bit (`NE`) and 32-bit (`LX`) OS/2 binaries, several core system tools, shells, and interpreters are implemented as **native Win32 (`PE`) executables**.

## Why Native Win32 Binaries?

Building core infrastructure tools as native Win32 binaries avoids circular bootstrapping dependencies and provides direct access to the host Wine/NT kernel:

* **Process & Subsystem Bootstrap:** The executive loader (`wineos2.exe`) and the Presentation Manager shell (`pmshell.exe`) must initialize the virtual LDT/IDT, syscall trampolines, and Win32 message queues *before* any guest OS/2 code can run.
* **Host Integration & IPC:** Inter-process communication services (such as the REXX external data queue daemon) and help viewers integrate cleanly with Win32 pipes, sockets, clipboard, and window management without translation overhead.
* **Reusing Standard Wine Tools:** Standard utilities already provided by Wine—such as **`cmd.exe`**, **`notepad.exe`**, and **`winhlp32.exe` / `help`**—are reused directly whenever generic command-line execution, text editing, or standard Windows help files are sufficient, keeping the Wine-OS/2 codebase focused on OS/2-specific functionality.

---

## Exclusive Wine-OS/2 Programs

The following native Win32 binaries are exclusive to **Wine-OS/2** and provide essential OS/2 subsystem services:

### 1. Core Executive & Shell

| Executable | OS/2 Counterpart | Description |
| :--- | :--- | :--- |
| **`wineos2.exe`** | OS/2 Loader / Kernel | Unified executive loader for 16-bit `NE` and 32-bit `LX`/`LE` binaries. Initializes the virtual `CONFIG.SYS` and `PIB`/`TIB` structures, sets up the 286 interpreter or 386 VEH/trampoline engine, resolves `LIBPATH` DLLs, and manages the `PMSHELL` decoy lifecycle. |
| **`pmshell.exe`** | `C:\OS2\PMSHELL.EXE` | Presentation Manager shell decoy launched automatically by `wineos2.exe` (via a Win32 Job Object) when `PROTSHELL` is configured. Provides the expected background shell presence and window manager context required by PM applications. |

### 2. REXX Interpreter & IPC Services

| Executable | OS/2 Counterpart | Description |
| :--- | :--- | :--- |
| **`rexx.exe`** | `REXX` / `CMD.EXE` REXX | Native command-line interpreter for OS/2 REXX scripts (`.CMD`), bridging script execution with `REXXAPI` and OS/2 environment variables. |
| **`rxqueue.exe`** | `RXQUEUE.EXE` | Command-line filter that reads standard input and pushes lines onto an OS/2 REXX external data queue (`SESSION` or named queues), enabling classic OS/2 pipeline-to-REXX workflows. |
| **`rxstack.exe`** | `RXSTACK.EXE` | Background daemon managing named OS/2 REXX external data queues across processes via native Win32 IPC primitives. |

### 3. Help System & Viewers

| Executable | OS/2 Counterpart | Description |
| :--- | :--- | :--- |
| **`os2help.exe`** | `HELPMSG.EXE` / `HELP` | Command-line OS/2 system message and error lookup utility (e.g., `SYS0002`, `SYS3175`), decoding `.MSG` message files into human-readable explanations and corrective actions. |
| **`os2view.exe`** | `VIEW.EXE` | Graphical viewer for OS/2 binary `.INF` (Information Presentation Facility) and `.HLP` hypertext documentation files. Also invoked automatically by `PMWIN` / `HELPMGR` when an application triggers a `MIS_HELP` menu item or `HM_*` help message. |

### 4. System Utilities

| Executable | OS/2 Counterpart | Description |
| :--- | :--- | :--- |
| **`wip.exe`** | `WIP` (WrapIn Archive) | Installs WrapIn packages directly on Wine-OS/2 subsystem, registering the packages under `HKLM\Software\Wine\WineOS2\WrapIn\Database\<Package Name>\<Package Keys>` |
