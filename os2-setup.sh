#!/usr/bin/env bash
set -e

# Define Wine prefix (use ~/.wine-os2 if WINEPREFIX is not defined)
export WINEPREFIX="${WINEPREFIX:-$HOME/.wine-os2}"
PREFIX="$WINEPREFIX"
export WINEOS2_HOST_ROOT="${WINEOS2_HOST_ROOT:-/opt/wine-os2}"
WINE_BIN="${WINE_BIN:-$WINEOS2_HOST_ROOT/bin/wine}"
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
    "msg.dll"
    "sesmgr.dll"
    "nls.dll"
)

OS2_EXES=(
"pmshell.exe" 
 "wineos2.exe"
 "rxqueue.exe"
 "rxstack.exe"
 )
echo "Setup OS/2 Subsystem on prefix: $PREFIX"

# 1. Check the if the prefix and syswow64 exists
if [ ! -d "$SYSWOW64" ]; then
    echo "Error: Directory $SYSWOW64 not found."
    echo "Execute 'wineboot' first to create the prefix"
    exit 1
fi

# 2. Create historical directories C:\os2 e C:\os2\dll
mkdir -p "$OS2_DLL_DIR" "$OS2_SYS_DIR"

# 3. Create symlink on pmshell.exe on C:\os2\pmshell.exe
echo "Creating symlinks on executables $OS2_DIR..."
for exe in "${OS2_EXES[@]}"; do
    if [ -f "$SYSWOW64/$exe" ]; then
        ln -sf "../windows/syswow64/$exe" "$OS2_DIR/$exe"
        echo "  [OK] C:\\OS2\\$exe"
    else
        echo "  [WARNING] $exe not found on syswow64 (ignored)"
    fi
done

# 4. Create Symlinks on C:\os2\dll -> ../../windows/syswow64/
echo "Searching $OS2_DLL_DIR..."
for dll in "${OS2_CORE_DLLS[@]}"; do
    if [ -f "$SYSWOW64/$dll" ]; then
        ln -sf "../../windows/syswow64/$dll" "$OS2_DLL_DIR/$dll"
        echo "  [OK] $dll"
    else
        echo "  [WARNING] $dll not found on syswow64 (Ignoring)"
    fi
done

# 5. Adding on Registry the basic OS/2 Settings
echo "Injecting Wine-OS/2 Setup files (OS2.INI, OS2SYS.INI, Environment, Config.Sys) on Wine's Registy..."

# Basic keys (0x00000010 = FLG_ADDREG_KEYONLY)
wine reg add "HKCU\\Software\\Wine\\WineOS2\\OS2.INI" /f >/dev/null
wine reg add "HKLM\\Software\\Wine\\WineOS2\\OS2SYS.INI" /f >/dev/null

# Wine-OS/2 Masic Environement
# Note: 0x00020000 = REG_EXPAND_SZ | 0x00000000 = REG_SZ
ENV_KEY="HKLM\\Software\\Wine\\WineOS2\\Environment"
wine reg add "$ENV_KEY" /v "PATH" /t REG_EXPAND_SZ /d "C:\\OS2;C:\\OS2\\SYSTEM;%PATH%" /f >/dev/null
wine reg add "$ENV_KEY" /v "DPATH" /t REG_SZ /d "C:\\OS2;C:\\OS2\\SYSTEM" /f >/dev/null
wine reg add "$ENV_KEY" /v "LIBPATH" /t REG_SZ /d ".;C:\\OS2\\DLL;C:\\OS2\\SYSTEM" /f >/dev/null
wine reg add "$ENV_KEY" /v "COMSPEC" /t REG_EXPAND_SZ /d "%SystemRoot%\\system32\\cmd.exe" /f >/dev/null
wine reg add "$ENV_KEY" /v "WINEOS2_HOST_ROOT" /t REG_SZ /d "$HOST_ROOT" /f >/dev/null

# Setup of (PROTSHELL) on Config.sys
CFGSYS_KEY="HKLM\\Software\\Wine\\WineOS2\\Config.Sys"
wine reg add "$CFGSYS_KEY" /v "PROTSHELL" /t REG_SZ /d "C:\\OS2\\PMSHELL.EXE C:\\OS2\\OS2.INI C:\\OS2\\OS2SYS.INI %SystemRoot%\\system32\\cmd.exe" /f >/dev/null

# 6. Also update the Global PATH of Windows/Wine to include C:\OS2, C:\OS2\DLL e syswow64
echo "Checking global PATH of system using Wine's registry..."
WIN_ENV_KEY="HKLM\\System\\CurrentControlSet\\Control\\Session Manager\\Environment"
RAW_LINE=$(wine reg query "$WIN_ENV_KEY" /v Path 2>/dev/null | tr -d '\r' | grep -i "REG_.*SZ")

CURRENT_PATH=$(printf '%s' "$RAW_LINE" | sed -E 's/^.*REG_(EXPAND_)?SZ[[:space:]]+//')

if [ -z "$CURRENT_PATH" ]; then
    CURRENT_PATH="C:\\windows\\system32;C:\\windows;C:\\windows\\system32\\wbem"
fi

NEW_PATH="$CURRENT_PATH"
UPDATED=0

for dir in "C:\\OS2" "C:\\OS2\\DLL" "C:\\OS2\\SYSTEM" "C:\\windows\\syswow64"; do
    # -F força texto literal (evita que \w em \windows seja tratado como regex!)
    if ! printf ';%s;' "$NEW_PATH" | grep -Fqi ";$dir;"; then
        NEW_PATH="$NEW_PATH;$dir"
        UPDATED=1
    fi
done

if [ "$UPDATED" -eq 1 ]; then
    wine reg add "$WIN_ENV_KEY" /v Path /t REG_EXPAND_SZ /d "$NEW_PATH" /f
    echo "  [OK] Global PATH updated"
else
    echo "  [OK] Global PATH already created"
fi

echo "Wine-OS/2 Setup Completed!"

