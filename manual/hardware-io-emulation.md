# Hardware I/O Port Emulation (Ring 2 IOPL)

Unlike Microsoft's Windows NT OS/2 Subsystem—which strictly blocked direct hardware port access and terminated Ring 2 (`IOPL`) segments with a General Protection Fault (`Trap 000D` / `SYS3175`)—**Wine-OS/2** provides built-in virtual hardware port emulation inside the 16-bit 80286 execution engine (`wineos2_286cpu.h`).

This allows legacy OS/2 1.x/2.x utilities, terminal programs, hardware diagnostics, and embedded CPU emulators (such as Z80/8080 monitors) that declare `IOPL` privileges in their NE segment flags to execute `IN` and `OUT` instructions (`0xE4`–`0xE7`, `0xEC`–`0xEF`) safely in user space.

---

## Privilege Enforcement (`CPL` vs. `IOPL`)

- When the NE loader maps a segment with the `IOPL` attribute (`DPL = 2`), the 286 CPU context sets `IOPL = 3` in `FLAGS` (`bits 12–13`) while executing inside that segment.
- Standard Ring 3 segments execute with `IOPL = 0`; any attempt to execute `IN`, `OUT`, `INS`, `OUTS`, `CLI`, `STI`, or `LOCK` without `IOPL` privileges triggers a protected-mode `#GP(0)` (`Trap 000D`).

---

## Emulated I/O Port Map

| Port Range | Device | Register / Function | Emulated Behavior |
| :--- | :--- | :--- | :--- |
| **`0x60`** | 8042 Keyboard Controller | Data Register (Read) | Consumes the next key-down event from the Win32 console (`ReadConsoleInputA`) and returns its XT/AT hardware scan code. |
| **`0x64`** | 8042 Keyboard Controller | Status Register (Read) | Switches the console to raw input mode (`ENABLE_LINE_INPUT` disabled) and returns `0x01` (*Output Buffer Full*) when a key event is queued, or `0x00` with a 1 ms yield (`Sleep(1)`) when idle. |
| **`0x3F8`–`0x3FF`**<br>**`0x2F8`–`0x2FF`** | `COM1` / `COM2`<br>(8250/16550 UART) | Serial Ports | • **Data (`+0`)**: Logs transmitted bytes (`[COM1 OUT]` / `[COM2 OUT]`).<br>• **LSR (`+5`, `0x3FD`/`0x2FD`)**: Returns `0x60` (`THRE` + `TEMT`), reporting the transmitter is always ready.<br>• **MSR (`+6`, `0x3FE`/`0x2FE`)**: Returns `0xB0` (`DCD` + `DSR` + `CTS` active). |
| **`0x378`–`0x37A`** | `LPT1`<br>(Parallel Port) | Parallel Printer Interface | • **Data (`0x378`)**: Latches and echoes the last written byte (supporting standard `0xAA`/`0x55` port-detection probes) and logs output (`[LPT1 OUT]`).<br>• **Status (`0x379`)**: Returns `0xDF` (*Not Busy*, *Selected*, *No Paper Out*, *No Error*).<br>• **Control (`0x37A`)**: Latches and returns control bits (default `0x0C`). |
| **`0xFF`** | Diagnostic / Sync Port | Emulator Hypercall / Debug | Logs diagnostic byte/word writes (`[I/O DEB] OUT Implicit: Port 0xFF`) used by legacy OS/2 debuggers and CPU emulators for timing/synchronization. |
| **Other Ports** | Unmapped Bus | Open Bus Read | Returns `0xFF` (8-bit) or `0xFFFF` (16-bit), matching standard ISA/AT open-bus behavior. |

---

## Why This Matters for Legacy OS/2 Software

1. **Direct Keyboard Polling:** Older OS/2 text-mode debuggers and full-screen tools bypass `KBDCALLS` during tight monitor loops and poll `IN AL, 0x64` / `IN AL, 0x60` directly. Without `0x64` returning `0x00` when idle, these applications spin endlessly reading open-bus `0xFF` values.
2. **Serial & Parallel Probing:** Communication utilities and installers frequently probe `COM1`/`COM2` (`0x3FD`/`0x2FD`) and `LPT1` (`0x378`–`0x379`) directly even when `DosDevConfig` reports the devices as present.
3. **16-Bit Boundary Wrap-Around (`0xFFFF`):** Full 64 KB segments (`limit = 0xFFFF`) allocated via `Dos16AllocSeg` include a guard page (`0x11000` bytes) and allow 16-bit memory accesses at offset `0xFFFF`, preventing false `#GP` traps in guest Z80/8080 emulators and memory-mapped ring buffers.
