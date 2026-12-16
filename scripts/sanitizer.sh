#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds and runs the application with a sanitizer. It is the one script behind
# build_asan.sh, run_asan.sh, build_tsan.sh and run_tsan.sh, which only give it the action and
# the sanitizer.
#
# Usage:
#   sanitizer.sh <build|run> <asan|tsan> [options] [-- application arguments]
#
#   asan   AddressSanitizer, LeakSanitizer and UndefinedBehaviorSanitizer
#   tsan   ThreadSanitizer
#
# Options:
#   --ui widgets|qml    The user interface to build or to run (widgets by default). The two are
#                       built in folders of their own (the one of the QML interface ends with
#                       -qml), so they do not overwrite each other.
#   --qt <path>         The Qt to build with (see find_qt.sh). Only for build.
#   --gcc               GCC instead of Clang. The sanitizer folders are not the same.
#   --fast              Fewer checks, for a run that is not slowed down as much. Only for run.
#   --no-suppressions   Run without the suppression files (lsan.supp, tsan.supp), to see what
#                       they hide. Only for run.
#
# Variables:
#   USE_CLANG=0, MODE=FAST   same as --gcc and --fast
#   ASAN_OPTIONS_EXTRA, LSAN_OPTIONS_EXTRA, TSAN_OPTIONS_EXTRA
#                            added at the end of the options of the run: the last flag wins, so
#                            it can change one of them (for example detect_stack_use_after_return=0)

set -euo pipefail

#######################################
# ROBUST PATHS
#######################################

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

# Executable, relative to the build folder (the same for both interfaces).
EXECUTABLE_PATH="src/app/fluvel-set"

BUILD_TYPE="${BUILD_TYPE:-Debug}"

usage()
{
    sed -n '/^# Usage:/,/^$/p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

#######################################
# ARGUMENTS
#######################################

if [ $# -lt 2 ]; then
    usage
    exit 2
fi

ACTION="$1"
SANITIZER="$2"
shift 2

case "${ACTION}" in
    build | run) ;;
    *)
        echo "❌ Unknown action '${ACTION}' (build or run)." >&2
        exit 2
        ;;
esac

case "${SANITIZER}" in
    asan | tsan) ;;
    *)
        echo "❌ Unknown sanitizer '${SANITIZER}' (asan or tsan)." >&2
        exit 2
        ;;
esac

# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"

USE_CLANG="${USE_CLANG:-1}"
MODE="${MODE:-DEEP}"
UI="widgets"
USE_SUPPRESSIONS=1
APP_ARGS=()

while [ $# -gt 0 ]; do
    case "$1" in
        --ui)
            if [ $# -lt 2 ]; then
                echo "❌ --ui needs widgets or qml." >&2
                exit 2
            fi
            UI="$2"
            shift 2
            ;;
        --ui=*)
            UI="${1#--ui=}"
            shift
            ;;
        --gcc)
            USE_CLANG=0
            shift
            ;;
        --fast)
            MODE="FAST"
            shift
            ;;
        --no-suppressions)
            USE_SUPPRESSIONS=0
            shift
            ;;
        -h | --help)
            usage
            exit 0
            ;;
        --)
            shift
            APP_ARGS=("$@")
            break
            ;;
        *)
            echo "❌ Unknown option '$1'." >&2
            exit 2
            ;;
    esac
done

case "${UI}" in
    widgets | qml) ;;
    *)
        echo "❌ Unknown interface '${UI}' (widgets or qml)." >&2
        exit 2
        ;;
esac

#######################################
# BUILD FOLDER
#######################################

if [ "${USE_CLANG}" = "1" ]; then
    BUILD_DIR="build-${SANITIZER}-clang"
    COMPILER_NAME="Clang"
else
    BUILD_DIR="build-${SANITIZER}"
    COMPILER_NAME="GCC"
fi

if [ "${UI}" = "qml" ]; then
    BUILD_DIR="${BUILD_DIR}-qml"
fi

BUILD_PATH="${PROJECT_ROOT}/${BUILD_DIR}"

# "a b c" -> "a:b:c" (the separator of the options of the sanitizers)
join_options()
{
    local IFS=:
    echo "$*"
}

#######################################
# BUILD
#######################################

do_build()
{
    fluvel_find_qt

    echo "🧹 Cleaning ${BUILD_PATH}..."
    rm -rf "${BUILD_PATH}"

    local cmake_args=(
        -S "${PROJECT_ROOT}" -B "${BUILD_PATH}"
        -DCMAKE_BUILD_TYPE="${BUILD_TYPE}"
        -DCMAKE_PREFIX_PATH="${QT_PATH}"
        -DFLUVEL_BUILD_APP=ON
        # Only the application is tested by hand: the Python bindings have their own workflow.
        -DFLUVEL_BUILD_BIND=OFF
    )

    # Always given, so that the interface does not depend on FLUVEL_LOCAL_DEFAULT_QML_UI.
    if [ "${UI}" = "qml" ]; then
        cmake_args+=(-DFLUVEL_ENABLE_QML_UI=ON)
    else
        cmake_args+=(-DFLUVEL_ENABLE_QML_UI=OFF)
    fi

    if [ "${SANITIZER}" = "asan" ]; then
        cmake_args+=(-DENABLE_ASAN=ON)
    else
        cmake_args+=(-DENABLE_TSAN=ON)
    fi

    if [ "${USE_CLANG}" = "1" ]; then
        cmake_args+=(-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++)
    fi

    echo "⚙️ Configuring..."
    echo "Sanitizer  : ${SANITIZER}"
    echo "Interface  : ${UI}"
    echo "Build type : ${BUILD_TYPE}"
    echo "Compiler   : ${COMPILER_NAME}"

    cmake "${cmake_args[@]}"

    echo "🔨 Building..."
    cmake --build "${BUILD_PATH}" -j"$(nproc)"

    echo "✅ Build terminé (${BUILD_PATH})"
}

#######################################
# RUN
#######################################

set_asan_options()
{
    local lsan_supp="${SCRIPT_DIR}/lsan.supp"
    local opts

    if [ "${USE_CLANG}" != "1" ]; then
        opts=(
            halt_on_error=1
            detect_leaks=1
            symbolize=1
            strict_string_checks=1
            check_initialization_order=1
            detect_stack_use_after_return=1
            "log_path=${SCRIPT_DIR}/asan_log"
        )
    elif [ "${MODE}" = "FAST" ]; then
        opts=(
            halt_on_error=1
            symbolize=1
            detect_leaks=1
            fast_unwind_on_malloc=1
            "log_path=${SCRIPT_DIR}/asan_log"
        )
    else
        opts=(
            halt_on_error=1
            symbolize=1
            strict_string_checks=1
            check_initialization_order=1
            detect_stack_use_after_return=1
            detect_stack_use_after_scope=1
            fast_unwind_on_malloc=0
            malloc_context_size=30
            detect_odr_violation=1
            "log_path=${SCRIPT_DIR}/asan_log"
        )
    fi

    ASAN_OPTIONS="$(join_options "${opts[@]}")"
    ASAN_OPTIONS+="${ASAN_OPTIONS_EXTRA:+:${ASAN_OPTIONS_EXTRA}}"
    export ASAN_OPTIONS

    if [ "${USE_CLANG}" = "1" ]; then
        opts=(detect_leaks=1 report_objects=1)

        if [ "${USE_SUPPRESSIONS}" = "1" ]; then
            if [ ! -f "${lsan_supp}" ]; then
                echo "⚠️ LSAN suppression file not found: ${lsan_supp}"
            fi
            opts+=("suppressions=${lsan_supp}")
        fi

        LSAN_OPTIONS="$(join_options "${opts[@]}")"
        LSAN_OPTIONS+="${LSAN_OPTIONS_EXTRA:+:${LSAN_OPTIONS_EXTRA}}"
        export LSAN_OPTIONS
    fi

    # Needed to read the reports of Clang.
    if command -v llvm-symbolizer >/dev/null 2>&1; then
        ASAN_SYMBOLIZER_PATH="$(command -v llvm-symbolizer)"
        export ASAN_SYMBOLIZER_PATH
    fi
}

set_tsan_options()
{
    local tsan_supp="${SCRIPT_DIR}/tsan.supp"
    local opts

    if [ "${USE_CLANG}" != "1" ]; then
        opts=(halt_on_error=1)
    elif [ "${MODE}" = "FAST" ]; then
        opts=(
            halt_on_error=1
            report_signal_unsafe=0
            ignore_noninstrumented_modules=1
        )
    else
        opts=(
            halt_on_error=0
            report_mutex_bugs=0
            report_signal_unsafe=0
            ignore_noninstrumented_modules=1
            history_size=7
            "log_path=${SCRIPT_DIR}/tsan_log"
        )

        if [ "${USE_SUPPRESSIONS}" = "1" ]; then
            if [ ! -f "${tsan_supp}" ]; then
                echo "⚠️ tsan suppression file not found: ${tsan_supp}"
            fi
            opts+=("suppressions=${tsan_supp}")
        fi
    fi

    TSAN_OPTIONS="$(join_options "${opts[@]}")"
    TSAN_OPTIONS+="${TSAN_OPTIONS_EXTRA:+:${TSAN_OPTIONS_EXTRA}}"
    export TSAN_OPTIONS
}

do_run()
{
    local executable="${BUILD_PATH}/${EXECUTABLE_PATH}"

    if [ "${SANITIZER}" = "asan" ]; then
        set_asan_options
    else
        set_tsan_options
    fi

    # The hardware decoding of a video can fail on a development machine, with a driver that the
    # Qt of the installer does not know: the report would be about the driver. Set the variable
    # to try it anyway.
    export QT_FFMPEG_DECODING_HW_DEVICE_TYPES="${QT_FFMPEG_DECODING_HW_DEVICE_TYPES-}"

    echo "======================================"
    echo "🚀 Running with ${SANITIZER}"
    echo "Interface : ${UI}"
    echo "Mode      : ${MODE}"
    echo "Supp.     : $([ "${USE_SUPPRESSIONS}" = "1" ] && echo yes || echo no)"
    echo "PWD       : $(pwd)"
    echo "Build dir : ${BUILD_DIR}"
    echo "Exec      : ${executable}"
    echo "======================================"

    if [ ! -d "${BUILD_PATH}" ]; then
        echo "❌ Build directory not found: ${BUILD_PATH}"
        echo "👉 Run first: scripts/build_${SANITIZER}.sh$([ "${UI}" = "qml" ] && echo ' --ui qml')"
        exit 1
    fi

    if [ ! -f "${executable}" ]; then
        echo "❌ Executable not found: ${executable}"
        exit 1
    fi

    "${executable}" "${APP_ARGS[@]+"${APP_ARGS[@]}"}"
}

if [ "${ACTION}" = "build" ]; then
    do_build
else
    do_run
fi
