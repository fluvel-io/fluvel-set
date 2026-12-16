#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""Write a readable summary of test reports (JUnit XML) in Markdown.

Usage: test-summary.py <title> <report> [<report>...]  >> "$GITHUB_STEP_SUMMARY"

A <report> is a JUnit XML file, or a folder whose *.xml files are the reports:
pytest writes them with --junitxml, and QtTest with -o <file>,junitxml.

A green mark at the end of a workflow does not say what was tested. The summary
says it: the totals, the tests of each file or class (cases of a parametrized
test counted together), and what failed or was skipped. It is shown on the page
of the workflow run.

The script never fails the job: it only reports. A missing report is written in
the summary, since it means that no test ran.
"""

import sys
import xml.etree.ElementTree as ET
from collections import defaultdict
from pathlib import Path

MAX_FAILURE_LINES = 12

# The setup and cleanup steps that QtTest reports as test cases: they test nothing by themselves.
QT_FIXTURES = {"initTestCase", "cleanupTestCase", "init", "cleanup"}


def report_files(arguments):
    files = []

    for argument in arguments:
        path = Path(argument)

        if path.is_dir():
            files.extend(sorted(path.glob("*.xml")))
        elif path.is_file():
            files.append(path)

    return files


def read_cases(files):
    """The test cases of the reports: (group, name, status, detail, seconds)."""
    cases = []

    for file in files:
        try:
            root = ET.parse(file).getroot()
        except ET.ParseError:
            print(f"::warning::The test report {file} cannot be read")
            continue

        for case in root.iter("testcase"):
            if case.get("name") in QT_FIXTURES:
                continue

            status = "passed"
            detail = ""

            for kind in ("failure", "error", "skipped"):
                element = case.find(kind)

                if element is not None:
                    status = "failed" if kind in ("failure", "error") else "skipped"
                    detail = element.get("message") or (element.text or "")
                    break

            group = case.get("classname") or file.stem

            cases.append((group, case.get("name", "?"), status, detail, float(case.get("time") or 0)))

    return cases


def test_function(name):
    """test_x[a-b] (pytest) and test_x(row) (QtTest) are cases of test_x."""
    return name.split("[")[0].split("(")[0]


def shorten(text):
    lines = [line for line in text.strip().splitlines() if line.strip()]

    shown = "\n".join(lines[:MAX_FAILURE_LINES])

    if len(lines) > MAX_FAILURE_LINES:
        shown += f"\n... ({len(lines) - MAX_FAILURE_LINES} more lines)"

    return shown


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)

    title = sys.argv[1]
    files = report_files(sys.argv[2:])
    cases = read_cases(files)

    print(f"## {title}\n")

    if not cases:
        print("**No test report was found: no test ran, or it stopped before writing one.**")
        return

    counts = defaultdict(int)
    by_group = defaultdict(list)

    for case in cases:
        counts[case[2]] += 1
        by_group[case[0]].append(case)

    seconds = sum(case[4] for case in cases)

    print(
        f"**{counts['passed']} passed**, {counts['failed']} failed, "
        f"{counts['skipped']} skipped, in {seconds:.1f} s ({len(cases)} test cases).\n"
    )

    print("| Tests of | Cases | Passed | Failed | Skipped |")
    print("|---|--:|--:|--:|--:|")

    for group in sorted(by_group):
        group_cases = by_group[group]
        statuses = [case[2] for case in group_cases]

        print(
            f"| `{group}` | {len(group_cases)} | {statuses.count('passed')} | "
            f"{statuses.count('failed')} | {statuses.count('skipped')} |"
        )

    print()

    for status, heading in (("failed", "Failed"), ("skipped", "Skipped")):
        selected = [case for case in cases if case[2] == status]

        if not selected:
            continue

        print(f"### {heading}\n")

        for group, name, _, detail, _ in selected:
            print(f"- `{group}::{name}`")

            if detail.strip():
                print("\n  ```\n  " + shorten(detail).replace("\n", "\n  ") + "\n  ```\n")

        print()

    print("### What was tested\n")

    for group in sorted(by_group):
        functions = defaultdict(list)

        for case in by_group[group]:
            functions[test_function(case[1])].append(case)

        print(f"<details><summary><code>{group}</code>: {len(functions)} tests</summary>\n")

        for function in sorted(functions):
            cases_of_function = functions[function]
            marks = {case[2] for case in cases_of_function}

            mark = "✖" if "failed" in marks else "⏭" if marks == {"skipped"} else "✔"

            note = f" ({len(cases_of_function)} cases)" if len(cases_of_function) > 1 else ""

            print(f"- {mark} `{function}`{note}")

        print("\n</details>\n")


if __name__ == "__main__":
    main()
