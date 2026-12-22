#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Prints the reference of the Android builder image for the current Dockerfile, as
# qt-builder-image.sh does for the Qt one: the image is rebuilt when its Dockerfile changes.
#
# Usage: IMAGE=$(.github/scripts/android-builder-image.sh "$GITHUB_REPOSITORY")
set -euo pipefail

repository="${1:?usage: android-builder-image.sh <owner/repository>}"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
dockerfile="$root/docker/android-builder/Dockerfile"

hash="$(sha256sum "$dockerfile" | cut -c1-12)"

echo "ghcr.io/${repository}/android-builder:qt6.11-${hash}"
