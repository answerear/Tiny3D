#!/bin/bash
# Refresh existing Xcode project for macOS.
# Mirrors refresh-vs2019-x64.bat: re-run cmake in xcode-osx without regenerating RTTR.
#
# Usage: ./refresh-xcode-osx.sh

set -euo pipefail

cd "$(dirname "$0")/.."
SOURCE_DIR="$(pwd)"
XCODE_DIR="${SOURCE_DIR}/xcode-osx"

if [ ! -d "${XCODE_DIR}" ]; then
    echo "ERROR: ${XCODE_DIR} does not exist. Run generate-xcode-osx.sh first." >&2
    exit 1
fi

cd "${XCODE_DIR}"

REFRESH_CMAKE_ARGS=(
    -G Xcode
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0
    -DCMAKE_BUILD_TYPE=Debug
    -DTINY3D_BUILD_RTTR_TOOL=OFF
    -DTINY3D_INCREMENTAL_RTTR=ON
)
if [[ -n "${ENGINE_ARCH:-}" ]]; then
    REFRESH_CMAKE_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=${ENGINE_ARCH}")
fi

cmake "${REFRESH_CMAKE_ARGS[@]}" ./

cd "${SOURCE_DIR}/Projects"
