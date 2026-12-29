# Wine (OS/2 Subsystem Fork)

## Introduction

Wine is a program which allows running Microsoft Windows programs (including Windows 3.x, Win32, and Win64 executables) on Unix. It consists of a program loader which loads and executes a Microsoft Windows binary, and a library (called Winelib) that implements Windows API calls using their Unix, X11, or Mac equivalents. The library may also be used for porting Windows code into native Unix executables.

Wine is free software, released under the GNU LGPL; see the file `LICENSE` for details.

---

## Wine-OS2 Introduction

This fork adds support for OS/2 applications, inspired by the historical OS/2 Subsystem for Windows NT. Rather than reinventing the wheel, it uses Wine's own Win32/NTAPI foundation to implement the OS/2 user-space API, storing virtual OS/2 configuration in Wine's Registry instead of `config.sys` or `.ini` files.

OS/2 executables (16-bit NE and 32-bit LX) run through an anchor program (`wineos2.exe`) using a custom 286 Ring 3 emulator and a hybrid 386 emulator. Because it shares Wine's architecture, MDOS and Win-OS/2 support are inherent, allowing OS/2 and Windows programs to interoperate.

### Project Status & Milestones

* **Milestone 1 & 2 (Done):** Core 286/386 emulators and `DOSCALLS` implementation over `NTDLL` *(bugs may occur)*.
* **Milestone 3 (Almost Complete):** Core Console API (`NLS`, `VIOCALLS`, `MOUCALLS`, `KBDCALLS`), including a CP/M emulator for OS/2 1.1.
* **Milestone 4 (In Progress):** Presentation Manager preview built on Wine's `GDI32`, `USER32`, and `KERNEL32`. Basic Hobbes Archive apps run, though crashes are expected.
* **Milestone 5 (Early Stages):** Networking, printing, REXX support, and Multimedia (MMPM/2, DIVE, OpenGL via Wine's DirectX).

> **Note:** For deep technical architecture details, please see the **OS/2 Manual** (`manual/Readme.md`).

---

## Bonus: POSIX Subsystem

This fork also includes a lightweight POSIX subsystem (`posix.exe` and `unixcall.so`) to run host (Linux, macOS, BSD) binaries inside Wine. 

Example inside `wine cmd`:

```cmd
wine posix --keep-wine-env "Z:\usr\bin\ls" -la
```

---

## Quick Start

From the top-level directory of the Wine source (which contains this file), run:

```bash
./configure
make
```

Then either install Wine:

```bash
make install
```

Or run Wine directly from the build directory:

```bash
./wine notepad
```

Run programs as `wine program`. For more information and problem resolution, read the rest of this file, the Wine man page, and [WineHQ](https://winehq.org).

### Quick Start (OS/2)

Please refer to the Quick Start section in the **OS/2 Manual** (`manual/quickstart.md`).

---

## Requirements

To compile and run Wine, you must have one of the following:

* **Linux:** version 2.6.22 or later
* **FreeBSD:** 12.4 or later
* **Solaris x86:** 9 or later
* **NetBSD:** current
* **macOS:** 10.15 or later (`x86_64`), or macOS 27 (`ARM64`)

As Wine requires kernel-level thread support to run, only the operating systems mentioned above are supported.

* **FreeBSD info:** See the [FreeBSD Wine Wiki](https://freebsd.org) for more information.
* **Solaris info:** Build with the GNU toolchain (`gcc`, `gas`, etc.). Recompiling `gcc` or symlinking `cc`, `as`, and `ld` to GNU tools may be necessary.
* **NetBSD info:** Ensure `USER_LDT`, `SYSVSHM`, `SYSVSEM`, and `SYSVMSG` options are enabled in your kernel.
* **macOS info:** Requires Xcode / Command Line Tools or Apple `cctools`.
* **Supported file systems:** Native Unix file systems are recommended. Compatibility issues may occur over Samba or NTFS.
* **Basic requirements:** X11 development headers (`xorg-dev` on Debian, `libX11-devel` on Red Hat), GNU `make`, `flex` (2.5.33+), and `bison`.
* **Optional support libraries:** `./configure` will notify you of missing optional libraries. See [Building Wine](https://winehq.org) for package hints *(32-bit versions are required on 64-bit platforms)*.

---

## Compilation

To build Wine, run:

```bash
./configure
make
```

To see compile configuration options, run:

```bash
./configure --help
```

---

## Setup

Once built, run `make install` *(uninstall any conflicting previous Wine version first via `dpkg -r wine`, `rpm -e wine`, or `make uninstall`)*. You can then run `winecfg` to configure Wine.

---

## Running Programs

You may specify the full path or just the executable filename:

```bash
wine notepad                               # Uses Registry search Path
wine c:\\windows\\notepad.exe              # DOS syntax
wine ~/.wine/drive_c/windows/notepad.exe   # Unix syntax
wine notepad.exe readme.txt                # With parameters
```

### Running OS/2 Programs

Please read the **OS/2 Manual** (`manual/Readme.md`) for usage instructions and environment setup.

---

## Getting More Information

* **WWW:** [WineHQ Official Site](https://winehq.org)
* **FAQ:** [Wine FAQ](https://winehq.org)
* **Wiki:** [Wine Wiki](https://winehq.org)
* **GitLab:** [Wine GitLab Repository](https://winehq.org)
* **Mailing Lists:** [Wine Forums & Lists](https://winehq.org)
* **Bugs (Upstream Wine):** [Wine Bugzilla](https://winehq.org)
* **IRC:** `#WineHQ` on `irc.libera.chat`
