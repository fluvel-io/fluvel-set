#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Prints the reference of the Qt builder image for the current Dockerfile.
#
# The tag ends with a hash of the Dockerfile: changing the Dockerfile gives a new tag, so the image
# is rebuilt when it is needed, whatever the branch or the way the workflow was started.
#
# Usage: IMAGE=$(.github/scripts/qt-builder-image.sh "$GITHUB_REPOSITORY")
set -euo pipefail

repository="${1:?usage: qt-builder-image.sh <owner/repository>}"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
dockerfile="$root/docker/qt-builder/Dockerfile"

hash="$(sha256sum "$dockerfile" | cut -c1-12)"

echo "ghcr.io/${repository}/qt-builder:qt6.11.3-ubuntu25.10-${hash}"
