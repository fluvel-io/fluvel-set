#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

# =========================
# Resolve project root
# =========================
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

echo "📁 Project root: $ROOT_DIR"

# =========================
# Find Qt tools
# =========================
# Qt: --qt <path>, QT_PATH, or the most recent one in ~/Qt (see find_qt.sh).
source "${SCRIPT_DIR}/find_qt.sh"
fluvel_take_qt_option "$@"
set -- "${FLUVEL_ARGS[@]+"${FLUVEL_ARGS[@]}"}"
fluvel_find_qt

LUPDATE="$QT_BIN_DIR/lupdate"
LRELEASE="$QT_BIN_DIR/lrelease"

if [ ! -x "$LUPDATE" ] || [ ! -x "$LRELEASE" ]; then
    echo "❌ lupdate or lrelease is missing in $QT_BIN_DIR" >&2
    echo "👉 Install the Qt Linguist tools of this Qt, or give another Qt with --qt <path>." >&2
    exit 1
fi

# =========================
# Source directories
# =========================
SRC_DIRS=("src/app" "src/image_processing")

SRC_PATHS=()
for dir in "${SRC_DIRS[@]}"; do
    SRC_PATHS+=("$ROOT_DIR/$dir")
done

# =========================
# Translation directory
# =========================
TS_DIR="$ROOT_DIR/translations"
mkdir -p "$TS_DIR"

# =========================
# Languages (edit here)
# =========================
TS_FILES=(
    "fluvel_fr.ts"
    "fluvel_es.ts"
    "fluvel_de.ts"
    "fluvel_zh_CN.ts"
    "fluvel_pt_BR.ts"
    "fluvel_pt_PT.ts"
    "fluvel_it.ts"
    "fluvel_ru.ts"
    "fluvel_ja.ts"
    "fluvel_ko.ts"
    "fluvel_pl.ts"
    "fluvel_nl.ts"
    "fluvel_tr.ts"
    "fluvel_id.ts"
    "fluvel_vi.ts"
)

# =========================
# Process translations
# =========================
for ts in "${TS_FILES[@]}"; do
    ts_path="$TS_DIR/$ts"
    qm_path="${ts_path%.ts}.qm"

    # Create if missing
    if [ ! -f "$ts_path" ]; then
        echo "🆕 Creating $ts"
        "$LUPDATE" "${SRC_PATHS[@]}" -ts "$ts_path"
    fi

    # Update
    echo "🔄 Updating $ts"
    "$LUPDATE" "${SRC_PATHS[@]}" -no-obsolete -ts "$ts_path"

    # Compile
    echo "⚙️  Compiling $(basename "$qm_path")"
    "$LRELEASE" "$ts_path"
done

echo "✅ Translations updated successfully"
