#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

#######################################
# ROBUST PATHS
#######################################

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

#######################################
# CONFIG (EDIT HERE ONLY)
#######################################

# Compiler choice (Clang by default)
USE_CLANG=1
# USE_GCC=1

BUILD_TYPE="Debug"

#######################################
# AUTO CONFIG
#######################################

# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
fluvel_find_qt


if [ "$USE_CLANG" = "1" ]; then
    BUILD_DIR="build-asan-clang"
    COMPILER_FLAGS="-DCMAKE_CXX_COMPILER=clang++"
    COMPILER_NAME="Clang"
else
    BUILD_DIR="build-asan"
    COMPILER_FLAGS=""
    COMPILER_NAME="GCC"
fi

#######################################
# CLEAN (idempotent)
#######################################

echo "🧹 Cleaning ${PROJECT_ROOT}/${BUILD_DIR}..."
rm -rf "${PROJECT_ROOT}/${BUILD_DIR}"

#######################################
# CONFIGURE
#######################################

echo "⚙️ Configuring..."
echo "Build type : ${BUILD_TYPE}"
echo "Compiler   : ${COMPILER_NAME}"

cmake -S "${PROJECT_ROOT}" -B "${PROJECT_ROOT}/${BUILD_DIR}" \
  -DENABLE_ASAN=ON \
  -DCMAKE_BUILD_TYPE=${BUILD_TYPE} \
  -DCMAKE_PREFIX_PATH="${QT_PATH}" \
  -DFLUVEL_BUILD_APP=ON \
  -DFLUVEL_BUILD_BIND=ON \
  ${COMPILER_FLAGS}

#######################################
# BUILD
#######################################

echo "🔨 Building..."
cmake --build "${PROJECT_ROOT}/${BUILD_DIR}" -j$(nproc)

echo "✅ Build terminé (${PROJECT_ROOT}/${BUILD_DIR})"
