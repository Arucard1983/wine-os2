#!/usr/bin/env bash
set -e

# Define Wine prefix (use ~/.wine-os2 if WINEPREFIX is not defined)
export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-os2}"
PREFIX="$WINEPREFIX"
export WINEOS2_HOST_ROOT="${WINEOS2_HOST_ROOT:-/opt/wine-os2}"
WINE_BIN="${WINE_BIN:-$WINEOS2_HOST_ROOT/bin/wine}"
WINESERVER_BIN="${WINESERVER_BIN:-$WINEOS2_HOST_ROOT/bin/wineserver}"
SYSWOW64="$PREFIX/drive_c/windows/syswow64"
OS2_DIR="$PREFIX/drive_c/os2"
OS2_DLL_DIR="$OS2_DIR/dll"
OS2_SYS_DIR="$OS2_DIR/system"
export PATH="$WINEOS2_HOST_ROOT/bin:$PATH"

# DLL list of OS/2 core functions to make symlinks on C:\os2\dll
OS2_CORE_DLLS=(
    "doscalls.dll"
    "kbdcalls.dll"
    "viocalls.dll"
    "moucalls.dll"
    "quecalls.dll"
    "os2sm.dll"
    "msg.dll"
    "helpmgr.dll"
    "sesmgr.dll"
    "nls.dll"
    "mdm.dll"
    "dive.dll"
    "mmio.dll"
    "pmwin.dll"
    "pmshapi.dll"
    "pmgpi.dll"
    "pmgre.dll"
    "pmwp.dll"
    "so32dll.dll"
    "tcp32dll.dll"
)

OS2_EXES=(
    "pmshell.exe"
    "wineos2.exe"
    "rxqueue.exe"
    "rxstack.exe"
    "wpi.exe"
    "rexx.exe"
    "os2help.exe"
    "os2view.exe"
)

echo "Setup OS/2 Subsystem on prefix: $PREFIX"

# 1. Check if the prefix and syswow64 exist
if [ ! -d "$SYSWOW64" ]; then
    echo "Error: Directory $SYSWOW64 not found."
    echo "Execute 'wineboot' first to create the prefix"
    exit 1
fi

# 2. Create historical directories C:\os2 and C:\os2\dll
mkdir -p "$OS2_DLL_DIR" "$OS2_SYS_DIR"

# 3. Create symlinks on C:\os2\*.exe
echo "Creating symlinks for executables in $OS2_DIR..."
for exe in "${OS2_EXES[@]}"; do
    if [ -f "$SYSWOW64/$exe" ]; then
        ln -sf "../windows/syswow64/$exe" "$OS2_DIR/$exe"
        echo "  [OK] C:\\OS2\\$exe"
    else
        echo "  [WARNING] $exe not found in syswow64 (ignored)"
    fi
done

# 4. Create Symlinks on C:\os2\dll -> ../../windows/syswow64/
echo "Linking core DLLs in $OS2_DLL_DIR..."
for dll in "${OS2_CORE_DLLS[@]}"; do
    if [ -f "$SYSWOW64/$dll" ]; then
        ln -sf "../../windows/syswow64/$dll" "$OS2_DLL_DIR/$dll"
        echo "  [OK] $dll"
    else
        echo "  [WARNING] $dll not found in syswow64 (ignored)"
    fi
done

# 5. Adding basic OS/2 Settings to Registry
echo "Injecting Wine-OS/2 Setup keys (OS2.INI, OS2SYS.INI, Environment, Config.Sys) into Wine's Registry..."

"$WINE_BIN" reg add "HKCU\\Software\\Wine\\WineOS2\\OS2.INI" /f >/dev/null
"$WINE_BIN" reg add "HKLM\\Software\\Wine\\WineOS2\\OS2SYS.INI" /f >/dev/null

# Wine-OS/2 Basic Environment
ENV_KEY="HKLM\\Software\\Wine\\WineOS2\\Environment"
"$WINE_BIN" reg add "$ENV_KEY" /v "PATH" /t REG_EXPAND_SZ /d "C:\\OS2;C:\\OS2\\SYSTEM;%PATH%" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "DPATH" /t REG_SZ /d "C:\\OS2;C:\\OS2\\SYSTEM" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "HELP" /t REG_SZ /d "C:\\OS2\\HELP" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "BOOKSHELF" /t REG_SZ /d "C:\\OS2\\BOOK" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "TMP" /t REG_EXPAND_SZ /d "%TEMP%" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "COMSPEC" /t REG_EXPAND_SZ /d "%SystemRoot%\\system32\\cmd.exe" /f >/dev/null
"$WINE_BIN" reg add "$ENV_KEY" /v "WINEOS2_HOST_ROOT" /t REG_SZ /d "$WINEOS2_HOST_ROOT" /f >/dev/null

# Setup of Config.Sys directives
CFGSYS_KEY="HKLM\\Software\\Wine\\WineOS2\\Config.Sys"
"$WINE_BIN" reg add "$CFGSYS_KEY" /v "LIBPATH" /t REG_SZ /d ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM" /f >/dev/null
"$WINE_BIN" reg add "$CFGSYS_KEY" /v "PROTSHELL" /t REG_EXPAND_SZ /d "C:\\OS2\\PMSHELL.EXE C:\\OS2\\OS2.INI C:\\OS2\\OS2SYS.INI %SystemRoot%\\system32\\cmd.exe" /f >/dev/null
"$WINE_BIN" reg add "$CFGSYS_KEY" /v "THREADS" /t REG_DWORD /d 1024 /f >/dev/null
"$WINE_BIN" reg add "$CFGSYS_KEY" /v "MAXWAIT" /t REG_DWORD /d 3 /f >/dev/null

# 6. Global Update PATH of Windows/Wine to include C:\OS2, C:\OS2\DLL and syswow64
echo "Checking global system PATH using Wine's registry..."
WIN_ENV_KEY="HKLM\\System\\CurrentControlSet\\Control\\Session Manager\\Environment"
RAW_LINE=$("$WINE_BIN" reg query "$WIN_ENV_KEY" /v Path 2>/dev/null | tr -d '\r' | grep -i "REG_.*SZ" || true)

CURRENT_PATH=$(printf '%s' "$RAW_LINE" | sed -E 's/^.*REG_(EXPAND_)?SZ[[:space:]]+//')

if [ -z "$CURRENT_PATH" ]; then
    CURRENT_PATH="C:\\windows\\system32;C:\\windows;C:\\windows\\system32\\wbem"
fi

NEW_PATH="$CURRENT_PATH"
UPDATED=0

for dir in "C:\\OS2" "C:\\OS2\\DLL" "C:\\OS2\\SYSTEM" "C:\\windows\\syswow64"; do
    if ! printf ';%s;' "$NEW_PATH" | grep -Fqi ";$dir;"; then
        NEW_PATH="$NEW_PATH;$dir"
        UPDATED=1
    fi
done

if [ "$UPDATED" -eq 1 ]; then
    "$WINE_BIN" reg add "$WIN_ENV_KEY" /v Path /t REG_EXPAND_SZ /d "$NEW_PATH" /f >/dev/null
    echo "  [OK] Global PATH updated"
else
    echo "  [OK] Global PATH already configured"
fi

# Flush registry changes to disk
if [ -x "$WINESERVER_BIN" ]; then
    "$WINESERVER_BIN" -w
fi

echo "Wine-OS/2 Setup Completed!"

