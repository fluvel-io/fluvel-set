# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Finds the Qt installation used by the scripts. Sourced by them, not run.
#
# The first Qt found is used, in this order:
#   1. the option --qt <path> of the script
#   2. the variable QT_PATH
#   3. the variables Qt6_DIR or QT_ROOT_DIR (set by the Docker image and by the
#      Qt installation of the workflows)
#   4. the most recent Qt of the online installer in ~/Qt (for example
#      ~/Qt/6.11.2/gcc_64), for the system the script runs on
#   5. the Qt whose qtpaths6 or qmake6 is in PATH (a Qt of the distribution)
#
# <path> is the folder of a Qt version for one platform: the one that holds
# bin/ and lib/cmake/Qt6 (for example ~/Qt/6.11.2/gcc_64, or /usr for a Qt of
# the distribution).
#
# Usage in a script:
#   source "${SCRIPT_DIR}/find_qt.sh"
#   fluvel_take_qt_option "$@"
#   set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
#   fluvel_find_qt
#
# fluvel_find_qt sets QT_PATH (to give to CMAKE_PREFIX_PATH), QT_BIN_DIR (lupdate,
# lrelease, qmake...) and QT_VERSION, or stops the script with how to give Qt.
# It only tells where Qt is: whether its version is recent enough for the
# application is checked by CMake.

# Removes "--qt <path>" (or "--qt=<path>") from the arguments of the script: the
# path goes into FLUVEL_QT_OPTION, the other arguments into FLUVEL_ARGS.
fluvel_take_qt_option() {
    FLUVEL_QT_OPTION=""
    FLUVEL_ARGS=()

    while [ $# -gt 0 ]; do
        case "$1" in
            --qt)
                if [ $# -lt 2 ]; then
                    echo "❌ --qt needs the path of a Qt installation." >&2
                    exit 2
                fi
                FLUVEL_QT_OPTION="$2"
                shift 2
                ;;
            --qt=*)
                FLUVEL_QT_OPTION="${1#--qt=}"
                shift
                ;;
            *)
                FLUVEL_ARGS+=("$1")
                shift
                ;;
        esac
    done
}

# The CMake folder of a Qt 6 installation (<Qt>/lib/cmake/Qt6, or
# <Qt>/lib/<multiarch>/cmake/Qt6 for a Qt of Debian or Ubuntu), empty if there
# is none.
fluvel_qt_cmake_dir() {
    local dir

    [ -n "$1" ] || return 0

    for dir in "$1/lib/cmake/Qt6" "$1"/lib/*/cmake/Qt6; do
        if [ -f "$dir/Qt6Config.cmake" ]; then
            echo "$dir"
            return 0
        fi
    done
}

# Version of a Qt installation (6.11.2), read from its CMake files (recent Qt
# versions write it in Qt6ConfigVersionImpl.cmake).
fluvel_qt_version_of() {
    local dir
    dir="$(fluvel_qt_cmake_dir "$1")"

    sed -n 's/^set(PACKAGE_VERSION "\([0-9.]*\)").*/\1/p' \
        "$dir/Qt6ConfigVersion.cmake" "$dir/Qt6ConfigVersionImpl.cmake" 2> /dev/null | head -n 1 ||
        true
}

# Folders of the online installer that hold Qt for the system the script runs on.
fluvel_qt_platforms() {
    case "$(uname -s)-$(uname -m)" in
        Linux-x86_64) echo "gcc_64 linux_gcc_64" ;;
        Linux-aarch64) echo "gcc_arm64 linux_gcc_arm64" ;;
        Darwin-*) echo "macos clang_64" ;;
        MINGW* | MSYS* | CYGWIN*) echo "msvc2022_64 msvc2019_64 mingw_64 llvm-mingw_64" ;;
        *) echo "" ;;
    esac
}

# The most recent Qt of the online installer in ~/Qt, for this system.
fluvel_latest_home_qt() {
    local root="${HOME}/Qt"
    local version platform

    [ -d "$root" ] || return 0

    # The versions, the most recent first (6.10 comes after 6.9).
    for version in $(ls -1 "$root" | grep '^6\.[0-9.]*$' | sort -rV); do
        for platform in $(fluvel_qt_platforms); do
            if [ -n "$(fluvel_qt_cmake_dir "$root/$version/$platform")" ]; then
                echo "$root/$version/$platform"
                return 0
            fi
        done
    done
}

# The Qt whose qtpaths6 or qmake6 is in PATH (a Qt of the distribution): sets
# FLUVEL_PATH_QT_PREFIX and FLUVEL_PATH_QT_BINS (where its tools are).
fluvel_path_qt() {
    local tool

    FLUVEL_PATH_QT_PREFIX=""
    FLUVEL_PATH_QT_BINS=""

    for tool in qtpaths6 qmake6 qtpaths qmake; do
        if command -v "$tool" > /dev/null 2>&1; then
            FLUVEL_PATH_QT_PREFIX="$("$tool" -query QT_INSTALL_PREFIX 2> /dev/null || true)"
            FLUVEL_PATH_QT_BINS="$("$tool" -query QT_INSTALL_BINS 2> /dev/null || true)"
            [ -n "$FLUVEL_PATH_QT_PREFIX" ] && return 0
        fi
    done
}

fluvel_find_qt() {
    local candidate="" origin="" bins=""

    if [ -n "${FLUVEL_QT_OPTION:-}" ]; then
        candidate="$FLUVEL_QT_OPTION"
        origin="${FLUVEL_QT_ORIGIN:-option --qt}"
    elif [ -n "${QT_PATH:-}" ]; then
        candidate="$QT_PATH"
        origin="variable QT_PATH"
    elif [ -n "${Qt6_DIR:-}" ]; then
        # Qt6_DIR is <Qt>/lib/cmake/Qt6.
        candidate="$(cd "$Qt6_DIR/../../.." 2> /dev/null && pwd || true)"
        origin="variable Qt6_DIR"
    elif [ -n "${QT_ROOT_DIR:-}" ]; then
        candidate="$QT_ROOT_DIR"
        origin="variable QT_ROOT_DIR"
    else
        candidate="$(fluvel_latest_home_qt)"
        origin="most recent Qt in ~/Qt"

        if [ -z "$candidate" ]; then
            fluvel_path_qt
            candidate="$FLUVEL_PATH_QT_PREFIX"
            bins="$FLUVEL_PATH_QT_BINS"
            origin="Qt found in PATH"
        fi
    fi

    # A given path may start with a ~ that the shell did not expand (in quotes).
    candidate="${candidate/#\~/$HOME}"

    if [ -z "$(fluvel_qt_cmake_dir "$candidate")" ]; then
        {
            if [ -n "$candidate" ]; then
                echo "❌ No Qt 6 in ${candidate} (from the ${origin}):"
                echo "   it holds no lib/cmake/Qt6/Qt6Config.cmake."
            else
                echo "❌ Qt 6 was not found: neither in ~/Qt nor in PATH."
            fi
            echo "👉 Give the folder of a Qt version for your platform, for example:"
            echo "   export QT_PATH=\$HOME/Qt/6.11.2/gcc_64"
            echo "   or: $(basename "$0") --qt \$HOME/Qt/6.11.2/gcc_64"
        } >&2
        exit 1
    fi

    QT_PATH="$(cd "$candidate" && pwd)"
    QT_VERSION="$(fluvel_qt_version_of "$QT_PATH")"

    # The tools of a Qt of the distribution are not always in <prefix>/bin
    # (Debian and Ubuntu put them in /usr/lib/qt6/bin).
    if [ -n "$bins" ]; then
        QT_BIN_DIR="$bins"
    elif [ -x "$QT_PATH/lib/qt6/bin/lupdate" ] && [ ! -x "$QT_PATH/bin/lupdate" ]; then
        QT_BIN_DIR="$QT_PATH/lib/qt6/bin"
    else
        QT_BIN_DIR="$QT_PATH/bin"
    fi

    export QT_PATH QT_BIN_DIR QT_VERSION

    echo "🧩 Qt ${QT_VERSION:-?}: ${QT_PATH} (${origin})"
}
