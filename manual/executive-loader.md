# Executive Loader & Execution Engines

The core of Wine-OS/2 is **`wineos2.exe`**, a unified executive loader that inspects extended MZ headers (`e_lfanew`) and dispatches binaries to either the **16-bit `NE` (New Executable)** engine or the **32-bit `LX`/`LE` (Linear Executable)** engine.

---

## 1. Unified Bootstrap Pipeline

When `wineos2.exe <target.exe>` starts, it performs four initialization steps before executing guest instructions:

1. **Registry & Environment Setup (`wineos2_setup_lx_environment`):** Reads `HKLM\Software\Wine\WineOS2\Config.Sys` and `Environment`, merges host Wine variables, filters out `LIBPATH` from the `SET` block, and constructs the flat 32-bit **Process Information Block (`OS2_PIB`)**.
2. **Shell Decoy Startup (`wineos2_start_protshell_decoy`):** Launches `pmshell.exe` inside a Win32 Job Object (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) so Presentation Manager applications detect an active shell process that automatically terminates when `wineos2.exe` exits.
3. **Header Detection:** Reads the signature at `e_lfanew` (`"NE"` for OS/2 1.x vs. `"LX"`/`"LE"` for OS/2 2.x/Warp).
4. **Dynamic Module Resolution (`wineos2_load_os2_module`):** Scans directories in `g_os2_config_sys.libpath` in strict order, inspecting each `.DLL` header to load either native OS/2 subroutine DLLs (`NE`/`LX` mapped into process memory with handles `>= 0x80000000`) or Wine subsystem DLLs (`PE` modules like `DOSCALLS.DLL`, `PMWIN.DLL`, `PMGPI.DLL`, and `PMSHAPI.DLL`).

---

## 2. 16-Bit `NE` Execution Engine (OS/2 1.x)

Modern 64-bit operating systems restrict or disable hardware LDT manipulation (`modify_ldt` / `PsSetLdtEntries`). Wine-OS/2 solves this cleanly using a self-contained **80286 Ring-3 instruction interpreter** paired with a software **Local Descriptor Table (`virtual_ldt[8192]`)** and **Interrupt Descriptor Table (`virtual_idt[256]`)**.

### LDT Memory & CallGate Layout

| LDT Index Range | Selector Range | Usage |
| :--- | :--- | :--- |
| `0 .. 15` | `0x0007 .. 0x007F` | Soft-blocked Real Mode RAM compatibility region (zeroed read-only blocks). |
| `16 .. 49` | `0x0087 .. 0x018F` | Application `NE` code/data segments and dynamic `Dos16AllocSeg` allocations. |
| `50` | `0x0193` | Dedicated 64 KB Environment & Command Line segment (`[Env\0\0][Prog\0Args\0\0]`). |
| `100 .. 499` | `0x0327 .. 0x0F9F` | Segments belonging to native 16-bit `NE` subroutine DLLs. |
| `500 .. 8191` | `0x0FA7 .. 0xFFFF` | **CallGates** mapping `(ModuleName, Ordinal)` directly to C thunks in subsystem DLLs. |

### Preemptive 16-Bit Multithreading
Unlike cooperative Win16 environments, OS/2 1.x supported true preemptive multithreading (`Dos16CreateThread` `#145`). In Wine-OS/2:
* Each 16-bit thread spawns a native NT kernel thread via `RtlCreateUserThread`.
* Each thread runs its own isolated `CPU286_Context` instance on the host scheduler, achieving genuine preemptive multitasking alongside RAM semaphores (`Dos16SemRequest`, `Dos16SemWait`, `Dos16SemClear`).

---

## 3. 32-Bit `LX` Execution Engine (OS/2 2.x / Warp)

32-bit OS/2 applications run natively on the host x86-32 CPU using `NtContinue` rather than instruction-by-instruction emulation.

### Page Decompression (`lx_paging.c`)
During object mapping (`lx_process_object_pages`), Wine-OS/2 decodes all standard OS/2 `LX` page types:
* **`LX_PAGE_VALID` (`0x0000`):** Raw uncompressed page data.
* **`LX_PAGE_ITERATED` (`0x0001`):** Run-length iterated data (`EXEPACK v1`).
* **`LX_PAGE_ZEROED` (`0x0003`):** Zero-initialized `.bss` pages.
* **`LX_PAGE_COMPRESSED` (`0x0005`):** IBM/Watcom `EXEPACK v2` hybrid RLE + LZ77 compressed streams.

### Syscall Trampolines & Thread Context
* **Import Fixups:** Every imported ordinal or symbol (`DOSCALLS`, `PMWIN`, `PMGPI`, etc.) is patched during `wineos2_resolve_lx_fixups` to point either directly to a native OS/2 DLL export or to a generated **32-bit syscall trampoline** (`virtual_syscall32`).
* **Thread Information Block (`OS2_TIB`):** Each thread receives a valid OS/2 `TIB` and `PIB` synchronized with the Win32 `TEB` stack bounds so Structured Exception Handling (SEH) and `DosGetInfoBlocks` (`#312`) work seamlessly.
