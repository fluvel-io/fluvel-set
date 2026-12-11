#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds a Debian package (.deb) of Fluvel Set, for the Debian or Ubuntu
# version it is built on.
#
# A .deb installs the application into /usr and takes its libraries from the
# distribution: it is built with the Qt of the distribution (not the one of
# ~/Qt, which the users of the package would not have), and its dependencies
# are the packages of the libraries it is linked to, found by dpkg-shlibdeps.
#
# Needed: the packages of REQUIRED_PACKAGES below (names of Ubuntu 26.04); the
# script lists the missing ones with the command to install them, or installs
# them with --install-deps. Ninja is used when there is one.
#
# Without installing them on the development machine: the workflow
# build-deb.yml (run by hand) runs this script in an Ubuntu 26.04 container
# and gives the .deb as an artifact.
#
# Usage: scripts/build_deb.sh [options]
#   --version <v>    version shown by the application (default: dev-<commit>)
#   --commit <sha>   commit shown by the application (default: the current one)
#   --origin <text>  origin shown by the application (default: Local build)
#   --qt <path>      another Qt of the system (default: the one of qtpaths6)
#   --install-deps   install the missing packages with apt (sudo when not root)
#
# The package is written to dist/. FLUVEL_CMAKE_ARGS adds arguments to the
# configuration of CMake.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"

COMMIT="$(git -C "$PROJECT_ROOT" rev-parse --short=7 HEAD 2> /dev/null || echo unknown)"
VERSION="dev-${COMMIT}"
ORIGIN="Local build"
INSTALL_DEPS=0

while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="$2"; shift 2 ;;
        --commit) COMMIT="$2"; shift 2 ;;
        --origin) ORIGIN="$2"; shift 2 ;;
        --install-deps) INSTALL_DEPS=1; shift ;;
        *)
            echo "Unknown option: $1 (see the header of $(basename "$0"))" >&2
            exit 2
            ;;
    esac
done

REQUIRED_PACKAGES=(
    build-essential cmake dpkg-dev file
    qt6-base-dev qt6-base-private-dev qt6-svg-dev qt6-tools-dev qt6-l10n-tools
    qt6-multimedia-dev qt6-shadertools-dev
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev
    libgdcm-dev zlib1g-dev
)

missing=()

for package in "${REQUIRED_PACKAGES[@]}"; do
    if ! dpkg-query -W -f='${Status}' "$package" 2> /dev/null | grep -q "install ok installed"; then
        missing+=("$package")
    fi
done

if [ "${#missing[@]}" -gt 0 ]; then
    if [ "$INSTALL_DEPS" -eq 0 ]; then
        echo "❌ Missing packages to build the .deb:" >&2
        echo "   sudo apt install ${missing[*]}" >&2
        echo "   (or run this script with --install-deps)" >&2
        exit 1
    fi

    echo "📦 Installing ${missing[*]}"
    sudo_command=()
    [ "$(id -u)" -eq 0 ] || sudo_command=(sudo)
    "${sudo_command[@]}" apt-get update
    "${sudo_command[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        "${missing[@]}"
fi


# The Qt of the distribution, unless another one is given: the order of
# find_qt.sh would take the one of ~/Qt first, and a qtpaths6 of PATH may be the
# one of ~/Qt too. Its tools are asked where they are, not PATH.
if [ -z "${FLUVEL_QT_OPTION:-}" ]; then
    for tool in /usr/lib/qt6/bin/qtpaths6 /usr/bin/qtpaths6 /usr/lib/qt6/bin/qmake6 /usr/bin/qmake6; do
        if [ -x "$tool" ]; then
            FLUVEL_QT_OPTION="$("$tool" -query QT_INSTALL_PREFIX)"
            FLUVEL_QT_ORIGIN="Qt of the distribution"
            break
        fi
    done

    if [ -z "${FLUVEL_QT_OPTION:-}" ]; then
        echo "❌ No Qt 6 of the distribution: install qt6-base-dev." >&2
        exit 1
    fi
fi

unset QT_PATH Qt6_DIR QT_ROOT_DIR
fluvel_find_qt

# The libraries of Qt must come from a package, which the .deb depends on: a
# Qt of ~/Qt would not be on the machines the package is installed on.
if ! dpkg -S "$(fluvel_qt_cmake_dir "$QT_PATH")/Qt6Config.cmake" > /dev/null 2>&1; then
    echo "❌ ${QT_PATH} is not a Qt of the distribution (no package installed it)." >&2
    echo "   A .deb must be built with the Qt of the distribution: install qt6-base-dev." >&2
    exit 1
fi

# The application uses private headers of Qt (QtGui), whose binary interface
# changes with each version of Qt: the package depends on the exact version of
# Qt it is built with. Debian and Ubuntu give it as a virtual package (such as
# qt6-base-abi) provided by the packages of Qt, whose name changed between
# versions; without one, the package of QtGui is limited to this version of Qt.
qt_lib_dir="$(dirname "$(dirname "$(fluvel_qt_cmake_dir "$QT_PATH")")")"

package_of() {
    dpkg -S "$(readlink -f "${qt_lib_dir}/$1")" 2> /dev/null | head -n 1 | cut -d: -f1 || true
}

qt_core="$(package_of libQt6Core.so.6)"
qt_gui="$(package_of libQt6Gui.so.6)"

qt_abi="$(dpkg-query -W -f='${Provides}\n' $qt_core $qt_gui 2> /dev/null |
    tr ',' '\n' | grep -oE '[a-z0-9.+-]*abi[a-z0-9.+-]* \(= [^)]+\)' | head -n 1 || true)"

if [ -z "$qt_abi" ]; then
    if [ -z "$qt_gui" ]; then
        echo "❌ No package installed QtGui (${qt_lib_dir}/libQt6Gui.so.6)." >&2
        exit 1
    fi

    # 6.10.2 -> from 6.10.2 to before 6.10.3.
    next_version="$(echo "$QT_VERSION" | awk -F. '{ printf "%d.%d.%d", $1, $2, $3 + 1 }')"
    qt_abi="${qt_gui} (>= ${QT_VERSION}), ${qt_gui} (<< ${next_version}~)"
fi

echo "🔗 Depends on ${qt_abi} (private headers of Qt)"

BUILD_DIR="${PROJECT_ROOT}/build-deb"
DIST_DIR="${PROJECT_ROOT}/dist"

echo "===> Fluvel Set ${VERSION} (${COMMIT}, ${ORIGIN})"

# Ninja: the one the online installer of Qt puts next to the chosen Qt (the one
# of Qt Creator), then the one of PATH; the default generator (Make) otherwise.
generator=()
qt_ninja="$(cd "${QT_PATH}/../.." 2> /dev/null && pwd)/Tools/Ninja/ninja"

if [ -x "$qt_ninja" ]; then
    generator=(-G Ninja -DCMAKE_MAKE_PROGRAM="$qt_ninja")
elif command -v ninja > /dev/null; then
    generator=(-G Ninja)
fi

cmake --fresh -S "$PROJECT_ROOT" -B "$BUILD_DIR" "${generator[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_PATH" \
    \
    -DFLUVEL_BUILD_APP=ON \
    -DFLUVEL_BUILD_BIND=OFF \
    -DFLUVEL_ENABLE_VIDEO_EXPORT=ON \
    -DFLUVEL_ENABLE_CAMERA_SOURCE=ON \
    -DFLUVEL_ENABLE_MEDIA_SOURCE=ON \
    -DFLUVEL_ENABLE_QML_UI=OFF \
    -DFLUVEL_ENABLE_VOLUME_SESSION=ON \
    -DFLUVEL_ENABLE_DICOM=ON \
    -DFLUVEL_ENABLE_VOLUME_RENDERING_3D=ON \
    -DFLUVEL_REQUIRE_OPTIONAL_DEPENDENCIES=ON \
    \
    -DFLUVEL_BUILD_VERSION="$VERSION" \
    -DFLUVEL_GIT_COMMIT="$COMMIT" \
    -DFLUVEL_BUILD_TIMESTAMP="$(date -u +"%Y-%m-%d %H:%M:%S")" \
    -DFLUVEL_BUILD_ORIGIN="$ORIGIN" \
    -DCPACK_DEBIAN_PACKAGE_DEPENDS="$qt_abi" \
    ${FLUVEL_CMAKE_ARGS:-}

cmake --build "$BUILD_DIR" --parallel "$(nproc)"

mkdir -p "$DIST_DIR"
(cd "$BUILD_DIR" && cpack -G DEB -B "$DIST_DIR")

rm -rf "${DIST_DIR}/_CPack_Packages"

echo "===> Done:"
ls -1 "$DIST_DIR"/*.deb
echo "     Install it with: sudo apt install ./dist/<package>.deb"
