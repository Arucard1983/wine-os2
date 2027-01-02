# Workplace Shell & Desktop Integration (`PMWP.DLL`)

Unlike Microsoft's Windows NT OS/2 Subsystem—which lacked a desktop shell and could not run Workplace Shell (WPS) installers—**Wine-OS/2** implements a lightweight, Registry-backed **Workplace Shell (`PMWP.DLL`)** subsystem.

Rather than emulating the full IBM System Object Model (SOM) class hierarchy in memory, Wine-OS/2 bridges OS/2 WPS object management APIs directly to the **Wine Registry** and the host **Linux Desktop Environment (XDG `.desktop` specification)**.

---

## Architecture Overview

When an OS/2 installer or application creates program icons, folders, or links on the OS/2 Desktop (`<WP_DESKTOP>`), `PMWP.DLL` performs a two-stage synchronization:

1. **Registry Persistence (`HKCU\Software\Wine\WineOS2\WPS`):** Stores object metadata, setup strings, and persistent `HOBJECT` handles across sessions without polluting `OS2.INI` or `OS2SYS.INI`.
2. **Host Desktop Integration (`.desktop` Generation):** Translates `WPProgram` objects into executable XDG `.desktop` launchers in the user's Linux Desktop directory, allowing OS/2 applications to be launched directly from the host desktop environment.

```text
OS/2 Installer (32-bit LX)
 │
 ▼  WinCreateObject("WPProgram", "OS/2 PM Bingo", ..., "<WP_DESKTOP>", ...)
PMWP.DLL (Wine-OS/2 Subsystem)
 ├──► HKCU\Software\Wine\WineOS2\WPS\Objects\0x00003002   (Persistent Metadata)
 ├──► HKCU\Software\Wine\WineOS2\WPS\ObjectIDs\<ID>       (Cross-session Lookup)
 └──► ~/Desktop/OS_2 PM Bingo.desktop                     (Native Linux Launcher)
```

---

## Registry Layout

All Workplace Shell state is isolated under `HKEY_CURRENT_USER\Software\Wine\WineOS2\WPS`:

| Registry Path | Value / Type | Description |
| :--- | :--- | :--- |
| `...\WPS` | `NextHObject` (`REG_DWORD`) | Monotonic allocator for persistent `HOBJECT` handles (starting at `0x00003001`). |
| `...\WPS\Objects\0x00003xxx` | `Class` (`REG_SZ`) | WPS class name (e.g., `WPProgram`, `WPFolder`). |
| `...\WPS\Objects\0x00003xxx` | `Title` (`REG_SZ`) | Display title of the object. |
| `...\WPS\Objects\0x00003xxx` | `Location` (`REG_SZ`) | Target container (e.g., `<WP_DESKTOP>` or a custom `<OBJECTID>`). |
| `...\WPS\Objects\0x00003xxx` | `ObjectID` (`REG_SZ`) | Optional unique identifier parsed from `OBJECTID=<...>`. |
| `...\WPS\Objects\0x00003xxx` | `ExeName` (`REG_SZ`) | Target OS/2 executable path (`EXENAME=...`). |
| `...\WPS\Objects\0x00003xxx` | `StartupDir` (`REG_SZ`) | Working directory (`STARTUPDIR=...`). |
| `...\WPS\Objects\0x00003xxx` | `IconFile` (`REG_SZ`) | Path to `.ICO` resource (`ICONFILE=...`). |
| `...\WPS\Objects\0x00003xxx` | `Parameters` (`REG_SZ`) | Command-line arguments (`PARAMETERS=...`). |
| `...\WPS\ObjectIDs` | `<ID>` (`REG_DWORD`) | Maps symbolic `OBJECTID=<...>` names directly to their assigned `HOBJECT`. |

---

## Supported APIs & Ordinals

`PMWP.DLL` exports both standard CDECL entry points and 32-bit LX syscall thunks (`20000 + ordinal`):

| Ordinal | Function | Description |
| :--- | :--- | :--- |
| `#250` | `WinSetObjectData` | Parses incremental setup strings (`KEY=VALUE;...`), updates the Registry entry, and regenerates the Linux `.desktop` launcher. |
| `#251` | `WinDestroyObject` | Removes the object from the Registry, unregisters its `OBJECTID`, and deletes the corresponding `.desktop` file. |
| `#252` | `WinQueryObject` | Resolves a symbolic `<OBJECTID>` into its persistent `HOBJECT` handle. |
| `#281` | `WinCreateObject` | Creates or updates a WPS object (`CO_FAILIFEXISTS`, `CO_REPLACEIFEXISTS`, `CO_UPDATEIFEXISTS`). |

---

## Setup String Translation & Linux `.desktop` Generation

OS/2 installers configure program objects via semicolon-delimited setup strings passed to `WinCreateObject` or `WinSetObjectData`:

```text
EXENAME=C:\BINGO\BINGO.EXE;STARTUPDIR=C:\BINGO;ICONFILE=C:\BINGO\BINGO.ICO;OBJECTID=<PMBINGO>
```

When a `WPProgram` object has a valid `EXENAME`, `PMWP.DLL` resolves the host Linux desktop path via `SHGetFolderPathA(CSIDL_DESKTOPDIRECTORY)`, converts DOS/OS/2 paths to POSIX paths using `winepath -u`, and writes an executable (`chmod 0755`) `.desktop` launcher:

```ini
[Desktop Entry]
Version=1.0
Type=Application
Name=OS/2 PM Bingo
Exec=wine "/path/to/wineos2.exe" "/home/user/.wine-os2/drive_c/BINGO/BINGO.EXE"
Path=/home/user/.wine-os2/drive_c/BINGO
Icon=/home/user/.wine-os2/drive_c/BINGO/BINGO.ICO
Terminal=false
Categories=Game;Emulator;
```

### Handling Two-Step Installers

Many OS/2 installers first instantiate an empty `WPProgram` object with `WinCreateObject` (receiving an `HOBJECT`) and subsequently populate its executable path and working directory via `WinSetObjectData`. Because `PMWP.DLL` persists object state on creation and triggers `.desktop` synchronization on every update, both single-step and two-step installers produce ready-to-run desktop shortcuts seamlessly.
