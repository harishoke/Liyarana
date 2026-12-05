#!/usr/bin/env bash
# Builds the hook host, the input path that works while TSF refuses to hand the
# text service its keystrokes.
#
# Usage: ./build.sh [x64|x86]
set -euo pipefail

cd "$(dirname "$0")"
REPO_MSYS="$(cd ../../.. && pwd)"
REPO_WIN="$(cygpath -m "$REPO_MSYS")"

VC="C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/MSVC/14.44.35207"
SDK="$REPO_WIN/.toolchain/sdk/c"
SDKVER="10.0.22621.0"

arch="${1:-x64}"
case "$arch" in
    x64) HOST_ARCH=x64; TRIPLE=x86_64-pc-windows-msvc; OUT="liyanasekara-hook" ;;
    x86) HOST_ARCH=x86; TRIPLE=i686-pc-windows-msvc;   OUT="liyanasekara-hook-x86" ;;
    *) echo "usage: $0 [x64|x86]" >&2; exit 2 ;;
esac

if [ ! -f "$REPO_WIN/target/$TRIPLE/release/sinhala_engine.lib" ]; then
    echo "missing engine staticlib; run:" >&2
    echo "  cargo build --release -p sinhala-engine --target $TRIPLE" >&2
    exit 1
fi

export PATH="$VC/bin/Hostx64/$HOST_ARCH:$PATH"
export INCLUDE="$VC/include;$SDK/Include/$SDKVER/ucrt;$SDK/Include/$SDKVER/shared;$SDK/Include/$SDKVER/um;$SDK/Include/$SDKVER/winrt"
export LIB="$VC/lib/$arch;$SDK/ucrt/$arch;$SDK/um/$arch"

# Git Bash rewrites /flags into Windows paths; stop it before cl sees them.
export MSYS2_ARG_CONV_EXCL='*'
export MSYS_NO_PATHCONV=1

mkdir -p build
"$VC/bin/Hostx64/$HOST_ARCH/cl.exe" \
    /nologo /std:c++20 /EHsc /MT /O2 /W4 \
    /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0601 \
    /Fo:build/ /Fd:build/ \
    "/Fe:build/$OUT.exe" \
    hook.cpp updater.cpp config.cpp \
    /link "$REPO_WIN/target/$TRIPLE/release/sinhala_engine.lib" \
    user32.lib kernel32.lib gdi32.lib ole32.lib shell32.lib bcrypt.lib userenv.lib ws2_32.lib ntdll.lib winmm.lib \
    winhttp.lib comctl32.lib advapi32.lib synchronization.lib /SUBSYSTEM:WINDOWS

# The tray reads the mark from an icon file beside the executable.
cp "$REPO_MSYS/assets/brand/liyanasekara.ico" build/liyanasekara.ico

# The host repairs the user's Sinhala language list on start, by running the
# script beside the executable. Staging it here is what keeps that repair the
# current one: a copy left over from an older build once rewrote the list to the
# stock Windows Sinhala layout, which the system-wide cleanup option removes.
cp ../tsf/enable-input.ps1 build/enable-input.ps1

echo "built build/$OUT.exe"
