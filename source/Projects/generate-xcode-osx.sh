#!/bin/bash
# Generate Xcode project for macOS.
# Mirrors generate-vs2019-x64-debug.bat:
#   Reflection settings are generated natively by CMake (TINY3D_REFLECT_CMAKE_NATIVE=ON),
#   and rpp runs at build time as a target dependency — a single CMake configure suffices.

set -euo pipefail

cd "$(dirname "$0")/.."
SOURCE_DIR="$(pwd)"
XCODE_DIR="${SOURCE_DIR}/xcode-osx"
NMAKE_DIR="${SOURCE_DIR}/nmake"

CMAKE_C_COMPILER="$(xcrun -find cc)"
CMAKE_CXX_COMPILER="$(xcrun -find c++)"

# 支持单架构（arm64 / x86_64）与 Universal（"x86_64;arm64"），默认跟随本机架构。
# 用法示例：
#   ./generate-xcode-osx.sh                              # 本机原生架构
#   ENGINE_ARCH=x86_64 ./generate-xcode-osx.sh           # Intel 单架构
#   ENGINE_ARCH=arm64 ./generate-xcode-osx.sh            # Apple Silicon 单架构
#   ENGINE_ARCH="x86_64;arm64" ./generate-xcode-osx.sh   # Universal Binary
# rpp 在 macOS 上链接当前 Xcode 的 libclang（LLVM 15 解析不了新 SDK 的 libc++）。
ENGINE_ARCH="${ENGINE_ARCH:-$(uname -m)}"
echo "    engine/tool arch: ${ENGINE_ARCH}"

XCODE_CMAKE_ARGS=(
    -G Xcode
    -DCMAKE_C_COMPILER="${CMAKE_C_COMPILER}"
    -DCMAKE_CXX_COMPILER="${CMAKE_CXX_COMPILER}"
    -DCMAKE_OSX_ARCHITECTURES="${ENGINE_ARCH}"
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
    -DCMAKE_BUILD_TYPE=Debug
    -DTINY3D_BUILD_RTTR_TOOL=OFF
    -DTINY3D_COPY_RESOURCE=ON
)

# 不硬编码 Apple Developer Team ID：无对应签名证书时 Xcode 会报
# "No signing certificate 'Mac Development' found"。如需签名可通过环境变量传入：
#   DEVELOPMENT_TEAM=XXXXXXXXXX ./generate-xcode-osx.sh
if [[ -n "${DEVELOPMENT_TEAM:-}" ]]; then
    XCODE_CMAKE_ARGS+=("-DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM=${DEVELOPMENT_TEAM}")
fi

trap 'cd "${SOURCE_DIR}/Projects"' EXIT

# ================= Clean previous outputs =====================
echo "==> Cleaning CMake output directories"
rm -rf "${XCODE_DIR}"
rm -rf "${SOURCE_DIR}/build-osx"
rm -rf "${NMAKE_DIR}"
rm -rf "${SOURCE_DIR}/rttr-osx"
rm -rf "${SOURCE_DIR}/bin"
rm -rf "${SOURCE_DIR}/lib"

# ==================== Generate all projects ===================
echo "==> Generating Xcode project (${ENGINE_ARCH})"
mkdir -p "${XCODE_DIR}"
cd "${XCODE_DIR}"
cmake "${XCODE_CMAKE_ARGS[@]}" ../

if [[ "${OPEN_XCODE:-1}" == "1" ]]; then
    echo "==> Opening Xcode"
    open Tiny3D.xcodeproj
fi
