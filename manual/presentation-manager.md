# Presentation Manager & Graphics (`PMWIN` / `PMGPI` / `PMSHAPI`)

Wine-OS/2 implements the OS/2 Presentation Manager natively on top of Wine's `USER32` and `GDI32` subsystems, allowing 16-bit and 32-bit OS/2 GUI applications to render as native desktop windows.

---

## 1. Bidirectional Message & Coordinate Translation

OS/2 Presentation Manager differs from Win32 in both **message identifiers** and **screen coordinate geometry**:

* **Inverted Y-Axis:** OS/2 places `(0, 0)` at the **bottom-left** corner of the screen and client windows (increasing upward), whereas Win32 uses the **top-left** corner (increasing downward). `PMWIN` and `PMGPI` convert coordinates dynamically on every window positioning (`WinSetWindowPos`), painting (`WinBeginPaint`, `WinFillRect`), and mouse event.
* **Message Queue Translation (`pmwin_msg.c`):**
  * `WinGetMsg` (16-bit `#65` / 32-bit `#915`) retrieves native Win32 `MSG` structures via `GetMessageA` and translates both message IDs and mouse/keyboard parameters into OS/2 `QMSG` / `QMSG16` structures (e.g., `WM_PAINT` `0x000F` $\rightarrow$ `0x0023`, `WM_COMMAND` `0x0111` $\rightarrow$ `0x0020`, `WM_QUIT` `0x0012` $\rightarrow$ `0x002A`).
  * `WinDispatchMsg` (16-bit `#68` / 32-bit `#912`) converts the `QMSG` back into a Win32 `MSG` and routes it through `DispatchMessageA` into `pm_bridge_wndproc`.

---

## 2. Re-Entrant 16-Bit Window Procedures (`WndProc16`)

When a 16-bit PM application registers a window class via `Win16RegisterClass` (`#3`), its `CS:IP` window procedure pointer is bound to the created Win32 window via window properties (`WineOS2Wp16Sel` / `WineOS2Wp16Off`).

When `pm_bridge_wndproc` receives an event for that window, `pmwin_call_wndproc16` executes the 16-bit callback safely:
1. Saves the active thread's `CPU286_Context` on the host stack (allowing nested re-entrant calls during `WinSendMsg`).
2. Pushes a sentinel return address (`0xFFFF:0xFFFF`) followed by the 14 bytes of Pascal-ordered arguments (`hwnd`, `msg`, `mp1`, `mp2`).
3. Executes 286 instructions until the guest's `RETF 14` pops the sentinel address.
4. Captures the 32-bit `MRESULT` from `DX:AX` and restores the previous 286 CPU context.

---

## 3. Binary Resource Translation

Wine-OS/2 parses binary resources directly from `LX` and `NE` executables without requiring resource recompilation:

* **Dialogs (`RT_DIALOG = 4`):** `WinLoadDlg` and `WinDlgBox` parse `OS2_DLGTEMPLATE` and `OS2_DLGTITEM` structures, map OS/2 control atoms (`WC_BUTTON`, `WC_ENTRYFIELD`, `WC_LISTBOX`, `WC_COMBOBOX`, `WC_SLIDER`, `WC_NOTEBOOK`) to Win32 controls, and invert dialog item Y-coordinates.
* **Menus (`RT_MENU = 4`):** `pmwin_build_hmenu_from_resource` recursively parses `OS2_MENUTEMPLATE_HDR` trees, converts `~` mnemonics to `&`, translates CP850 strings to ANSI, and hooks `MIS_HELP` items to `os2view.exe`.
* **String & Message Tables (`RT_STRING = 5` / `RT_MESSAGE = 6`):** `WinLoadString` (`#781`) and `WinLoadMessage` (`#779`) decode 16-entry resource blocks into null-terminated buffers.
