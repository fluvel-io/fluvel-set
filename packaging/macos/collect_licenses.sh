#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Copies the licenses of the libraries of an application bundle.
#
# Run after macdeployqt, which copies into Contents/Frameworks the Homebrew
# libraries the application uses (FFmpeg and its codecs, GDCM...). For each of
# them, it finds the Homebrew formula that installed it, and copies the license
# files Homebrew keeps with the formula (LICENSE, COPYING...) into
# Contents/Resources/licenses/<formula>-<version>/. When a formula kept none,
# the license Homebrew gives for it is written instead. The libraries that do
# not come from Homebrew (Qt of the online installer) are left out: their
# licenses are added with the README of packaging/licenses.
#
# Usage: packaging/macos/collect_licenses.sh <FluvelSet.app>
#
# Written for the bash 3.2 of macOS.

set -euo pipefail

APP="${1:?usage: collect_licenses.sh <application bundle>}"
BREW_PREFIX="${HOMEBREW_PREFIX:-$(brew --prefix)}"
CELLAR="$BREW_PREFIX/Cellar"
DEST="$APP/Contents/Resources/licenses"

mkdir -p "$DEST"

seen=" "
copied=0

for library in "$APP"/Contents/Frameworks/*.dylib; do
    [ -e "$library" ] || continue
    name="$(basename "$library")"

    # Cellar/<formula>/<version>/lib/<name>
    original="$(ls -d "$CELLAR"/*/*/lib/"$name" 2> /dev/null | head -n 1 || true)"
    [ -n "$original" ] || continue

    keg="${original%/lib/*}"
    version="$(basename "$keg")"
    formula="$(basename "$(dirname "$keg")")"

    case "$seen" in
        *" $formula "*) continue ;;
    esac
    seen="$seen$formula "

    folder="$DEST/$formula-$version"
    mkdir -p "$folder"

    found=0

    for file in "$keg"/LICENSE* "$keg"/LICENCE* "$keg"/COPYING* "$keg"/COPYRIGHT* \
        "$keg"/NOTICE* "$keg"/PATENTS* "$keg"/Copyright*; do
        if [ -f "$file" ]; then
            cp -L "$file" "$folder/"
            found=1
        fi
    done

    if [ "$found" -eq 0 ]; then
        license="$(brew info --json=v2 "$formula" 2> /dev/null |
            python3 -c 'import json, sys; print(json.load(sys.stdin)["formulae"][0].get("license") or "unknown")' \
                2> /dev/null || echo "unknown")"
        printf '%s %s\nLicense (SPDX): %s\nSources: https://formulae.brew.sh/formula/%s\n' \
            "$formula" "$version" "$license" "$formula" > "$folder/LICENSE-INFO.txt"
    fi

    copied=$((copied + 1))
done

echo "Licenses of $copied Homebrew formulas in ${DEST#"$APP"/}"
