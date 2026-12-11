#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds the Flatpak of Fluvel Set from packaging/flatpak/fluvel.json.
#
# The same script makes the Flatpak of the workflows (run there in the Qt
# builder image) and a local one, on the machine itself: no Docker is needed.
# flatpak-builder builds in the KDE runtime, so a local Flatpak is the same as
# the published one.
#
# Needed: flatpak and flatpak-builder (1.4.5 or newer). The flathub remote is
# added for the user when it is missing, and the KDE runtime and SDK are
# installed from it.
#
# Usage: scripts/build_flatpak.sh [options]
#   --version <v>    version shown by the application (default: dev-<commit>)
#   --commit <sha>   commit shown by the application (default: the current one)
#   --origin <text>  origin shown by the application (default: Local build)
#   --output <file>  bundle to write (default: dist/FluvelSet-linux.flatpak)
#   --install        install the application for the user instead of writing a
#                    bundle (then: flatpak run io.github.fluvel_io.fluvel-set)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

APP_ID="io.github.fluvel_io.fluvel-set"

COMMIT="$(git -C "$PROJECT_ROOT" rev-parse --short=7 HEAD 2> /dev/null || echo unknown)"
VERSION="dev-${COMMIT}"
ORIGIN="Local build"
OUTPUT="${PROJECT_ROOT}/dist/FluvelSet-linux.flatpak"
INSTALL=0

while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="$2"; shift 2 ;;
        --commit) COMMIT="$2"; shift 2 ;;
        --origin) ORIGIN="$2"; shift 2 ;;
        --output) OUTPUT="$2"; shift 2 ;;
        --install) INSTALL=1; shift ;;
        *)
            echo "Unknown option: $1 (see the header of $(basename "$0"))" >&2
            exit 2
            ;;
    esac
done

mkdir -p "$(dirname "$OUTPUT")"
OUTPUT="$(cd "$(dirname "$OUTPUT")" && pwd)/$(basename "$OUTPUT")"

WORK_DIR="${PROJECT_ROOT}/build-flatpak"

# The manifest and the metadata refer to files of the repository by paths
# relative to it: the filled-in copies are written at its root (they are
# ignored by git).
MANIFEST="${PROJECT_ROOT}/fluvel.ci.json"
METAINFO="${PROJECT_ROOT}/metainfo.ci.xml"

echo "===> Fluvel Set ${VERSION} (${COMMIT}, ${ORIGIN})"

# -------- Manifest and metadata --------
# sed replacement strings: escape the characters sed would read as special.
escape() {
    printf '%s' "$1" | sed 's/[\/&|]/\\&/g'
}

sed -e "s|__SOURCE_ROOT__|$(escape "$PROJECT_ROOT")|g" \
    -e "s|__APP_VERSION__|$(escape "$VERSION")|g" \
    -e "s|__CI_COMMIT__|$(escape "$COMMIT")|g" \
    -e "s|__BUILD_TIMESTAMP__|$(escape "$(date -u +"%Y-%m-%d %H:%M:%S")")|g" \
    -e "s|__BUILD_ORIGIN__|$(escape "$ORIGIN")|g" \
    "${PROJECT_ROOT}/packaging/flatpak/fluvel.json" > "$MANIFEST"

sed -e "s|@PROJECT_VERSION@|$(escape "$VERSION")|g" \
    -e "s|@FLUVEL_RELEASE_DATE@|$(date +%Y-%m-%d)|g" \
    "${PROJECT_ROOT}/packaging/linux/${APP_ID}.metainfo.xml.in" > "$METAINFO"

# -------- Build --------
# As root (the workflows), the runtime is the one of the system installation;
# otherwise, the one of the user, installed from flathub when it is missing.
builder_options=(--force-clean --state-dir="${WORK_DIR}/state")

if [ "$(id -u)" -ne 0 ]; then
    # The flathub remote of the user, from which the runtime is installed: a
    # remote of the system installation is not seen by --user.
    flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo

    builder_options+=(--user --install-deps-from=flathub)
fi

cd "$PROJECT_ROOT"

if [ "$INSTALL" -eq 1 ]; then
    flatpak-builder "${builder_options[@]}" --install "${WORK_DIR}/build" "$MANIFEST"
    echo "===> Installed: flatpak run ${APP_ID}"
    exit 0
fi

REPO="${WORK_DIR}/repo"

flatpak-builder "${builder_options[@]}" --repo="$REPO" "${WORK_DIR}/build" "$MANIFEST"
# The bundle holds the application, not the KDE runtime it needs: it names
# flathub as the place of the runtime, so that the software centers (Discover,
# GNOME Software) and flatpak install can fetch it, and add flathub when it is
# missing.
flatpak build-bundle --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo \
    "$REPO" "$OUTPUT" "$APP_ID"

echo "===> Done: ${OUTPUT}"
echo "     Install it with: flatpak install --user ${OUTPUT}"
