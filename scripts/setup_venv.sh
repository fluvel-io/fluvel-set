#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# Creates (or updates) the Python environment of one kind of work:
#
#   docs      Sphinx and its extensions, for scripts/generate_docs.sh
#   bindings  pybind11, NumPy and pytest, to build and test the bindings
#   examples  NumPy and OpenCV, to run the scripts of examples/
#
# The packages of each group are listed in the [dependency-groups] table of
# pyproject.toml, with ranges of versions rather than exact ones: the tooling
# keeps installing on newer versions of Python.
#
# The environment is the folder .venv-<group> at the root of the repository.
# It is made again from nothing when it no longer works or when the version of
# python3 changed (a venv only points to the Python that created it), and
# brought up to date otherwise.
#
# Usage: scripts/setup_venv.sh <docs|bindings|examples> [--recreate]
#
# The environment is then used as .venv-<group>/bin/python, or activated with
# source .venv-<group>/bin/activate. PYTHON chooses another interpreter than
# python3 (for example PYTHON=python3.12).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

usage() {
    echo "Usage: $(basename "$0") <docs|bindings|examples> [--recreate]" >&2
    exit 2
}

[ $# -ge 1 ] || usage

GROUP="$1"
RECREATE=0

case "$GROUP" in
    docs | bindings | examples) ;;
    *) usage ;;
esac

if [ $# -ge 2 ]; then
    [ "$2" = "--recreate" ] || usage
    RECREATE=1
fi

PYTHON="${PYTHON:-python3}"
VENV="${PROJECT_ROOT}/.venv-${GROUP}"

if ! command -v "$PYTHON" > /dev/null; then
    echo "❌ ${PYTHON} was not found: install Python 3 first." >&2
    exit 1
fi

if ! "$PYTHON" -c "import venv, ensurepip" > /dev/null 2>&1; then
    echo "❌ The venv module of ${PYTHON} is missing (on Debian and Ubuntu: sudo apt install python3-venv)." >&2
    exit 1
fi

# Version of a Python, as major.minor.
version_of() {
    "$1" -c 'import sys; print(f"{sys.version_info[0]}.{sys.version_info[1]}")' 2> /dev/null
}

WANTED="$(version_of "$PYTHON")"

if [ "$RECREATE" -eq 0 ] && [ -d "$VENV" ]; then
    CURRENT="$(version_of "${VENV}/bin/python" || true)"

    if [ -z "$CURRENT" ]; then
        echo "♻️  ${VENV##*/} no longer works: it is made again."
        RECREATE=1
    elif [ "$CURRENT" != "$WANTED" ]; then
        echo "♻️  ${VENV##*/} uses Python ${CURRENT}, ${PYTHON} is ${WANTED}: it is made again."
        RECREATE=1
    fi
fi

if [ "$RECREATE" -eq 1 ]; then
    rm -rf "$VENV"
fi

if [ ! -d "$VENV" ]; then
    echo "🐍 Creating ${VENV##*/} (Python ${WANTED})..."
    "$PYTHON" -m venv "$VENV"
fi

echo "📦 Installing the packages of the group \"${GROUP}\"..."

# Dependency groups need pip 25.1 or newer.
"${VENV}/bin/python" -m pip install --quiet --upgrade "pip>=25.1"
"${VENV}/bin/python" -m pip install --quiet --group "${PROJECT_ROOT}/pyproject.toml:${GROUP}"

echo "✅ ${VENV##*/} is ready."
