#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# Build the C++ tests of the application in Debug (asserts enabled) and run them with ctest.
#
# Only the tests and what they use are built, not the application itself.
#
# Usage: scripts/test_app.sh [ctest arguments]
# Example: scripts/test_app.sh -R volume --verbose
#
# Qt is the most recent one in ~/Qt, or the one given by --qt <path> or QT_PATH:
#   scripts/test_app.sh --qt /opt/Qt/6.11.3/gcc_64 -R volume
#
# FLUVEL_TEST_CMAKE_ARGS adds arguments to the configuration.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

BUILD_DIR="${PROJECT_ROOT}/build-app-tests"

# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
fluvel_find_qt

# shellcheck disable=SC2086
cmake \
    -S "${PROJECT_ROOT}" \
    -B "${BUILD_DIR}" \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DFLUVEL_BUILD_APP=ON \
    -DFLUVEL_BUILD_BIND=OFF \
    -DFLUVEL_BUILD_TESTS=ON \
    -DCMAKE_PREFIX_PATH="${QT_PATH}" \
    ${FLUVEL_TEST_CMAKE_ARGS:-}

# The test executables only: their names start with test_.
TARGETS=$(cmake --build "${BUILD_DIR}" --target help | sed -n 's/^\(test_[a-z0-9_]*\):.*/\1/p' |
              grep -v -e '_autogen' -e '_timestamp_deps')

# shellcheck disable=SC2086
cmake --build "${BUILD_DIR}" --target ${TARGETS}

ctest --test-dir "${BUILD_DIR}" --output-on-failure "$@"
