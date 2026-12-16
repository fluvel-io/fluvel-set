# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# The static analysis scripts (run_clang_tidy.sh, run_clazy.sh) need two passes: the Widgets
# interface and the QML interface exclude each other, so each one has its own compilation
# database, and a file that one of them does not build must not be analyzed with it (the
# options of another file would be guessed, with false errors).
# Sourced by the scripts, not run.
#
# The Widgets pass comes first and takes every file it builds. The QML pass only takes the
# files that the Widgets pass does not build: the files shared by both are analyzed once.
#
# Usage in a script:
#   source "${SCRIPT_DIR}/analysis_passes.sh"
#   fluvel_configure_pass "${WIDGETS_DIR}" OFF     # builds the compilation database
#   fluvel_configure_pass "${QML_DIR}" ON
#   fluvel_split_files "${WIDGETS_DIR}" "${QML_DIR}" "${FILES[@]}"
# then WIDGETS_FILES and QML_FILES hold the files of each pass, and SKIPPED_FILES the
# number of files that none of them builds.

# Configures a build folder for the compilation database.
# $1: build folder, $2: ON for the QML interface, OFF for the Widgets one.
fluvel_configure_pass() {
    cmake \
        -S "${PROJECT_ROOT}" \
        -B "$1" \
        -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_PREFIX_PATH="${QT_PATH}" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DFLUVEL_ENABLE_QML_UI="$2" \
        -DFLUVEL_BUILD_APP=ON \
        -DFLUVEL_BUILD_BIND=ON
}

# Distributes the files between the two passes.
# $1: Widgets build folder, $2: QML build folder, then the files.
fluvel_split_files() {
    local widgets_db="$1/compile_commands.json"
    local qml_db="$2/compile_commands.json"
    shift 2

    WIDGETS_FILES=()
    QML_FILES=()
    SKIPPED_FILES=0

    local file
    for file in "$@"; do
        if grep -qF "\"${file}\"" "${widgets_db}"; then
            WIDGETS_FILES+=("${file}")
        elif grep -qF "\"${file}\"" "${qml_db}"; then
            QML_FILES+=("${file}")
        else
            SKIPPED_FILES=$((SKIPPED_FILES + 1))
        fi
    done
}
