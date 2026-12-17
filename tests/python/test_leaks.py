# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""The last test of the run under the sanitizers: is there a leak in the code of Fluvel?

LeakSanitizer looks for the leaks when the process ends, after the report of pytest: a leak
could only be found in a log file. Here it is asked while the tests are still running, once all
the others are done (conftest.py puts this test last), so that a leak is a failed test with its
message, in the output of pytest and in its JUnit file.

The test is skipped when the tests do not run under the sanitizers (the usual run, the wheels).
The leaks of the Python interpreter and of NumPy are ignored, like in
.github/scripts/check-asan-logs.py, which this test uses to filter the report.
"""

import ctypes
import gc
import importlib.util
import os
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
LOG_CHECKER = ROOT / ".github" / "scripts" / "check-asan-logs.py"

# The workflow of the sanitizers runs on Linux. ctypes.CDLL(None), which gives the symbols of the
# process, is not possible on Windows (TypeError).
SANITIZER_PLATFORM = "linux"

LEAK_CHECK_SYMBOL = "__lsan_do_recoverable_leak_check"
LOG_PATH_OPTION = "log_path="

# Lines of the first record of each leak shown in the message of the failure.
MAX_RECORD_LINES = 40


def leak_check_function():
    """The function of the sanitizer runtime that looks for leaks now, or None."""
    if not sys.platform.startswith(SANITIZER_PLATFORM):
        return None

    return getattr(ctypes.CDLL(None), LEAK_CHECK_SYMBOL, None)


def sanitizer_log_prefix():
    """The path that the sanitizer runtime writes its reports to (without the process id)."""
    for option in os.environ.get("ASAN_OPTIONS", "").split(":"):
        if option.startswith(LOG_PATH_OPTION):
            return option[len(LOG_PATH_OPTION) :]

    return None


def load_log_checker():
    spec = importlib.util.spec_from_file_location("check_asan_logs", LOG_CHECKER)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)

    return module


def test_there_is_no_leak_in_the_code_of_fluvel():
    check_leaks = leak_check_function()

    if check_leaks is None:
        pytest.skip("The tests do not run under LeakSanitizer.")

    prefix = sanitizer_log_prefix()

    assert prefix is not None, (
        f"ASAN_OPTIONS has no {LOG_PATH_OPTION}<path>: the report of the leaks cannot be read."
    )

    log = Path(f"{prefix}.{os.getpid()}")
    already_written = log.stat().st_size if log.exists() else 0

    # The objects of Python that are not used any more are not leaks of Fluvel.
    gc.collect()
    check_leaks()

    assert log.exists(), f"The leak check wrote no report: {log} does not exist."

    with log.open("rb") as stream:
        stream.seek(already_written)
        report = stream.read().decode(errors="replace")

    _, _, leaks = load_log_checker().find_fluvel_leaks(report)

    messages = []

    for site, records in leaks.items():
        first = "\n".join(records[0].splitlines()[:MAX_RECORD_LINES])
        messages.append(f"Leak allocated at {site} ({len(records)} record(s)):\n{first}")

    assert not leaks, "Memory leak in the code of Fluvel:\n\n" + "\n\n".join(messages)
