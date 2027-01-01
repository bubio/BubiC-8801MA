#!/usr/bin/env zsh
# macOS用ビルドスクリプト (zsh)
# 使い方: build_macos.sh [Release|Debug] [arm64|x86_64]（既定はこの Mac の CPU）
set -euo pipefail

BUILD_TYPE="${1:-Release}"
ARCH="${2:-$(uname -m)}"
case "${ARCH}" in
    arm64|x86_64) ;;
    *) echo "Unknown architecture: ${ARCH} (arm64 or x86_64)" >&2; exit 1 ;;
esac
BUILD_DIR="build"
NCPU=$(sysctl -n hw.ncpu)

echo "=== BubiC-8801MA macOS Build ==="
echo "  Build type : ${BUILD_TYPE}"
echo "  Arch       : ${ARCH}"
echo "  Parallelism: ${NCPU}"
echo ""

# Configure (SDLは常にFetchContentで取得するため追加引数なし)
cmake -S . -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
    -DCMAKE_OSX_ARCHITECTURES="${ARCH}"

cmake --build "${BUILD_DIR}" --config "${BUILD_TYPE}" -j "${NCPU}"

echo ""
echo "=== Build complete ==="
echo "  App: ${BUILD_DIR}/BubiC-8801MA.app"