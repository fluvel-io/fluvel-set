# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""Conan deployer that copies the license files of the dependencies.

Every Conan package holds the license files of its version in a licenses/
folder. This deployer copies them into <deployer folder>/licenses/<name>-<version>/,
for the libraries that are linked into the application (the tools used only to
build them, such as nasm or pkgconf, are left out).

Usage:
    conan install . --deployer=.github/conan/licenses_deployer.py --deployer-folder=<folder>
"""

import os
import shutil


def deploy(graph, output_folder, **kwargs):
    destination = os.path.join(output_folder, "licenses")

    for require, dependency in graph.root.conanfile.dependencies.items():
        # Build tools are not distributed with the application.
        if require.build:
            continue

        licenses = os.path.join(dependency.package_folder, "licenses")

        if not os.path.isdir(licenses):
            dependency.output.warning("no license files in the package")
            continue

        name = f"{dependency.ref.name}-{dependency.ref.version}"
        shutil.copytree(licenses, os.path.join(destination, name), dirs_exist_ok=True)
