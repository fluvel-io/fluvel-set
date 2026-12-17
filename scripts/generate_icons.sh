#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

# =========================
# Resolve project root
# =========================
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

# =========================
# Paths
# =========================
SRC="$ROOT_DIR/assets/logo/fluvel.svg"

ICON_DIR="$ROOT_DIR/resources/icons/app"
PACKAGING_DIR="$ROOT_DIR/packaging"

WIN_DIR="$PACKAGING_DIR/windows"
MAC_DIR="$PACKAGING_DIR/macos"
LINUX_DIR="$PACKAGING_DIR/linux"
ANDROID_RES="$PACKAGING_DIR/android/res"
IOS_ICONS="$PACKAGING_DIR/ios/icons"

DOC_DIR="$ROOT_DIR/docs/sphinx/source/_static"
PAGE_DIR="$ROOT_DIR/web"

TMP="$ROOT_DIR/.icon_tmp"

# =========================
# Mobile icons
# =========================
# Shared by Android and iOS.
ICON_BACKGROUND="#121212"

# Android adaptive icon, in dp: a layer of 108, of which the launcher cuts its own shape. The
# logo stays inside the circle of 66 that no shape cuts.
ADAPTIVE_LAYER_DP=108
ADAPTIVE_LOGO_HEIGHT_DP=48

# =========================
# Check dependencies
# =========================
command -v rsvg-convert >/dev/null || {
    echo "Error: rsvg-convert not found"
    exit 1
}

command -v magick >/dev/null || {
    echo "Error: ImageMagick (magick) not found"
    exit 1
}

command -v png2icns >/dev/null || {
    echo "Error: png2icns not found"
    exit 1
}

# =========================
# Check source
# =========================
if [ ! -f "$SRC" ]; then
    echo "Error: SVG source not found: $SRC"
    exit 1
fi

echo "Project root: $ROOT_DIR"

# =========================
# Create directories
# =========================
mkdir -p "$ICON_DIR"
mkdir -p "$WIN_DIR"
mkdir -p "$MAC_DIR"
mkdir -p "$LINUX_DIR"

mkdir -p "$ANDROID_RES/mipmap-mdpi"
mkdir -p "$ANDROID_RES/mipmap-hdpi"
mkdir -p "$ANDROID_RES/mipmap-xhdpi"
mkdir -p "$ANDROID_RES/mipmap-xxhdpi"
mkdir -p "$ANDROID_RES/mipmap-xxxhdpi"

mkdir -p "$IOS_ICONS"

mkdir -p "$TMP"

# =========================
# Runtime SVG icon for application UI
# (About window, image window, camera window)
# =========================
cp "$SRC" \
   "$ICON_DIR/fluvel.svg"

# =========================
# Master PNG
# =========================
echo "Generating master PNG..."

rsvg-convert \
    -w 1024 \
    -h 1024 \
    "$SRC" > "$TMP/master.png"

# =========================
# App icons
# =========================
echo "Generating application PNG icons..."

rsvg-convert -w 16  -h 16  "$SRC" > "$ICON_DIR/fluvel-16.png"
rsvg-convert -w 22  -h 22  "$SRC" > "$ICON_DIR/fluvel-22.png"
rsvg-convert -w 32  -h 32  "$SRC" > "$ICON_DIR/fluvel-32.png"
rsvg-convert -w 48  -h 48  "$SRC" > "$ICON_DIR/fluvel-48.png"
rsvg-convert -w 64  -h 64  "$SRC" > "$ICON_DIR/fluvel-64.png"
rsvg-convert -w 128 -h 128 "$SRC" > "$ICON_DIR/fluvel-128.png"
rsvg-convert -w 256 -h 256 "$SRC" > "$ICON_DIR/fluvel-256.png"
rsvg-convert -w 512 -h 512 "$SRC" > "$ICON_DIR/fluvel-512.png"

# =========================
# Base sizes
# =========================
echo "Generating base PNG sizes..."

cp "$TMP/master.png" "$TMP/1024.png"

rsvg-convert -w 512 -h 512 "$SRC" > "$TMP/512.png"
rsvg-convert -w 256 -h 256 "$SRC" > "$TMP/256.png"
rsvg-convert -w 128 -h 128 "$SRC" > "$TMP/128.png"

# =========================
# Windows ICO
# =========================
echo "Generating Windows ICO..."

magick "$TMP/master.png" \
    -define icon:auto-resize=256,128,64,48,32,16 \
    "$WIN_DIR/Fluvel.ico"

cp "$WIN_DIR/Fluvel.ico" "$ROOT_DIR/resources/platforms/windows/Fluvel.ico"

# =========================
# macOS ICNS
# =========================
echo "Generating macOS ICNS..."

png2icns "$MAC_DIR/Fluvel.icns" \
    "$TMP/1024.png" \
    "$TMP/512.png" \
    "$TMP/256.png" \
    "$TMP/128.png"

# =========================
# Linux / Flatpak
# =========================
echo "Generating Flatpak/Linux icon..."

cp "$SRC" "$LINUX_DIR/io.github.fluvel_io.fluvel-set.svg"

# =========================
# Linux / AppImage
# =========================
echo "Generating AppImage icon..."

cp "$ICON_DIR/fluvel-256.png" \
   "$PACKAGING_DIR/appimage/fluvel.png"

# =========================
# Android
# =========================
echo "Generating Android icons..."

rsvg-convert -w 48  -h 48  "$SRC" > "$ANDROID_RES/mipmap-mdpi/fluvel.png"
rsvg-convert -w 72  -h 72  "$SRC" > "$ANDROID_RES/mipmap-hdpi/fluvel.png"
rsvg-convert -w 96  -h 96  "$SRC" > "$ANDROID_RES/mipmap-xhdpi/fluvel.png"
rsvg-convert -w 144 -h 144 "$SRC" > "$ANDROID_RES/mipmap-xxhdpi/fluvel.png"
rsvg-convert -w 192 -h 192 "$SRC" > "$ANDROID_RES/mipmap-xxxhdpi/fluvel.png"

# Adaptive icon, declared in mipmap-anydpi-v26/fluvel.xml: the logo alone on a transparent
# layer, over a plain background.
adaptive_foreground() {
    local density="$1" percent="$2"
    local layer=$((ADAPTIVE_LAYER_DP * percent / 100))
    local logo=$((ADAPTIVE_LOGO_HEIGHT_DP * percent / 100))

    magick "$TMP/master.png" \
        -trim +repage -resize "x$logo" \
        -background none -gravity center -extent "${layer}x${layer}" \
        "PNG32:$ANDROID_RES/mipmap-$density/fluvel_foreground.png"
}

adaptive_foreground mdpi 100
adaptive_foreground hdpi 150
adaptive_foreground xhdpi 200
adaptive_foreground xxhdpi 300
adaptive_foreground xxxhdpi 400

mkdir -p "$ANDROID_RES/values"
cat > "$ANDROID_RES/values/fluvel_icon_colors.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<!-- Made by scripts/generate_icons.sh. -->
<resources>
    <color name="fluvel_icon_background">$ICON_BACKGROUND</color>
</resources>
EOF

# =========================
# iOS
# =========================
echo "Generating iOS icons..."

# iOS wants an opaque square and rounds its corners itself: the logo is put on a dark
# background, with a margin.
magick "$TMP/master.png" \
    -trim +repage -resize x676 \
    -background "$ICON_BACKGROUND" -gravity center -extent 1024x1024 \
    -alpha remove -alpha off \
    "$TMP/ios.png"

# iPhone
magick "$TMP/ios.png" -resize 120x120 "$IOS_ICONS/AppIcon60x60@2x.png"
magick "$TMP/ios.png" -resize 180x180 "$IOS_ICONS/AppIcon60x60@3x.png"
# iPad
magick "$TMP/ios.png" -resize 152x152 "$IOS_ICONS/AppIcon76x76@2x~ipad.png"
magick "$TMP/ios.png" -resize 167x167 "$IOS_ICONS/AppIcon83.5x83.5@2x~ipad.png"

# =========================
# Web / Documentation assets
# =========================
cp "$SRC" \
   "$DOC_DIR/fluvel.svg"

cp "$WIN_DIR/Fluvel.ico" \
   "$DOC_DIR/favicon.ico"

cp "$SRC" \
   "$PAGE_DIR/fluvel.svg"

cp "$WIN_DIR/Fluvel.ico" \
   "$PAGE_DIR/favicon.ico"

# --- Shared web assets ---
rm -rf "$PAGE_DIR/assets"

cp -r "$ROOT_DIR/assets" \
      "$PAGE_DIR/assets"

# =========================
# Cleanup
# =========================
echo "Cleaning temporary files..."
rm -rf "$TMP"

echo ""
echo "Icons successfully generated."
