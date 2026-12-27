# Debugging & Crash Diagnostics (`SYS3175` / `WineDbg`)

When a 32-bit or 16-bit OS/2 application encounters an unhandled fault or invokes an unimplemented API ordinal, Wine-OS/2 provides built-in diagnostic tracing and classic OS/2 crash reporting.

---

## 1. The `SYS3175` Exception Dialog & `WineDbg`

In real OS/2 Warp, an unhandled memory access violation (`EXCEPTION_ACCESS_VIOLATION` / `0xC0000005`) displays a **SYS3175** pop-up error.

Wine-OS/2 installs a Vectored Exception Handler (`os2_386_vectored_handler`) that catches guest faults in 32-bit `LX` processes:
* Displays a native **`SYS3175`** crash dialog showing the faulting `EIP`, exception code, and memory address before handing control over to **`WineDbg`** for full register dumps and stack backtraces.
* When filing or analyzing a bug report, capture both the terminal trace leading up to the crash and the `WineDbg` backtrace.

---

## 2. Tracing Missing Ordinals (`Auto-Stub`)

Whenever an OS/2 executable or DLL imports an ordinal that has not yet been implemented in Wine-OS/2, the loader automatically binds a safe fallback stub instead of failing to load:

* **32-bit `LX` imports:**
  ```text
  [LX Auto-Stub] Registering missing syscall: PMWIN.DLL Ordinal #909
  [OS/2 32-bit STUB] Unimplemented API called! Returning 0.
  ```
* **16-bit `NE` imports:**
  ```text
  [NE Auto-Stub] Registering missing 16-bit syscall: PMGPI.DLL Ordinal #120
  [OS/2 16-bit STUB] Unimplemented CallGate invoked at CS:IP = 0FA7:0000! Returning 0.
  ```

### How to Identify the Missing Function
1. Note the module name (`PMWIN.DLL`, `PMGPI.DLL`, `DOSCALLS.DLL`, etc.) and the **ordinal number** printed in the `[LX Auto-Stub]` or `[NE Auto-Stub]` log right before a crash or misbehavior.
2. Look up the ordinal in the OS/2 Warp Toolkit `.DEF`/`.H` headers or `os2free` ordinal tables to verify its exact C signature and calling convention (`_System` for 32-bit `LX`, `APIENTRY` / `Pascal` with exact stack byte count for 16-bit `NE`).
3. Implement the core function, register it in the module's `DllMain` (sorted by ordinal), and add it to the corresponding `.spec` file.

---

## 3. Common Troubleshooting Tips

* **Application exits silently after `WinCreateStdWindow` / `WinCreateWindow`:** Check the log for `PMWIN` `AUTO_STUB` calls returning `0` (such as missing resource loaders or window creation flags) or `WinAlarm` (`#701`).
* **16-bit application hangs inside `Win16GetMsg` (`#65`):** Verify that the window class was registered with `Win16RegisterClass` (`#3`) and that the client `HWND` has valid `WineOS2Wp16Sel` and `WineOS2Wp16Off` properties attached.
* **DLL not found (`ERROR_FILE_NOT_FOUND`):** Open `wine control` $\rightarrow$ **Wine-OS/2** $\rightarrow$ **OS/2 System** and ensure the directory containing the required OS/2 `.DLL` is listed in `LIBPATH`.
