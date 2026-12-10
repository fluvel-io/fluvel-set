#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

BUILD_DIR="${PROJECT_ROOT}/build-bindings"

# pybind11, NumPy and pytest (the group "bindings" of pyproject.toml). The
# module is built for the Python of this environment, which runs the tests.
"${SCRIPT_DIR}/setup_venv.sh" bindings

VENV_PYTHON="${PROJECT_ROOT}/.venv-bindings/bin/python"

cmake \
    --fresh \
    -S "${PROJECT_ROOT}" \
    -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DFLUVEL_BUILD_APP=OFF \
    -DFLUVEL_BUILD_BIND=ON \
    -DPython_EXECUTABLE="${VENV_PYTHON}" \
    -Dpybind11_DIR="$("${VENV_PYTHON}" -m pybind11 --cmakedir)"

cmake \
    --build "${BUILD_DIR}"
