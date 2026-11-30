#!/usr/bin/env bash
# Builds the TSF text service with MSVC against the SDK laid out in .toolchain/sdk.
#
# The Rust engine must be built for the same target first:
#   cargo build --release -p sinhala-engine --target x86_64-pc-windows-msvc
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
# A second argument lets a build go to a fresh filename: once the service is
# active, TSF keeps the DLL mapped in running applications and the file cannot be
# overwritten.
suffix="${2:-}"
case "$arch" in
    x64) HOST_ARCH=x64; TRIPLE=x86_64-pc-windows-msvc; OUT="tip_x64${suffix}" ;;
    x86) HOST_ARCH=x86; TRIPLE=i686-pc-windows-msvc;   OUT="tip_x86${suffix}" ;;
    *) echo "usage: $0 [x64|x86] [name-suffix]" >&2; exit 2 ;;
esac

if [ ! -f "$REPO_WIN/target/$TRIPLE/release/sinhala_engine.lib" ]; then
    echo "missing engine staticlib; run:" >&2
    echo "  cargo build --release -p sinhala-engine --target $TRIPLE" >&2
    exit 1
fi

# The SDK is not installed system-wide, so cl and link are pointed at it by hand.
# link.exe is invoked by cl rather than by us, so its directory must be on PATH.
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
    /LD "/Fe:build/$OUT.dll" \
    src/dllmain.cpp src/text_service.cpp src/log.cpp src/tsf.def \
    /link "$REPO_WIN/target/$TRIPLE/release/sinhala_engine.lib" \
    uuid.lib ole32.lib oleaut32.lib advapi32.lib user32.lib shell32.lib \
    bcrypt.lib userenv.lib ws2_32.lib ntdll.lib synchronization.lib

cp "$REPO_MSYS/assets/brand/liyanasekara.ico" build/liyanasekara.ico

echo "built build/$OUT.dll"
