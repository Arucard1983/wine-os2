# Quick Start Guide

This guide covers building **Wine-OS/2**, initializing a dedicated Wine prefix, installing OS/2 WarpIN packages (`.wpi`), and launching 16-bit (`NE`), 32-bit (`LX`), REXX, and Presentation Manager applications.

---

## 1. Building from Source

From the root of the `wine-os2` source tree:

```bash
./tools/make_makefiles
./configure --prefix=/opt/wine-os2 --enable-archs=i386,x86_64 --with-mingw
make -j\$(nproc)
sudo make install
```

> **Note:** If you add new files or modules to the source tree, stage them with `git add` before running `./tools/make_makefiles` so the build system picks them up.

---

## 2. Initializing the Wine-OS/2 Prefix

Create a dedicated Wine prefix and run the setup script to populate the default `Config.Sys`, `Environment`, and `OS2SYS.INI` Registry hives:

```bash
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine cmd
# Once the command prompt appears, type 'exit' and press Enter
```

Then run the subsystem setup script from the repository root:

```bash
WINEPREFIX=~/.wine-os2 bash ./os2-setup.sh
```

You can inspect or customize `LIBPATH`, `COUNTRY`, `CODEPAGE`, `DEVINFO`, environment variables, and binary `.INI` entries at any time via the Control Panel applet:

```bash
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine control
```

---

## 3. Running OS/2 Applications & Scripts

### 16-bit (`NE`) & 32-bit (`LX`) Executables
Launch any character-mode (VIO) or graphical Presentation Manager (PM) OS/2 executable through the unified executive loader (`wineos2.exe`):

```bash
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine wineos2.exe C:\\OS2\\APPS\\MYAPP.EXE
```

### REXX Scripts (`.cmd`)
Execute OS/2 REXX scripts using the native `rexx.exe` interpreter:

```bash
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine rexx script.cmd
```

### Viewing OS/2 Help & Documentation (`.inf` / `.hlp`)
Open classic OS/2 hypertext manuals with `os2view.exe`, or look up system error codes (e.g., `SYS3175`) with `os2help.exe`:

```bash
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine os2view.exe C:\\OS2\\BOOK\\CMDREF.INF
WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine os2help.exe SYS3175
```

---

## 4. Installing WarpIN Packages (`.wpi`)

Wine-OS/2 includes **`wpi.exe`**, a native Win32 extractor and Registry installer for WarpIN (`.wpi`) archives.

> **Important:** Always specify an explicit target directory when installing a package. If omitted, `wpi.exe` extracts everything into the default fallback directory (`C:\os2\apps\doom`).

Inside a Wine shell (`WINEPREFIX=~/.wine-os2 /opt/wine-os2/bin/wine cmd`), install packages into dedicated subdirectories:

```cmd
wpi -i doom.wpi C:\os2\apps\doom
wpi -i myapp.wpi C:\os2\apps\myapp
```

Once extracted, launch the installed executable with `wineos2.exe`:

```cmd
wineos2 C:\os2\apps\doom\doom.exe
```

---

## 5. Bonus: Running Host POSIX Binaries

Wine-OS/2 also includes `posix.exe` (`unixcall.so`) to invoke native Linux/macOS/BSD binaries directly from inside a Wine session:

```cmd
posix --keep-wine-env "Z:\usr\bin\ls" -la
```
## Appendix A: Current needed git add commands

The following commands may be needed, because the remote git cache likes to be overwritten when the base Wine code in synced.
```
git add include/os2types.h
git add include/wineos2_386cpu.h 
git add include/wineos2_286cpu.h
git add include/wineos2_sys3175.h
git add include/wineos2_msgdb.h
git add dlls/doscalls
git add dlls/kbdcalls
git add dlls/moucalls
git add dlls/viocalls
git add dlls/quecalls
git add dlls/msg
git add dlls/sesmgr
git add dlls/helpmgr
git add dlls/nls
git add dlls/os2sm
git add dlls/wineos2.cpl
git add dlls/pmwin
git add dlls/pmgre
git add dlls/pmgpi
git add dlls/pmshapi
git add dlls/pmwp
git add dlls/mdm
git add dlls/mmio
git add dlls/dive
git add dlls/so32dll
git add dlls/tcp32dll
git add programs/wpi
git add programs/posix
git add programs/rexx
git add programs/rxqueue
git add programs/rxstack 
git add programs/pmshell
git add programs/wineos2
git add programs/os2help
git add programs/os2view
```
