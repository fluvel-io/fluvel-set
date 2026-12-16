# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""
Tests that every script of examples/ runs to the end.

The examples are what a user tries first, so they must keep working with the
bindings. Each script is run as it is, with the windows of OpenCV replaced by
a recorder: nothing is shown, and the test checks that an image was shown.

The scripts run on a copy of examples/ in a temporary folder, because some of
them write their results next to themselves (examples/workflow/output).

Needs OpenCV (installed with the group "bindings" of pyproject.toml). Without it
the tests are skipped, except when FLUVEL_REQUIRE_EXAMPLES is set, as it is in
the workflows that install OpenCV: there a skipped test must not look like a
passing one.

    PYTHONPATH=build-bindings/python python -m pytest tests/python/test_examples.py
"""

import csv
import os
import runpy
import shutil
import sys
from pathlib import Path

import numpy as np
import pytest

fluvel = pytest.importorskip("fluvel")

try:
    import cv2
except ImportError:
    if os.environ.get("FLUVEL_REQUIRE_EXAMPLES"):
        raise

    pytest.skip("OpenCV is not installed", allow_module_level=True)


EXAMPLES_DIR = Path(__file__).resolve().parents[2] / "examples"

# utils.py is the helper of the scripts, not an example.
SCRIPTS = sorted(
    path.relative_to(EXAMPLES_DIR)
    for path in EXAMPLES_DIR.rglob("*.py")
    if path.name != "utils.py" and "output" not in path.parts
)

# The scripts that show nothing: they write their results in files.
WRITES_FILES = {Path("workflow/workflow.py")}


@pytest.fixture
def shown_windows(monkeypatch):
    """Replaces the windows of OpenCV and returns what was shown, by window name."""
    shown = {}

    def imshow(name, image):
        assert isinstance(image, np.ndarray), name
        assert image.size > 0, name
        shown[name] = image

    monkeypatch.setattr(cv2, "imshow", imshow)
    monkeypatch.setattr(cv2, "namedWindow", lambda *args, **kwargs: None)
    monkeypatch.setattr(cv2, "waitKey", lambda *args, **kwargs: -1)
    monkeypatch.setattr(cv2, "destroyAllWindows", lambda *args, **kwargs: None)

    return shown


@pytest.fixture
def examples_copy(tmp_path, monkeypatch):
    """A copy of examples/, with the state of the interpreter put back after the test."""
    copy = tmp_path / "examples"
    shutil.copytree(EXAMPLES_DIR, copy, ignore=shutil.ignore_patterns("output", "__pycache__"))

    # The scripts add their folder to the path and import utils from it.
    monkeypatch.setattr(sys, "path", list(sys.path))
    monkeypatch.delitem(sys.modules, "utils", raising=False)

    yield copy

    sys.modules.pop("utils", None)


def run_example(copy, relative_path):
    script = copy / relative_path

    runpy.run_path(str(script), run_name="__main__")


def test_the_examples_are_found():
    # A wrong path would make the tests below disappear without any failure.
    assert len(SCRIPTS) >= 7
    assert Path("segmentation/active_contour.py") in SCRIPTS


@pytest.mark.parametrize("relative_path", SCRIPTS, ids=lambda path: path.as_posix())
def test_the_example_runs(relative_path, examples_copy, shown_windows):
    run_example(examples_copy, relative_path)

    if relative_path not in WRITES_FILES:
        assert shown_windows, "the example shows no image"


def test_the_workflow_example_writes_its_report(examples_copy, shown_windows):
    run_example(examples_copy, Path("workflow/workflow.py"))

    output = examples_copy / "workflow" / "output" / "dataset_demo"

    with open(output / "metrics.csv", newline="") as f:
        rows = list(csv.DictReader(f))

    # One row per image of the dataset that has a ground truth.
    images = [
        path
        for path in (examples_copy / "resources" / "dataset_demo").glob("*.png")
        if not path.stem.endswith("_gt")
    ]

    assert len(rows) == len(images) > 0

    for row in rows:
        # The scores are ratios.
        assert 0.0 <= float(row["dice"]) <= 1.0
        assert 0.0 <= float(row["iou"]) <= 1.0
        assert float(row["runtime_ms"]) >= 0.0

        assert (output / "masks" / f"{row['image']}_result_mask.png").is_file()
        assert (output / "overlays" / f"{row['image']}_overlay.png").is_file()
