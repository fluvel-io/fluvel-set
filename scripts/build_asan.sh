#!/usr/bin/env bash
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy
#
# Builds the application with AddressSanitizer, LeakSanitizer and UndefinedBehaviorSanitizer.
# The options (--ui qml, --gcc...) are those of sanitizer.sh.

exec "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/sanitizer.sh" build asan "$@"
