# Registry Architecture & System Configuration

Wine-OS/2 does not rely on physical `CONFIG.SYS`, `OS2.INI`, or `OS2SYS.INI` files scattered across the virtual drive. Instead, inspired by the Windows NT OS/2 Subsystem architecture, all system configuration directives, environment blocks, and Presentation Manager binary profiles are stored natively inside the Wine Registry and managed through the Wine-OS/2 Control Panel Applet (`wineos2.cpl`).

---

## 1. Registry Layout Overview

All Wine-OS/2 configuration keys reside under the `Software\Wine\WineOS2` namespace across `HKEY_LOCAL_MACHINE` (system-wide settings) and `HKEY_CURRENT_USER` (per-user profiles).

| Registry Path | OS/2 Equivalent | Purpose |
| :--- | :--- | :--- |
| `HKLM\Software\Wine\WineOS2\Config.Sys` | `C:\CONFIG.SYS` | Kernel parameters, `LIBPATH`, shell, regional settings, and virtual device stubs. |
| `HKLM\Software\Wine\WineOS2\Environment` | `SET VAR=VALUE` | Process environment variables merged into the OS/2 Process Information Block (PIB). |
| `HKLM\Software\Wine\WineOS2\OS2SYS.INI` | `C:\OS2\OS2SYS.INI` | System-wide Presentation Manager profile (`HINI_SYSTEMPROFILE`). |
| `HKCU\Software\Wine\WineOS2\OS2.INI` | `C:\OS2\OS2.INI` | Per-user Presentation Manager profile (`HINI_USERPROFILE`). |
| `HKCU\Software\Wine\WineOS2\Profiles\<AppName>` | `<APPNAME>.INI` | Private binary `.INI` profiles created via `PrfOpenProfile()`. |
| `HKCU\Software\Wine\WineOS2\WarpIn\Database\<Package>` | `DATBAS_C.INI` | WarpIN package database managed by the Wine-OS/2 `wpi.exe` installer. |

> **64-bit / WoW64 Note:** All Wine-OS/2 subsystems access these keys using `KEY_WOW64_64KEY` so that 32-bit and 64-bit Wine prefixes share a unified configuration view.

---

## 2. Virtual `CONFIG.SYS` Directives (`HKLM\...\Config.Sys`)

During process bootstrap (`wineos2_setup_lx_environment`), the executive loader reads `HKLM\Software\Wine\WineOS2\Config.Sys` and populates the internal `OS2_CONFIG_SYS` structure.

### Core Kernel & Execution Directives

| Directive | Registry Type | Default Value | Description & Subsystem Behavior |
| :--- | :--- | :--- | :--- |
| `OS2Version` | `REG_SZ` (Hex) | `"0000140A"` | Reported OS/2 version (`0x140A` = OS/2 2.10; 16-bit apps receive swapped major/minor `0x0A14`). |
| `OS2MachineMode` | `REG_SZ` / `DWORD` | `"1"` | Processor operating mode returned by `DosGetMachineMode` (`1` = Protected Mode Ring 3). |
| `LIBPATH` | `REG_SZ` | `".;C:\OS2\DLL;C:\OS2\SYSTEM"` | Search order for 16-bit (NE) and 32-bit (LX) OS/2 DLLs. Never exported into the `SET` environment block, matching real OS/2 behavior. |
| `PROTSHELL` | `REG_EXPAND_SZ` | `"C:\OS2\PMSHELL.EXE C:\OS2\OS2.INI C:\OS2\OS2SYS.INI %SystemRoot%\system32\cmd.exe"` | Defines the Presentation Manager shell and default command processor arguments launched by the executive loader. |
| `RUNWORKPLACE` | `REG_EXPAND_SZ` | `"C:\OS2\PMSHELL.EXE"` | Workplace Shell executable path stored for compatibility queries. |
| `THREADS` | `REG_DWORD` | `1024` | Maximum concurrent threads per process. |
| `MAXWAIT` | `REG_DWORD` | `3` | Dynamic priority boost threshold in seconds (returned by `DosQuerySysInfo` `QSV_MAX_WAIT`). |
| `VIRTUALADDRESSLIMIT` | `REG_DWORD` | `512` | Maximum private virtual address space in MB (returned by `DosQuerySysInfo` `QSV_MAXPRMEM`). |
| `IOPL` | `REG_SZ` | `"YES"` | Controls Ring 2 (DPL 2) I/O privilege segments in 16-bit NE binaries (`"YES"` or `"1"` enables direct I/O port emulation). |
| `PROTECTONLY` | `REG_SZ` | `"YES"` | Compatibility flag indicating Protected Mode-only execution (`"YES"`/`"1"` or `"NO"`/`"0"`). |

---

## 3. Environment Block (`HKLM\...\Environment`)

Values under `HKLM\Software\Wine\WineOS2\Environment` are enumerated at startup, expanded if stored as `REG_EXPAND_SZ`, and merged with the host Wine process environment before building the flat OS/2 environment block (`VAR=VALUE\0...\0\0`).

### Default Subsystem Environment Variables

| Variable | Default Value | Description & Subsystem Behavior |
| :--- | :--- | :--- |
| `PATH` | `"C:\OS2;C:\OS2\SYSTEM;%PATH%"` | Executable search path prepended to the host Wine `%PATH%`. |
| `DPATH` | `"C:\OS2;C:\OS2\SYSTEM"` | Data file search path used by legacy OS/2 applications and `DosSearchPath`. |
| `HELP` | `"C:\OS2\HELP"` | Search directory for `.HLP` panel help files used by `HELPMGR` and `os2help.exe`. |
| `BOOKSHELF` | `"C:\OS2\BOOK"` | Search directory for `.INF` online documentation books used by `os2view.exe`. |
| `TMP` | `"%TEMP%"` | Temporary working directory mapped to the active Wine `%TEMP%` folder. |
| `COMSPEC` | `"C:\windows\system32\cmd.exe"` | Automatically synthesized if omitted so `DosExecPgm` shell invocations resolve properly. |

### Environment Processing Rules

* **Safe Synthesis:** `PATH`, `DPATH`, and `COMSPEC` are automatically synthesized with safe defaults if omitted from the Registry.
* **`LIBPATH` Isolation:** `LIBPATH` is explicitly filtered out if accidentally placed under `Environment` and redirected to `OS2_CONFIG_SYS.libpath`, preventing legacy OS/2 apps from seeing `LIBPATH` in `DosScanEnv` or `getenv()`.
* **16-Bit NE Segment Layout:** For 16-bit NE applications, the loader builds a dedicated 64 KB LDT data segment (`0x0193`) containing `[Environment\0\0][ProgName\0Args\0\0]`, exposed via `AX:BX` at entry and `Dos16GetEnv` (`#91`).

---

## 4. Regional Settings & Compatibility Decoys

Classic OS/2 applications frequently query locale formatting, codepage tables, and device driver strings directly from `CONFIG.SYS` or via `NLS` / `DOSCALLS` APIs. Wine-OS/2 implements dedicated regional directives alongside virtual file decoys so legacy installers and utilities work without requiring IBM binary data files on disk.

### Regional & Virtual Device Directives

| Directive | Registry Type | Default Value | Format & Runtime Behavior |
| :--- | :--- | :--- | :--- |
| `COUNTRY` | `REG_SZ` | `"001,C:\OS2\SYSTEM\COUNTRY.SYS"` | **Format:** `<country_code>,<decoy_path>`<br>Sets the active country code (e.g., `001` = US, `351` = Portugal, `044` = UK, `049` = Germany). Used by `DosQueryCtryInfo` / `Dos16GetCtryInfo` and `NLS` APIs to populate `COUNTRYINFO` (date/time format, currency symbol, decimal/thousands separators, and case-mapping tables). |
| `CODEPAGE` | `REG_SZ` | `"850,437"` | **Format:** `<primary>,<secondary>`<br>Defines the active primary and prepared secondary OEM codepages (e.g., `850` Multilingual Latin-1, `437` US, `860` Portuguese). Returned by `DosQueryCp` / `Dos16GetCp` and honored by `DosSetProcessCp` and `VIOCALLS` (`VioGetCp` / `VioSetCp`). |
| `DEVINFO` | `REG_SZ` | `"KBD,US,C:\OS2\KEYBOARD.DCP"` | **Format:** `KBD,<layout>,<decoy_dcp>`<br>Configures the logical keyboard layout identifier (`US`, `PO`, `GR`, `FR`, etc.) exposed to `KBDCALLS` and `DosQuerySysInfo` queries while delegating physical keystroke translation to the host Wine X11/Wayland/macOS driver. |
| `DEVICE` | `REG_SZ` | `"C:\OS2\BOOT\TESTCFG.SYS"` | **Format:** `<driver_path>` (also supports `DEVICE1`, `DEVICE2`, ...)<br>Registers dummy kernel driver stubs. Legacy installers or hardware diagnostic tools checking for base OS/2 drivers (such as `TESTCFG.SYS` or `APM.SYS`) receive a successful status without loading 16-bit ring-0 drivers. |

### How Compatibility Decoys Work

* **No Physical `.SYS` or `.DCP` Required:** Paths such as `C:\OS2\SYSTEM\COUNTRY.SYS` and `C:\OS2\KEYBOARD.DCP` act as compatibility decoys. Applications or installers that parse `CONFIG.SYS` entries or verify expected path strings see valid OS/2 system paths, while Wine-OS/2 synthesizes all locale tables and codepage conversions natively in user space.
* **Host Locale Integration:** When `COUNTRY` or `CODEPAGE` is customized via `wineos2.cpl`, both 16-bit (`NLS.DLL` / `DOSCALLS`) and 32-bit (`DOSCALLS` / `VIOCALLS`) APIs immediately reflect the configured locale settings for newly spawned OS/2 processes.

---

## 5. Binary `.INI` Profiles (`PMSHAPI` Storage)

Presentation Manager applications store configuration data using the `Prf*` API family (`PrfOpenProfile`, `PrfQueryProfileData`, `PrfWriteProfileData`, `PrfQueryProfileString`, etc.) provided by `PMSHAPI.DLL`.

### How Profiles Map to the Registry

* **System Profiles (`OS2.INI` & `OS2SYS.INI`):**
  * `HINI_USERPROFILE` (`OS2.INI`) maps to `HKCU\Software\Wine\WineOS2\OS2.INI`.
  * `HINI_SYSTEMPROFILE` (`OS2SYS.INI`) maps to `HKLM\Software\Wine\WineOS2\OS2SYS.INI`.
  * Application and key pairs are stored as `<AppName>\<KeyName>` using `REG_BINARY` (for arbitrary binary structs, window coordinates, and calibration data) or `REG_SZ` (for null-terminated strings).
* **Private Application Profiles (`<APPNAME>.INI`):**
  * When an OS/2 program calls, for example, `PrfOpenProfile(hab, "CPUDRIVE.INI")` (with or without a full directory path), `PMSHAPI` strips the directory and extension, normalizes the filename, and maps it to:
    ```text
    HKCU\Software\Wine\WineOS2\Profiles\CPUDRIVE.INI
    ```
  * All binary buffers written via `PrfWriteProfileData` are persisted directly as `REG_BINARY` values under that subkey, surviving across Wine sessions without creating loose binary `.INI` files in the working directory.

---

## 6. Control Panel Applet (`wineos2.cpl`)

You can inspect and modify all Registry settings graphically by running `wine control` (or `rundll32.exe shell32.dll,Control_RunDLL wineos2.cpl`).

The applet organizes configuration into four tabs, plus a quick-access **`Launch winecfg (Drives)...`** button at the bottom to manage drive mappings:

1. **OS/2 System:** Configure `OS2Version`, `OS2MachineMode`, `THREADS`, `MAXWAIT`, `VIRTUALADDRESSLIMIT`, `IOPL`, `PROTECTONLY`, `LIBPATH`, and `PROTSHELL`.
2. **Environment:** Edit `PATH`, `DPATH`, `HELP`, `BOOKSHELF`, and `TMP` *(changes apply to newly launched OS/2 processes)*.
3. 3. Regional: Configure COUNTRY (code and .SYS decoy path), CODEPAGE (primary and secondary), DEVINFO (keyboard layout and .DCP decoy), and virtual DEVICE stubs.
4. OS/2 INI & Extra: Live Registry inspector with a hive selector dropdown (Config.Sys, Environment, OS2.INI, OS2SYS.INI) to view, refresh, add, update, or delete keys directly.
