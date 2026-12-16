#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""Write the catalogue of the automated tests, as a page of the documentation.

Usage: scripts/list_tests.py [output.rst]   (default: docs/sphinx/source/testing/catalogue.rst)

The page lists, for each test file, what it checks: the name of each test
written as a sentence, with the first line of its docstring when it has one.
The sources of the tests are read, not run: nothing has to be built, and the
page cannot be older than the tests. scripts/generate_docs.sh writes it before
Sphinx runs; it is not in the repository.

Two kinds of tests are read:
  tests/python/test_*.py   pytest functions (module docstring, test_* functions)
  tests/app/test_*.cpp     QtTest classes (the functions of the "private slots")
"""

import ast
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT / "docs" / "sphinx" / "source" / "testing" / "catalogue.rst"

# The functions that QtTest calls around the tests: they check nothing by themselves.
QT_FIXTURES = {"initTestCase", "cleanupTestCase", "init", "cleanup"}


def sentence(name):
    """test_the_gil_is_released -> The gil is released; keyIsAHash -> Key is a hash."""
    name = re.sub(r"^test_", "", name)
    name = re.sub(r"(?<=[a-z0-9])(?=[A-Z])", " ", name).replace("_", " ")
    name = re.sub(r"\s+", " ", name).strip()

    return name[:1].upper() + name[1:]


def heading(text, mark):
    return f"{text}\n{mark * len(text)}\n"


def first_paragraph(text):
    if not text:
        return ""

    paragraph = text.strip().split("\n\n")[0]

    return " ".join(line.strip() for line in paragraph.splitlines())


def escape(text):
    """The text of a docstring in a bullet list: the characters that RST reads."""
    return text.replace("\\", "\\\\").replace("*", "\\*").replace("`", "'")


def python_tests():
    """(file, description, [(sentence, detail)]) of each pytest file."""
    files = []

    for path in sorted((ROOT / "tests" / "python").glob("test_*.py")):
        tree = ast.parse(path.read_text(encoding="utf-8"))

        tests = []

        for node in tree.body:
            if isinstance(node, ast.FunctionDef) and node.name.startswith("test_"):
                tests.append((sentence(node.name), first_paragraph(ast.get_docstring(node))))

        files.append((path, first_paragraph(ast.get_docstring(tree)), tests))

    return files


def qt_tests():
    """(file, class, [(sentence, detail)]) of each QtTest program."""
    files = []

    for path in sorted((ROOT / "tests" / "app").glob("test_*.cpp")):
        source = path.read_text(encoding="utf-8")

        class_match = re.search(r"^class\s+(\w+)\s*:\s*public\s+QObject", source, re.M)
        slots_match = re.search(r"private slots:(.*?)^};", source, re.M | re.S)

        if not class_match or not slots_match:
            continue

        tests = []

        for name in re.findall(r"^    void\s+(\w+)\s*\(\s*\)", slots_match.group(1), re.M):
            # name_data() gives the rows of the test name(): not a test of its own.
            if name in QT_FIXTURES or name.endswith("_data"):
                continue

            tests.append((sentence(name), ""))

        files.append((path, class_match.group(1), tests))

    return files


def bullet_list(tests):
    lines = []

    for text, detail in tests:
        line = f"* {escape(text)}"

        if detail:
            line += f". {escape(detail)}"

        lines.append(line)

    return "\n".join(lines) + "\n"


def main():
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_OUTPUT

    python_files = python_tests()
    qt_files = qt_tests()

    python_count = sum(len(tests) for _, _, tests in python_files)
    qt_count = sum(len(tests) for _, _, tests in qt_files)

    parts = [
        ".. This page is written by scripts/list_tests.py from the sources of the tests.\n"
        "   It is not in the repository: do not edit it.\n",
        heading("Catalogue of the tests", "="),
        "What each automated test checks, written from its name. A test that has several\n"
        "cases (parametrized tests, data rows) is listed once: the number of cases of each\n"
        "run is in the summary of the workflow run (see :doc:`index`).\n",
        f"{python_count} test functions in Python, {qt_count} in the application.\n",
        heading("Python bindings (tests/python)", "-"),
    ]

    for path, description, tests in python_files:
        parts.append(heading(f"``{path.relative_to(ROOT).as_posix()}``", "^"))

        if description:
            parts.append(escape(description) + "\n")

        parts.append(bullet_list(tests))

    parts.append(heading("Application (tests/app)", "-"))

    for path, class_name, tests in qt_files:
        parts.append(heading(f"``{path.relative_to(ROOT).as_posix()}``", "^"))
        parts.append(f"Test class ``{class_name}``.\n")
        parts.append(bullet_list(tests))

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(parts), encoding="utf-8")

    print(f"{output}: {python_count} Python tests, {qt_count} application tests")


if __name__ == "__main__":
    main()
