#!/usr/bin/env python3
# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""
Timing of the 2D active contour, to check that a refactoring does not slow it down.

The reference tests (tests/python/test_active_contour_reference.py) prove that the
results do not change, not that the time does not. This script runs the same cases
and reports the time of each one, so that two builds can be compared.

The timings are only meaningful with a Release build of the bindings, which is not
what scripts/build_bindings.sh builds (Debug, with the asserts):

    cmake -S . -B build-bindings-release -DCMAKE_BUILD_TYPE=Release \\
          -DFLUVEL_BUILD_APP=OFF -DFLUVEL_BUILD_BIND=ON
    cmake --build build-bindings-release

Usage, before and after a change (same machine, nothing else running):

    PYTHONPATH=build-bindings-release/python python scripts/benchmark_active_contour.py --save before.json
    # ... change, rebuild ...
    PYTHONPATH=build-bindings-release/python python scripts/benchmark_active_contour.py --compare before.json

The reported time of a case is the best of several samples, each sample being the
mean of a few calls (so that it lasts long enough to be measured), which is the
least sensitive to the other processes of the machine. It includes the cost of the
Python call (copy of the image and of the result), identical in both builds.
This is not a test: the times depend on the machine, so it never runs in the CI.
"""

import argparse
import json
import sys
import time
from pathlib import Path

TESTS_DIR = Path(__file__).resolve().parents[1] / "tests" / "python"
sys.path.insert(0, str(TESTS_DIR))

import test_active_contour_reference as reference  # noqa: E402  (needs TESTS_DIR in the path)


# A sample lasts at least this long: most cases take a few milliseconds, too short
# to be measured reliably with a single call.
MIN_SAMPLE_SECONDS = 0.05


def best_time_ms(name, repeats):
    image, kwargs = reference._cases()[name]

    def run(calls):
        start = time.perf_counter()
        for _ in range(calls):
            reference.fluvel.active_contour(image, **kwargs)
        return time.perf_counter() - start

    # Number of calls per sample, so that a sample is long enough.
    calls = max(1, int(MIN_SAMPLE_SECONDS / max(run(1), 1e-6)) + 1)

    best = min(run(calls) for _ in range(repeats))

    return best / calls * 1000.0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--repeats", type=int, default=7, help="samples per case (default: 7)")
    parser.add_argument("--save", metavar="FILE", help="write the timings to FILE")
    parser.add_argument("--compare", metavar="FILE", help="compare with timings saved before")
    options = parser.parse_args()

    previous = json.loads(Path(options.compare).read_text()) if options.compare else None

    # Warm-up: first call loads the module code and fills the caches.
    reference.fluvel.active_contour(*[reference._cases()[reference.CASE_NAMES[0]][0]])

    timings = {}
    width = max(len(name) for name in reference.CASE_NAMES)

    header = f"{'case':<{width}}  {'ms':>9}"
    if previous:
        header += f"  {'before':>9}  {'ratio':>6}"
    print(header)

    for name in reference.CASE_NAMES:
        timings[name] = best_time_ms(name, options.repeats)
        line = f"{name:<{width}}  {timings[name]:>9.2f}"

        if previous and name in previous:
            line += f"  {previous[name]:>9.2f}  {timings[name] / previous[name]:>6.2f}"

        print(line)

    total = sum(timings.values())
    line = f"{'total':<{width}}  {total:>9.2f}"

    if previous:
        before = sum(previous[name] for name in timings if name in previous)
        line += f"  {before:>9.2f}  {total / before:>6.2f}"

    print(line)

    if options.save:
        Path(options.save).write_text(json.dumps(timings, indent=2, sort_keys=True) + "\n")
        print(f"timings written to {options.save}")


if __name__ == "__main__":
    main()
