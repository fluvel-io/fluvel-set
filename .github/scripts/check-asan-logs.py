#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""Check the sanitizer logs written by the ASan workflows (Python bindings, application tests).

Usage: check-asan-logs.py [--no-leak-report-needed] <log directory> [exit status of the tests]

Python and NumPy are not built with the sanitizers, nor are Qt and the other libraries of the
application tests. The logs of a run of the application tests may have no leak at all: with
--no-leak-report-needed, the absence of a LeakSanitizer report is not an error.

Python and NumPy are not built with the sanitizers: at exit, CPython alone
leaves hundreds of blocks that LeakSanitizer reports as leaks. A LeakSanitizer
suppression file cannot filter them safely: it matches *any* frame of a stack,
so a pattern hiding the interpreter would also hide a real leak of Fluvel made
from a Python call (the interpreter is in its stack too).

The leak records are therefore filtered here instead. A leak is kept when its
allocation stack goes through the code of Fluvel (src/image_processing or
src/bindings), except when it comes from the initialization of the module: the
strings that pybind11 sets on its types at import are kept until the process
exits, on purpose.

Any other report of AddressSanitizer is always an error.

Exit status: 0 when nothing is found, 1 for a finding, 2 when the logs show
that the leak detection did not run (nothing could have been checked). A
process stopped by a sanitizer or by a failing run does not reach the leak
check at exit: when pytest ended with an error, its absence is not reported.
"""

import re
import sys
from pathlib import Path

LEAK_RECORD_START = re.compile(r"\n(?=(?:Direct|Indirect) leak of )")

# The allocation goes through the code of Fluvel.
FLUVEL_FRAME = re.compile(r"/src/(?:image_processing|bindings|app)/|fluvel_ip::")

# One-time initialization of the module at import.
MODULE_INIT_FRAME = re.compile(r"pybind11_(?:init|exec)_fluvel|PyInit_fluvel")

MAX_REPORT_LINES = 300

NO_LEAK_REPORT_NEEDED = "--no-leak-report-needed"

# "#3 0x7f... in function (file:line)": the part after the address.
FRAME_ADDRESS = re.compile(r"^\s*#\d+ 0x[0-9a-f]+ in ")


def allocation_site(record):
    """First frame of the record that belongs to the code of Fluvel."""
    for line in record.splitlines():
        if FLUVEL_FRAME.search(line):
            return FRAME_ADDRESS.sub("", line).strip()

    return "unknown"


def find_fluvel_leaks(text):
    """The leak records of a sanitizer report that come from the code of Fluvel.

    Returns the number of records, the number of those from the initialization of the module
    (ignored) and the leaks of Fluvel, as {allocation site: [records]}. This is also used by
    tests/python/test_leaks.py.
    """
    total = 0
    from_init = 0
    of_fluvel = {}  # allocation site -> [records]

    for record in LEAK_RECORD_START.split(text):
        if not record.startswith(("Direct leak", "Indirect leak")):
            continue

        total += 1

        if not FLUVEL_FRAME.search(record):
            continue

        if MODULE_INIT_FRAME.search(record):
            from_init += 1
            continue

        record = record.split("\nObjects leaked above:")[0]
        of_fluvel.setdefault(allocation_site(record), []).append(record)

    return total, from_init, of_fluvel


def print_report(title, text, limit):
    print(f"::group::{title}")
    lines = text.splitlines()
    print("\n".join(lines[:limit]))
    if len(lines) > limit:
        print(f"... ({len(lines) - limit} more lines, see the uploaded logs)")
    print("::endgroup::")


def main():
    arguments = [argument for argument in sys.argv[1:] if argument != NO_LEAK_REPORT_NEEDED]
    leak_report_needed = len(arguments) == len(sys.argv) - 1

    if len(arguments) not in (1, 2):
        sys.exit(__doc__)

    pytest_failed = len(arguments) == 2 and arguments[1] != "0"

    logs = sorted(path for path in Path(arguments[0]).glob("asan*") if path.is_file())

    errors = 0
    leak_check_ran = False
    leaks_total = 0
    leaks_from_init = 0
    leaks_of_fluvel = {}  # allocation site -> [records]

    for log in logs:
        text = log.read_text(errors="replace")

        if "ERROR: AddressSanitizer" in text:
            errors += 1
            print(f"::error::AddressSanitizer reported an error ({log.name})")
            print_report(f"AddressSanitizer report ({log.name})", text, MAX_REPORT_LINES)

        if "ERROR: LeakSanitizer" not in text:
            continue

        leak_check_ran = True

        total, from_init, of_fluvel = find_fluvel_leaks(text)

        leaks_total += total
        leaks_from_init += from_init

        for site, records in of_fluvel.items():
            leaks_of_fluvel.setdefault(site, []).extend(records)

    print(f"Sanitizer logs: {len(logs)} file(s)")
    leaks_count = sum(len(records) for records in leaks_of_fluvel.values())

    print(
        f"Leak records: {leaks_total} in total, "
        f"{leaks_total - leaks_from_init - leaks_count} outside of Fluvel "
        f"(Python, NumPy, Qt: ignored), {leaks_from_init} from the module initialization "
        f"(ignored), {leaks_count} from Fluvel"
    )

    # One report per allocation site: the same leak is often seen from many
    # different callers.
    for site, records in leaks_of_fluvel.items():
        print(f"::error::Memory leak allocated at {site} ({len(records)} record(s))")
        print_report(f"Leak allocated at {site} (first of {len(records)})", records[0], MAX_REPORT_LINES)

    if errors or leaks_of_fluvel:
        return 1

    if leak_report_needed and not leak_check_ran and not pytest_failed:
        # The interpreter itself always leaves some blocks: no leak report at
        # all means that the leak detection was not active.
        print("::error::No LeakSanitizer report found: the leak detection did not run")
        return 2

    if pytest_failed:
        print("No leak in the code of Fluvel (the tests failed or were stopped, see above).")
        return 0

    print("No error and no leak in the code of Fluvel.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
