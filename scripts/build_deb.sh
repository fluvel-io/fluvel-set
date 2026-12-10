#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

BUILD_DIR="build-deb"

# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
fluvel_find_qt

# --- Clean previous build ---
rm -rf "${PROJECT_ROOT}/${BUILD_DIR}"

# --- Configure ---
cmake -S "${PROJECT_ROOT}" \
      -B "${PROJECT_ROOT}/${BUILD_DIR}" \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="${QT_PATH}"

# --- Build ---
cmake --build "${PROJECT_ROOT}/${BUILD_DIR}" -j$(nproc)

# --- Package ---
cd "${PROJECT_ROOT}/${BUILD_DIR}"

cpack
