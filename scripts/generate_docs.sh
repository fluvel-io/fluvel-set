#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

SPHINX_SOURCE="$PROJECT_ROOT/docs/sphinx/source"
SPHINX_BUILD="$PROJECT_ROOT/docs/sphinx/build"

DOXYGEN_XML_DIR="$PROJECT_ROOT/docs/xml"
DOXYGEN_HTML_DIR="$PROJECT_ROOT/docs/html"

cd "$PROJECT_ROOT"

echo "🧹 Cleaning previous build..."

rm -rf "$SPHINX_BUILD"
rm -rf "$DOXYGEN_XML_DIR"
rm -rf "$DOXYGEN_HTML_DIR"

echo "📝 Preparing README for Sphinx..."

cp "$PROJECT_ROOT/README.md" \
   "$SPHINX_SOURCE/README.md"

sed -i \
's|assets/gifs/|../../../assets/gifs/|g' \
"$SPHINX_SOURCE/README.md"

sed -i \
's|assets/logo/|../../../assets/logo/|g' \
"$SPHINX_SOURCE/README.md"

# Sphinx and its extensions (the group "docs" of pyproject.toml).
"$SCRIPT_DIR/setup_venv.sh" docs

VENV="$PROJECT_ROOT/.venv-docs"

echo "📘 Generating Doxygen XML..."

doxygen "$PROJECT_ROOT/docs/doxygen/Doxyfile"

if [ ! -d "$DOXYGEN_XML_DIR" ]; then
    echo "❌ Doxygen XML output not found."
    exit 1
fi

if [ ! -d "$DOXYGEN_HTML_DIR" ]; then
    echo "❌ Doxygen HTML output not found."
    exit 1
fi

echo "🌐 Building Sphinx documentation..."

"$VENV/bin/sphinx-build" \
    -E \
    -a \
    -b html \
    "$SPHINX_SOURCE" \
    "$SPHINX_BUILD"

echo "🚀 Opening documentation..."

xdg-open "$SPHINX_BUILD/index.html" > /dev/null 2>&1 || true

echo "✅ Documentation build completed successfully."
