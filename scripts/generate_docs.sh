#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds the documentation site: Doxygen (API), then Sphinx, then the assets
# the pages show (GIFs, videos, logo, diagrams).
#
# The same script builds the site the docs workflow publishes, so a local build
# is the same as the published one.
#
# Needed: doxygen, graphviz, python3 and its venv module; Sphinx and its
# extensions are installed in .venv-docs (see setup_venv.sh).
#
# Usage: scripts/generate_docs.sh [options]
#   --output <dir>  folder of the site (default: docs/sphinx/build)
#   --no-open       do not open the site in the browser at the end

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

OUTPUT="${PROJECT_ROOT}/docs/sphinx/build"
OPEN=1

while [ $# -gt 0 ]; do
    case "$1" in
        --output) OUTPUT="$2"; shift 2 ;;
        --no-open) OPEN=0; shift ;;
        *)
            echo "Unknown option: $1 (see the header of $(basename "$0"))" >&2
            exit 2
            ;;
    esac
done

mkdir -p "$OUTPUT"
OUTPUT="$(cd "$OUTPUT" && pwd)"

SPHINX_SOURCE="${PROJECT_ROOT}/docs/sphinx/source"
DOXYGEN_XML_DIR="${PROJECT_ROOT}/docs/xml"
DOXYGEN_HTML_DIR="${PROJECT_ROOT}/docs/html"

cd "$PROJECT_ROOT"

echo "🧹 Cleaning previous build..."

rm -rf "$OUTPUT" "$DOXYGEN_XML_DIR" "$DOXYGEN_HTML_DIR"

# The README is also a page of the site; it refers to assets/, which is copied
# next to the pages below.
echo "📝 Preparing README for Sphinx..."

cp "${PROJECT_ROOT}/README.md" "${SPHINX_SOURCE}/README.md"

# Sphinx and its extensions (the group "docs" of pyproject.toml).
"${SCRIPT_DIR}/setup_venv.sh" docs

VENV="${PROJECT_ROOT}/.venv-docs"

echo "📘 Generating Doxygen XML..."

doxygen "${PROJECT_ROOT}/docs/doxygen/Doxyfile"

if [ ! -d "$DOXYGEN_XML_DIR" ]; then
    echo "❌ Doxygen XML output not found."
    exit 1
fi

# The branch and the commit the pages are generated from, shown at the bottom
# of each page (conf.py). The workflow checks out the branch by its name; a
# local clone can be on a detached commit or have changes not committed.
FLUVEL_DOCS_COMMIT="$(git rev-parse HEAD 2> /dev/null || true)"
FLUVEL_DOCS_BRANCH="${GITHUB_REF_NAME:-$(git rev-parse --abbrev-ref HEAD 2> /dev/null || true)}"
if [ "$FLUVEL_DOCS_BRANCH" = "HEAD" ]; then
    FLUVEL_DOCS_BRANCH=""
fi
FLUVEL_DOCS_MODIFIED=0
if [ -n "$FLUVEL_DOCS_COMMIT" ] && ! git diff --quiet HEAD; then
    FLUVEL_DOCS_MODIFIED=1
fi
export FLUVEL_DOCS_COMMIT FLUVEL_DOCS_BRANCH FLUVEL_DOCS_MODIFIED

# The catalogue of the tests, read from their sources.
echo "🧪 Listing the tests..."

python3 "${SCRIPT_DIR}/list_tests.py"

echo "🌐 Building Sphinx documentation..."

"${VENV}/bin/sphinx-build" -E -a -b html "$SPHINX_SOURCE" "$OUTPUT"

echo "🖼️  Copying assets..."

mkdir -p "${OUTPUT}/assets/gifs" "${OUTPUT}/assets/videos" "${OUTPUT}/assets/logo" \
    "${OUTPUT}/mermaid"
cp assets/gifs/*.gif "${OUTPUT}/assets/gifs/"
cp assets/videos/*.webm "${OUTPUT}/assets/videos/"
cp assets/logo/fluvel.svg "${OUTPUT}/assets/logo/"
cp docs/mermaid/*.svg docs/mermaid/*.mmd "${OUTPUT}/mermaid/"

echo "✅ Documentation built in ${OUTPUT}"

if [ "$OPEN" -eq 1 ]; then
    xdg-open "${OUTPUT}/index.html" > /dev/null 2>&1 || true
fi
