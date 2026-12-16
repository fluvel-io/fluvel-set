#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

COMMIT_SHORT=${GITHUB_SHA::8}
BRANCH_NAME=${GITHUB_REF_NAME}
BUILD_DATE=$(date -u +"%Y-%m-%dT%H:%M:%SZ")

cat > latest.json <<EOF
{
  "version": "$VERSION",
  "branch": "$BRANCH_NAME",
  "commit": "$COMMIT_SHORT",
  "date": "$BUILD_DATE",

  "windows": {
    "installer": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-win64-installer.exe",
    "portable": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-win64-portable.zip"
  },

  "macos": {
    "dmg": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-macos.dmg"
  },

  "linux": {
    "appimage": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-linux.AppImage",
    "flatpak": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-linux.flatpak",
    "deb": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-linux-amd64.deb"
  },

  "android": {
    "apk": "https://github.com/fluvel-io/fluvel-set/releases/download/latest/FluvelSet-android-arm64.apk"
  },

  "checksums": $ALL_CHECKSUMS
}
EOF
