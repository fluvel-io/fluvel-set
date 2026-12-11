#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# linuxdeploy plugin that copies the licenses of the libraries of an AppDir.
#
# For every library linuxdeploy put into the AppDir, it finds the Debian or
# Ubuntu package that installed it on the build system, and copies the
# copyright file of the package (which holds its licenses) into
# usr/share/licenses/<source package>-<version>/. The copyright files of Debian
# refer to the long licenses (GPL, LGPL...) as files of /usr/share/common-licenses,
# which other systems do not have: these files go into
# usr/share/licenses/common-licenses/. The libraries that do not
# come from a package (Qt of the online installer, the application itself) are
# left out: their licenses are added by the build.
#
# Used with "--plugin licenses" after the other plugins, with this folder in
# PATH (or in LINUXDEPLOY_PLUGIN_PATH):
#   linuxdeploy --appdir AppDir ... --plugin qt --plugin licenses --output appimage

set -euo pipefail

case "${1:-}" in
    --plugin-api-version)
        echo "0"
        exit 0
        ;;
    --plugin-type)
        echo "input"
        exit 0
        ;;
esac

APPDIR=""

while [ $# -gt 0 ]; do
    case "$1" in
        --appdir)
            APPDIR="$2"
            shift 2
            ;;
        --appdir=*)
            APPDIR="${1#--appdir=}"
            shift
            ;;
        *)
            shift
            ;;
    esac
done

if [ -z "$APPDIR" ] || [ ! -d "$APPDIR" ]; then
    echo "Usage: $(basename "$0") --appdir <AppDir>" >&2
    exit 2
fi

if ! command -v dpkg-query > /dev/null; then
    echo "linuxdeploy-plugin-licenses: dpkg is needed (Debian or Ubuntu build system)." >&2
    exit 1
fi

DEST="$APPDIR/usr/share/licenses"
mkdir -p "$DEST"

declare -A done_packages=()
copied=0

while IFS= read -r library; do
    name="$(basename "$library")"

    # The package that installed a library of this name ("libavcodec62:amd64: /usr/lib/...").
    package="$(dpkg -S "*/$name" 2> /dev/null | head -n 1 | cut -d: -f1 || true)"

    [ -n "$package" ] || continue
    [ -z "${done_packages[$package]:-}" ] || continue
    done_packages[$package]=1

    copyright="/usr/share/doc/$package/copyright"

    if [ ! -f "$copyright" ]; then
        echo "linuxdeploy-plugin-licenses: no copyright file for $package" >&2
        continue
    fi

    # Several binary packages come from one source package (libavcodec,
    # libavformat... from ffmpeg): one folder per source package.
    source="$(dpkg-query -W -f='${source:Package}' "$package")"
    version="$(dpkg-query -W -f='${source:Version}' "$package")"
    version="${version#*:}" # without the epoch ("1:15.0.7" -> "15.0.7")
    folder="$DEST/$source-$version"

    if [ ! -f "$folder/copyright" ]; then
        mkdir -p "$folder"
        cp -L "$copyright" "$folder/copyright"
        copied=$((copied + 1))
    fi
done < <(find "$APPDIR/usr/lib" -type f -name '*.so*' 2> /dev/null | sort)

# The long licenses the copyright files refer to.
common=0

while IFS= read -r license; do
    if [ -f "$license" ]; then
        mkdir -p "$DEST/common-licenses"
        cp -L "$license" "$DEST/common-licenses/"
        common=$((common + 1))
    fi
done < <(grep -ohE '/usr/share/common-licenses/[A-Za-z0-9.+_-]+' "$DEST"/*/copyright 2> /dev/null |
    sed 's/\.$//' | sort -u)

echo "linuxdeploy-plugin-licenses: licenses of $copied packages, and $common common licenses, in ${DEST#"$APPDIR"/}"
