#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds the AppImage of Fluvel Set.
#
# The same script makes the AppImage of the workflows (run there in the Qt
# builder image) and a local one, on the machine itself: no Docker is needed.
# A local AppImage needs a distribution at least as recent as the one it is
# built on.
#
# Needed: CMake (Ninja is used when there is one), a C++23 compiler, Qt 6 (see find_qt.sh), the
# development packages of FFmpeg and GDCM, rsync, and an Internet access the
# first time to download linuxdeploy.
#
# Usage: scripts/build_appimage.sh [options]
#   --version <v>    version shown by the application (default: dev-<commit>)
#   --commit <sha>   commit shown by the application (default: the current one)
#   --origin <text>  origin shown by the application (default: Local build)
#   --output <file>  AppImage to write (default: dist/FluvelSet-linux.AppImage)
#   --qt <path>      Qt to use (default: see find_qt.sh)
#
# FLUVEL_CMAKE_ARGS adds arguments to the configuration of CMake.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"

COMMIT="$(git -C "$PROJECT_ROOT" rev-parse --short=7 HEAD 2> /dev/null || echo unknown)"
VERSION="dev-${COMMIT}"
ORIGIN="Local build"
OUTPUT="${PROJECT_ROOT}/dist/FluvelSet-linux.AppImage"

while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="$2"; shift 2 ;;
        --commit) COMMIT="$2"; shift 2 ;;
        --origin) ORIGIN="$2"; shift 2 ;;
        --output) OUTPUT="$2"; shift 2 ;;
        *)
            echo "Unknown option: $1 (see the header of $(basename "$0"))" >&2
            exit 2
            ;;
    esac
done

fluvel_find_qt

# The absolute path, before changing of folder.
mkdir -p "$(dirname "$OUTPUT")"
OUTPUT="$(cd "$(dirname "$OUTPUT")" && pwd)/$(basename "$OUTPUT")"

WORK_DIR="${PROJECT_ROOT}/build-appimage"
BUILD_DIR="${WORK_DIR}/build"
APPDIR="${WORK_DIR}/AppDir"

echo "===> Fluvel Set ${VERSION} (${COMMIT}, ${ORIGIN})"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR"

# A Qt environment of the shell would be taken into the AppImage.
unset LD_LIBRARY_PATH QT_PLUGIN_PATH QML2_IMPORT_PATH

# -------- linuxdeploy --------
# The versions of the Qt builder image, so that a local AppImage is made with
# the same tools as the published one. The image has them in /opt/tools.

if [ -n "${LINUXDEPLOY_PLUGIN_PATH:-}" ] && [ -x "${LINUXDEPLOY_PLUGIN_PATH}/linuxdeploy.AppImage" ]; then
    LINUXDEPLOY="${LINUXDEPLOY_PLUGIN_PATH}/linuxdeploy.AppImage"
else
    dockerfile="${PROJECT_ROOT}/docker/qt-builder/Dockerfile"
    deploy_version="$(sed -n 's/^ARG LINUXDEPLOY_VERSION=//p' "$dockerfile")"
    plugin_version="$(sed -n 's/^ARG LINUXDEPLOY_PLUGIN_QT_VERSION=//p' "$dockerfile")"

    TOOLS_DIR="${PROJECT_ROOT}/tools/linuxdeploy-${deploy_version}"
    LINUXDEPLOY="${TOOLS_DIR}/linuxdeploy.AppImage"
    mkdir -p "$TOOLS_DIR"

    if [ ! -x "$LINUXDEPLOY" ]; then
        echo "===> Downloading linuxdeploy ${deploy_version}"
        wget -q -O "$LINUXDEPLOY" \
            "https://github.com/linuxdeploy/linuxdeploy/releases/download/${deploy_version}/linuxdeploy-x86_64.AppImage"
        chmod +x "$LINUXDEPLOY"
    fi

    if [ ! -x "${TOOLS_DIR}/linuxdeploy-plugin-qt" ]; then
        echo "===> Downloading linuxdeploy-plugin-qt ${plugin_version}"
        wget -q -O "${TOOLS_DIR}/linuxdeploy-plugin-qt" \
            "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/${plugin_version}/linuxdeploy-plugin-qt-x86_64.AppImage"
        chmod +x "${TOOLS_DIR}/linuxdeploy-plugin-qt"
    fi

    export LINUXDEPLOY_PLUGIN_PATH="$TOOLS_DIR"
fi

# The plugin that collects the licenses of the bundled libraries.
export PATH="${PROJECT_ROOT}/packaging/appimage:${PATH}"

# Without FUSE (containers), the AppImages of the tools extract themselves.
export APPIMAGE_EXTRACT_AND_RUN=1

# -------- Build --------
echo "===> Configuring"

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
    ${FLUVEL_CMAKE_ARGS:-}

echo "===> Building"
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

echo "===> Installing into the AppDir"
cmake --install "$BUILD_DIR" --prefix "${APPDIR}/usr"

cp "${PROJECT_ROOT}/packaging/appimage/fluvel.desktop" "$APPDIR/"
cp "${PROJECT_ROOT}/packaging/appimage/fluvel.png" "$APPDIR/"

# Licenses of Fluvel Set and of Qt; the plugin licenses adds the ones of the
# system libraries that linuxdeploy bundles.
mkdir -p "${APPDIR}/usr/share/licenses/fluvel-set"
cp -r "${PROJECT_ROOT}/packaging/licenses/." "${APPDIR}/usr/share/licenses/"
cp "${PROJECT_ROOT}"/resources/licenses/*.txt "${APPDIR}/usr/share/licenses/fluvel-set/"

# -------- Qt plugins --------
# The plugins of Qt without the TIFF one, which would bring libtiff and its
# dependencies for a format the application does not use.
QT_PLUGINS="${WORK_DIR}/qt-plugins"
rsync -a "${QT_PATH}/plugins/" "$QT_PLUGINS/" --exclude "imageformats/libqtiff.so*"

export QT_PLUGIN_PATH="$QT_PLUGINS"

# The platform themes of Qt: under GNOME, Qt chooses the gtk3 one by itself and
# takes the colours and the file dialogs of GTK. It changes nothing under KDE,
# where the kde theme built into Qt is used. It needs GTK 3 on this machine.
export DEPLOY_PLATFORM_THEMES=1

export LD_LIBRARY_PATH="${QT_PATH}/lib"

if [ -x "${QT_BIN_DIR}/qmake6" ]; then
    export QMAKE="${QT_BIN_DIR}/qmake6"
else
    export QMAKE="${QT_BIN_DIR}/qmake"
fi

# -------- AppImage --------
echo "===> Making the AppImage"

(
    cd "$WORK_DIR"

    "$LINUXDEPLOY" \
        --appdir "$APPDIR" \
        --executable "${APPDIR}/usr/bin/fluvel-set" \
        --desktop-file "${APPDIR}/fluvel.desktop" \
        --icon-file "${APPDIR}/fluvel.png" \
        --plugin qt \
        --plugin licenses \
        --output appimage

    mv ./*.AppImage "$OUTPUT"
)

chmod +x "$OUTPUT"

# The newest versions of the C and C++ libraries the AppImage needs on the
# host (they are not bundled): the minimum the download page gives.
echo "===> Host libraries needed"
objdump -T "${APPDIR}/usr/bin/fluvel-set" "${APPDIR}"/usr/lib/*.so* 2> /dev/null |
    grep -oE 'GLIBC_[0-9.]+|GLIBCXX_[0-9.]+' | sort -uV |
    awk -F_ '{ last[$1] = $0 } END { for (k in last) print last[k] }'

echo "===> Done: ${OUTPUT}"
