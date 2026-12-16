#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Run Clazy (Qt specific static analysis) on every .cpp file of src/.
# The checks are chosen in scripts/clazy.conf.
# Two passes, one for each interface (Widgets, then QML): see analysis_passes.sh.
#
# Usage:
#   scripts/run_clazy.sh                 # all files
#   scripts/run_clazy.sh path/to/a.cpp   # only some files
#
# Environment (all optional):
#   QT_PATH         Qt installation (default: the most recent one in ~/Qt;
#                   the option --qt <path> does the same)
#   CLAZY           clazy-standalone executable (default: the one of Qt Creator)
#   JOBS            number of parallel jobs (default: number of CPU cores)
#   CLAZY_CHECKS    overrides the checks of scripts/clazy.conf
#
# The compilation databases are shared with scripts/run_clang_tidy.sh (build-clang-tidy/ and
# build-clang-tidy-qml/). They are created here only if they do not exist yet.
# The full report is written to build-clang-tidy/clazy.log.
# The compiler warning -Wfloat-equal is switched off here: clazy ignores NOLINT, and
# scripts/run_clang_tidy.sh already reports it, with the exact comparisons explained.
# The exit code is 0 when nothing is reported, 1 otherwise.

set -euo pipefail

#######################################
# PATHS AND SETTINGS
#######################################

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
fluvel_find_qt

BUILD_DIR="${PROJECT_ROOT}/build-clang-tidy"
QML_BUILD_DIR="${PROJECT_ROOT}/build-clang-tidy-qml"
CLAZY="${CLAZY:-$HOME/Qt/Tools/QtCreator/libexec/qtcreator/clang/bin/clazy-standalone}"
JOBS="${JOBS:-$(nproc)}"
LOG_FILE="${BUILD_DIR}/clazy.log"

# Settings of the project (the environment has priority over the file).
USER_CLAZY_CHECKS="${CLAZY_CHECKS:-}"
# shellcheck source=scripts/clazy.conf
source "${SCRIPT_DIR}/clazy.conf"
CLAZY_CHECKS="${USER_CLAZY_CHECKS:-${CLAZY_CHECKS}}"

if ! command -v "${CLAZY}" >/dev/null 2>&1; then
    echo "❌ clazy-standalone not found: ${CLAZY}"
    echo "👉 Install it (for example: sudo apt install clazy), or point CLAZY to an executable:"
    echo "   CLAZY=/path/to/clazy-standalone scripts/run_clazy.sh"
    exit 1
fi

echo "🔧 Using $(command -v "${CLAZY}")"
echo "🧪 Checks: ${CLAZY_CHECKS}"

#######################################
# CONFIGURE (only if needed)
#######################################

source "${SCRIPT_DIR}/analysis_passes.sh"

if [ ! -f "${BUILD_DIR}/compile_commands.json" ]; then
    echo "⚙️  Configuring ${BUILD_DIR}..."
    fluvel_configure_pass "${BUILD_DIR}" OFF
fi

if [ ! -f "${QML_BUILD_DIR}/compile_commands.json" ]; then
    echo "⚙️  Configuring ${QML_BUILD_DIR}..."
    fluvel_configure_pass "${QML_BUILD_DIR}" ON
fi

#######################################
# SELECT FILES
#######################################

# Only .cpp files: headers are checked through the files that include them.
FILES=()
if [ "$#" -gt 0 ]; then
    FILES=("$@")
else
    while IFS= read -r -d '' file; do
        FILES+=("${file}")
    done < <(find "${PROJECT_ROOT}/src" -name "*.cpp" -print0 | sort -z)
fi

#######################################
# RUN CLAZY
#######################################

fluvel_split_files "${BUILD_DIR}" "${QML_BUILD_DIR}" "${FILES[@]}"

if [ "${SKIPPED_FILES}" -gt 0 ]; then
    echo "ℹ️  ${SKIPPED_FILES} file(s) skipped: built by neither interface."
fi

echo "🔍 Running clazy on ${#WIDGETS_FILES[@]} Widgets file(s) and ${#QML_FILES[@]} QML file(s) with ${JOBS} job(s)..."

OUT_DIR="$(mktemp -d)"
trap 'rm -rf "${OUT_DIR}"' EXIT

export CLAZY OUT_DIR CLAZY_CHECKS CLAZY_IGNORE_DIRS PROJECT_ROOT

# Runs clazy on the files given after the build folder.
run_pass() {
    local build_dir="$1"
    shift

    [ "$#" -gt 0 ] || return 0

    # One output file per source, so parallel runs never mix their messages.
    printf '%s\0' "$@" |
        PASS_DIR="${build_dir}" xargs -0 -P "${JOBS}" -I {} bash -c '
            file="$1"
            out="${OUT_DIR}/$(printf "%s" "${file}" | md5sum | cut -d" " -f1).txt"
            "${CLAZY}" -p "${PASS_DIR}" --checks="${CLAZY_CHECKS}" \
                --extra-arg=-Wno-float-equal \
                --ignore-dirs="${CLAZY_IGNORE_DIRS}" \
                --header-filter="${PROJECT_ROOT}/src/" "${file}" > "${out}" 2>&1 || true
        ' _ {}
}

run_pass "${BUILD_DIR}" "${WIDGETS_FILES[@]+"${WIDGETS_FILES[@]}"}"
run_pass "${QML_BUILD_DIR}" "${QML_FILES[@]+"${QML_FILES[@]}"}"

#######################################
# REPORT
#######################################

# A header included by several .cpp files is reported once for each of them:
# keep one copy of each warning.
cat "${OUT_DIR}"/*.txt 2>/dev/null | grep -E ': (warning|error):' | sort -u > "${LOG_FILE}" || : > "${LOG_FILE}"

# grep -c prints 0 and exits with 1 when nothing matches.
WARNINGS=$(grep -c ': warning:' "${LOG_FILE}" || true)
ERRORS=$(grep -c ': error:' "${LOG_FILE}" || true)

echo ""
echo "📄 Report: ${LOG_FILE}"
echo "   ${WARNINGS} warning(s), ${ERRORS} error(s)"

if [ "${WARNINGS}" -gt 0 ] || [ "${ERRORS}" -gt 0 ]; then
    echo ""
    echo "Most frequent checks:"
    grep -o '\[[a-zA-Z0-9.,-]*\]$' "${LOG_FILE}" | sort | uniq -c | sort -rn | head -10
    exit 1
fi

echo "✅ clazy: nothing to report"
