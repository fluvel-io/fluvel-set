# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

# Craft blueprint of Fluvel Set, used by .github/workflows/android.yml.

import info
import os

from Package.CMakePackageBase import CMakePackageBase


class subinfo(info.infoclass):

    def setTargets(self):
        self.displayName = "Fluvel Set"
        self.description = "Image and video segmentation with level-set active contours"

    def setDependencies(self):
        self.buildDependencies["kde/frameworks/extra-cmake-modules"] = None

        self.runtimeDependencies["libs/qt6/qtbase"] = None
        self.runtimeDependencies["libs/qt6/qtdeclarative"] = None
        self.runtimeDependencies["libs/qt6/qtmultimedia"] = None
        self.runtimeDependencies["libs/qt6/qtsvg"] = None
        # For LinguistTools, which builds the translations.
        self.runtimeDependencies["libs/qt6/qttools"] = None
        self.runtimeDependencies["kde/frameworks/tier1/kirigami"] = None


class Package(CMakePackageBase):

    def configure(self):
        # The CI requires the optional dependencies: what Android does not have is
        # switched off here.
        self.subinfo.options.configure.args += [
            "-DFLUVEL_ENABLE_VIDEO_EXPORT=OFF",
            "-DFLUVEL_ENABLE_VOLUME_SESSION=OFF",
            "-DFLUVEL_BUILD_TESTS=OFF",
            "-DFLUVEL_BUILD_ORIGIN=GitHub Actions",
        ]

        commit = os.environ.get("FLUVEL_GIT_COMMIT", "")

        if commit:
            self.subinfo.options.configure.args += [
                "-DFLUVEL_GIT_COMMIT=%s" % commit
            ]

        code = os.environ.get("FLUVEL_VERSION_CODE", "")

        if code:
            self.subinfo.options.configure.args += [
                "-DFLUVEL_ANDROID_VERSION_CODE=%s" % code
            ]

        return super().configure()
