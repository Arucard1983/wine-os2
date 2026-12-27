# Registry Architecture & System Configuration

Wine-OS/2 does not rely on physical `CONFIG.SYS`, `OS2.INI`, or `OS2SYS.INI` files scattered across the virtual drive. Instead, inspired by the **Windows NT OS/2 Subsystem** architecture, all system configuration directives, environment blocks, and Presentation Manager binary profiles are stored natively inside the **Wine Registry** and managed through the **Wine-OS/2 Control Panel Applet (`wineos2.cpl`)**.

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
| `HKCU\Software\Wine\WineOS2\WrapIn\Database\<Package>` | `DATBAS_C.INI` | WrapIn Database managed by Wine-OS/2 `WIP.EXE` program. |

> **64-bit / WoW64 Note:** All Wine-OS/2 subsystems access these keys using `KEY_WOW64_64KEY` so that 32-bit and 64-bit Wine prefixes share a unified configuration view.

---

## 2. Virtual `CONFIG.SYS` Directives (`HKLM\...\Config.Sys`)

During process bootstrap (`wineos2_setup_lx_environment`), the executive loader reads `HKLM\Software\Wine\WineOS2\Config.Sys` and populates the internal `OS2_CONFIG_SYS` structure.

### Supported Directives

| Directive | Registry Type | Default Value | Description & Subsystem Behavior |
| :--- | :--- | :--- | :--- |
| **`OS2Version`** | `REG_SZ` (Hex) | `"0000140A"` | Reported OS/2 version (`0x140A` = OS/2 2.10; 16-bit apps receive swapped major/minor `0x0A14`). |
| **`OS2MachineMode`** | `REG_DWORD` | `1` | Processor operating mode returned by `DosGetMachineMode` (`1` = Protected Mode). |
| **`LIBPATH`** | `REG_SZ` | `".;C:\OS2\DLL;C:\OS2\SYSTEM"` | Search order for 16-bit (`NE`) and 32-bit (`LX`) OS/2 DLLs. **Never** exported into the `SET` environment block, matching real OS/2 behavior. |
| **`PROTSHELL`** | `REG_EXPAND_SZ` | `"C:\OS2\PMSHELL.EXE"` | Defines the Presentation Manager shell decoy launched by the executive loader. |
| **`RUNWORKPLACE`** | `REG_EXPAND_SZ` | `"C:\OS2\PMSHELL.EXE"` | Workplace Shell executable path stored for compatibility queries. |
| **`THREADS`** | `REG_DWORD` | `1024` | Maximum concurrent threads per process. |
| **`MAXWAIT`** | `REG_DWORD` | `3` | Dynamic priority boost threshold in seconds (returned by `DosQuerySysInfo` `QSV_MAX_WAIT`). |
| **`VIRTUALADDRESSLIMIT`** | `REG_DWORD` | `512` | Maximum private virtual address space in MB (returned by `DosQuerySysInfo` `QSV_MAXPRMEM`). |
| **`IOPL`** | `REG_SZ` | `"NO"` | Controls DPL 2 I/O privilege segments in 16-bit NE binaries (`"YES"` or `"1"` grants `IOPL=3`). |
| **`PROTECTONLY`** | `REG_SZ` | `"YES"` | Compatibility flag indicating Protected Mode-only execution (`"YES"`/`"1"` or `"NO"`/`"0"`). |
| **`COUNTRY`** | `REG_SZ` | `"001,C:\OS2\SYSTEM\COUNTRY.SYS"` | Format: `<country_code>,<decoy_path>`. The numeric country code (e.g., `001` = US, `351` = Portugal) is used by `DosQueryCtryInfo`. The `.SYS` file path is a compatibility decoy and does not need to exist on disk. |
| **`CODEPAGE`** | `REG_SZ` | `"850,437"` | Format: `<primary>,<secondary>`. Sets the active and prepared codepages returned by `DosQueryCp` / `Dos16GetCp`. |
| **`DEVINFO`** | `REG_SZ` | `"KBD,US,C:\OS2\KEYBOARD.DCP"` | Format: `KBD,<layout>,<decoy_dcp>`. Configures the keyboard layout identifier (`US`, `PO`, etc.). The `.DCP` file path is a compatibility decoy and does not need to exist on disk. |
| **`DEVICE`** | `REG_SZ` | `"C:\OS2\BOOT\TESTCFG.SYS"` | Accepts `DEVICE` (or `DEVICE1`, `DEVICE2`, ...) as dummy driver stubs. Always succeeds without requiring physical `.SYS` drivers. |

---

## 3. Environment Block (`HKLM\...\Environment`)

Values under `HKLM\Software\Wine\WineOS2\Environment` are enumerated at startup, expanded if stored as `REG_EXPAND_SZ`, and merged with the host Wine process environment before building the flat OS/2 environment block (`VAR=VALUE\0...\0\0`):

* **`PATH`**, **`DPATH`**, and **`COMSPEC`** are automatically synthesized with safe defaults (`C:\OS2;C:\OS2\SYSTEM`) if omitted from the Registry.
* **`LIBPATH`** is explicitly filtered out if accidentally placed under `Environment` and redirected to `OS2_CONFIG_SYS.libpath`, preventing legacy OS/2 apps from seeing `LIBPATH` in `DosScanEnv` or `getenv()`.
* For **16-bit NE applications**, the loader builds a dedicated 64 KB LDT data segment (`0x0193`) containing `[Environment\0\0][ProgName\0Args\0\0]`, exposed via `AX:BX` at entry and `Dos16GetEnv` (`#91`).

---

## 4. Binary `.INI` Profiles (`PMSHAPI` Storage)

Presentation Manager applications store configuration data using the `Prf*` API family (`PrfOpenProfile`, `PrfQueryProfileData`, `PrfWriteProfileData`, `PrfQueryProfileString`, etc.) provided by `PMSHAPI.DLL`.

### How Profiles Map to the Registry

1. **System Profiles (`OS2.INI` & `OS2SYS.INI`)**
   * `HINI_USERPROFILE` (`OS2.INI`) maps to `HKCU\Software\Wine\WineOS2\OS2.INI`.
   * `HINI_SYSTEMPROFILE` (`OS2SYS.INI`) maps to `HKLM\Software\Wine\WineOS2\OS2SYS.INI`.
   * Application and key pairs are stored as `<AppName>\<KeyName>` using `REG_BINARY` (for arbitrary binary structs, window coordinates, and calibration data) or `REG_SZ` (for null-terminated strings).

2. **Private Application Profiles (`<APPNAME>.INI`)**
   * When an OS/2 program calls `PrfOpenProfile(hab, "CPUDRIVE.INI")` (with or without a full directory path), `PMSHAPI` strips the directory and extension, normalizes the filename, and maps it to:
     ```text
     HKCU\Software\Wine\WineOS2\Profiles\CPUDRIVE.INI
     ```
   * All binary buffers written via `PrfWriteProfileData` are persisted directly as `REG_BINARY` values under that subkey, surviving across Wine sessions without creating binary `.INI` files in the working directory.

---

## 5. Control Panel Applet (`wineos2.cpl`)

You can inspect and modify all Registry settings graphically by running `wine control` (or `rundll32.exe shell32.dll,Control_RunDLL wineos2.cpl`):

* **OS/2 System:** Configure `OS2Version`, `OS2MachineMode`, `THREADS`, `MAXWAIT`, `VIRTUALADDRESSLIMIT`, `IOPL`, `PROTECTONLY`, `LIBPATH`, and `PROTSHELL`.
* **Environment:** Edit `PATH`, `DPATH`, `HELP`, `BOOKSHELF`, and `TMP`.
* **Regional:** Configure `COUNTRY`, `CODEPAGE`, `DEVINFO` (keyboard layout), and virtual `DEVICE` stubs.
* **OS/2 INI & Extra:** Live Registry inspector to view, add, update, or delete keys across `OS2.INI`, `OS2SYS.INI`, `Config.Sys`, and `Environment`.
