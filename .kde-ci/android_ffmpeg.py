# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# Craft switches the FFmpeg backend of Qt Multimedia off on Android, which leaves the
# deprecated native backend. This changes the recipes of KDE before the build, for
# .github/workflows/android.yml. The argument is the "libs" folder of the blueprints.
# Each change must find its text, so that a change of the recipes stops the build
# instead of being ignored.

import sys
from pathlib import Path

libs = Path(sys.argv[1])


def replace(path, old, new):
    text = path.read_text(encoding="utf-8")

    if text.count(old) != 1:
        sys.exit(f"ERROR: {path.name}: expected once: {old!r}")

    path.write_text(text.replace(old, new), encoding="utf-8")


multimedia = libs / "qt6" / "qtmultimedia" / "qtmultimedia.py"

replace(multimedia,
        'if not CraftCore.compiler.platform.isAndroid:\n'
        '            self.runtimeDependencies["libs/ffmpeg"] = None',
        'self.runtimeDependencies["libs/ffmpeg"] = None')
replace(multimedia,
        '"-DQT_FEATURE_ffmpeg=OFF"',
        '"-DQT_FEATURE_ffmpeg=ON", f"-DFFMPEG_DIR={CraftCore.standardDirs.craftRoot()}"')

ffmpeg = libs / "ffmpeg" / "ffmpeg.py"

# A binary built with "nonfree" may not be distributed, and Android needs
# nothing from the GPL parts: build the LGPL version.
replace(ffmpeg, '"--enable-gpl",', '')
replace(ffmpeg, '"--enable-nonfree",', '')
# Hardware decoding of the media files.
replace(ffmpeg, '["--disable-vulkan"]', '["--disable-vulkan", "--enable-jni", "--enable-mediacodec"]')
