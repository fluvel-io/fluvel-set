# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

"""
Reference results of the active contour.

The other tests check properties of the result (the disk is found, the run is
deterministic, ...). They would not notice a change of the algorithm that keeps
a similar segmentation. These tests record the exact result of a set of runs
and fail when it changes, so that a refactoring of the algorithm can be proven
to leave the 2D result untouched.

Each case is stored as hashes of the result in active_contour_reference.json:

* the region: the mask and the two sets of boundary points, whatever their
  order, plus the number of points;
* the order of the boundary points, which depends on how the lists are
  traversed. It is tested apart, so that a failure tells which of the two
  changed.

Two kinds of images are used:

* synthetic ones, built with integer arithmetic only (not with a random
  generator, whose stream is not guaranteed across versions), where each case
  changes one thing and is meant to give a different result;
* a few real photos of the demo dataset (examples/resources/dataset_demo),
  which exercise the algorithm much harder (textures, thin parts, hundreds of
  iterations). They are decoded by a small reader of 8-bit RGB PNG files, so the
  tests need nothing more than numpy and the pixels cannot depend on an image
  library.

If the result is meant to change, regenerate the reference and review the diff:

    PYTHONPATH=build-bindings/python python tests/python/test_active_contour_reference.py
"""

import functools
import hashlib
import json
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
import pytest

fluvel = pytest.importorskip("fluvel")

REFERENCE_FILE = Path(__file__).with_name("active_contour_reference.json")
DATASET_DIR = Path(__file__).resolve().parents[2] / "examples" / "resources" / "dataset_demo"


#
# Images
#
# The edges are blurred and the noise is strong, so that the result depends on
# the details of the algorithm (the parameters, the color space, the order of
# the traversals). A clean synthetic disk converges to the same region whatever
# the variant, and a reference of it would not detect much.
#


def _noise(height, width, amplitude, phase=1):
    """Deterministic pseudo noise in [-amplitude, amplitude], integers only."""
    y, x = np.mgrid[:height, :width].astype(np.int64)
    value = (
        x * 7 * phase + y * 13 + x * y * 3 + (x ^ y) * 5 + (x * x * 11 + y * y * 17) % 97
    ) % (2 * amplitude + 1)

    return value - amplitude


def _disk_distance(height, width, cy, cx, radius):
    """Signed distance to a disk: negative inside."""
    y, x = np.mgrid[:height, :width]

    return np.sqrt((x - cx) ** 2 + (y - cy) ** 2) - radius


def _channel(distance, low, high, amplitude, phase=1, ramp=10):
    """Level `high` inside, `low` outside, with a blurred edge and noise."""
    inside = np.clip(0.5 - distance / ramp, 0, 1)
    level = low + (high - low) * inside + _noise(*distance.shape, amplitude, phase)

    return np.clip(np.floor(level), 0, 255).astype(np.uint8)


def _gray(distance, low=70, high=150, amplitude=45):
    return _channel(distance, low, high, amplitude)


def _color(distance):
    return np.dstack(
        [
            _channel(distance, 70, 150, 45, phase=1),
            _channel(distance, 150, 90, 45, phase=3),
            _channel(distance, 60, 110, 45, phase=5),
        ]
    )


def disk_gray():
    return _gray(_disk_distance(96, 128, 48, 64, 30))


def disk_color():
    return _color(_disk_distance(96, 128, 48, 64, 30))


def two_disks_gray():
    left = _disk_distance(100, 140, 50, 38, 22)
    right = _disk_distance(100, 140, 50, 100, 22)

    return _gray(np.minimum(left, right))


def ring_gray():
    outer = _disk_distance(110, 110, 55, 55, 42)
    hole = _disk_distance(110, 110, 55, 55, 20)

    return _gray(np.maximum(outer, -hole))


def c_shape_gray():
    body = _disk_distance(100, 100, 50, 50, 40)
    cut = _disk_distance(100, 100, 50, 72, 26)

    return _gray(np.maximum(body, -cut))


def odd_size_gray():
    return _gray(_disk_distance(61, 83, 30, 41, 17))


def low_contrast_gray():
    return _gray(_disk_distance(80, 80, 40, 40, 25), low=100, high=130, amplitude=12)


def initial_rectangle(shape):
    phi = np.zeros(shape, np.uint8)
    phi[20:70, 30:100] = 255

    return phi


def initial_small_disk(shape):
    phi = np.zeros(shape, np.uint8)
    phi[_disk_distance(*shape, 48, 64, 12) < 0] = 255

    return phi


#
# Real images
#


def read_png_rgb(path):
    """Decodes a non-interlaced 8-bit RGB PNG file into an array (height, width, 3)."""
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"{path} is not a PNG file"

    position = 8
    header = None
    compressed = b""

    while position < len(data):
        (length,) = struct.unpack(">I", data[position : position + 4])
        kind = data[position + 4 : position + 8]
        body = data[position + 8 : position + 8 + length]
        position += 12 + length

        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            compressed += body

    width, height, depth, color_type, _, _, interlace = header
    assert (depth, color_type, interlace) == (8, 2, 0), f"{path}: unsupported PNG format"

    stride = width * 3
    raw = zlib.decompress(compressed)
    image = np.zeros((height, stride), np.uint8)
    previous = np.zeros(stride, np.int32)

    for y in range(height):
        start = y * (stride + 1)
        filter_type = raw[start]
        line = np.frombuffer(raw, np.uint8, stride, start + 1).astype(np.int32)

        if filter_type == 0:
            current = line
        elif filter_type == 1:
            current = line.copy()
            for x in range(3, stride):
                current[x] = (current[x] + current[x - 3]) & 255
        elif filter_type == 2:
            current = (line + previous) & 255
        elif filter_type == 3:
            current = line.copy()
            for x in range(stride):
                left = current[x - 3] if x >= 3 else 0
                current[x] = (current[x] + ((left + previous[x]) >> 1)) & 255
        elif filter_type == 4:
            current = line.copy()
            for x in range(stride):
                left = current[x - 3] if x >= 3 else 0
                up = previous[x]
                up_left = previous[x - 3] if x >= 3 else 0
                estimate = left + up - up_left
                da, db, dc = abs(estimate - left), abs(estimate - up), abs(estimate - up_left)
                predictor = left if da <= db and da <= dc else (up if db <= dc else up_left)
                current[x] = (current[x] + predictor) & 255
        else:
            raise AssertionError(f"{path}: unknown PNG filter {filter_type}")

        image[y] = current
        previous = current

    # The files are written as RGB, the bindings read BGR by default.
    return np.ascontiguousarray(image.reshape(height, width, 3)[:, :, ::-1])


@functools.lru_cache(maxsize=None)
def photo(name):
    image = read_png_rgb(DATASET_DIR / f"{name}.png")
    image.flags.writeable = False  # shared between the cases, must stay untouched

    return image


def centered_rectangle(shape, margin=0.25):
    """Initial contour: a rectangle in the middle of the image."""
    height, width = shape[:2]
    top, left = int(height * margin), int(width * margin)

    phi = np.zeros(shape[:2], np.uint8)
    phi[top : height - top, left : width - left] = 255

    return phi


# Photos with an object of a different aspect each: a compact fish, small
# helicopters on a bright sky, an airplane with thin parts, a tree, a bird on a
# textured background, a bunch of berries in a hand.
PHOTOS = [
    "bream_in_basin",
    "b9vehicles_air015",
    "b9vehicles_air018_cropped",
    "100_0109",
    "dscf0459",
    "redberry_rb03",
]


def _params(**kwargs):
    params = fluvel.ActiveContourParams()

    for name, value in kwargs.items():
        setattr(params, name, value)

    return params


def _region(**kwargs):
    params = fluvel.RegionModelParams()

    for name, value in kwargs.items():
        setattr(params, name, value)

    return params


#
# Cases: name -> (image, keyword arguments of fluvel.active_contour)
#


def _cases():
    gray = disk_gray()
    color = disk_color()

    yuv = fluvel.ColorSpaceOption.YUV
    lab = fluvel.ColorSpaceOption.Lab
    luv = fluvel.ColorSpaceOption.Luv

    return {
        "gray_default": (gray, {}),
        "gray_cycle2_disabled": (gray, {"active_contour_params": _params(cycle2_enabled=False)}),
        "gray_long_cycle1": (
            gray,
            {"active_contour_params": _params(Na=50, Ns=5, disk_radius=3)},
        ),
        "gray_short_cycle1": (gray, {"active_contour_params": _params(Na=8, Ns=1)}),
        "gray_big_disk_radius": (gray, {"active_contour_params": _params(disk_radius=4)}),
        "gray_unbalanced_lambdas": (
            gray,
            {"region_model_params": _region(lambda_in=3, lambda_out=1)},
        ),
        "gray_initial_rectangle": (gray, {"phi_mask": initial_rectangle(gray.shape)}),
        "gray_initial_small_disk": (gray, {"phi_mask": initial_small_disk(gray.shape)}),
        "two_disks": (two_disks_gray(), {}),
        "ring": (ring_gray(), {}),
        "c_shape": (c_shape_gray(), {}),
        "odd_size": (odd_size_gray(), {}),
        "low_contrast": (low_contrast_gray(), {}),
        "color_default": (color, {}),
        "color_rgb_order_with_weights": (
            color,
            {
                "channel_order": fluvel.ChannelOrder.RGB,
                "region_model_params": _region(weights=fluvel.Components3i(3, 1, 2)),
            },
        ),
        "color_rgb_order_yuv": (
            color,
            {
                "channel_order": fluvel.ChannelOrder.RGB,
                "region_model_params": _region(color_space=yuv),
            },
        ),
        "color_weights": (
            color,
            {"region_model_params": _region(weights=fluvel.Components3i(3, 1, 2))},
        ),
        "color_yuv": (color, {"region_model_params": _region(color_space=yuv)}),
        "color_lab": (color, {"region_model_params": _region(color_space=lab)}),
        "color_luv": (color, {"region_model_params": _region(color_space=luv)}),
        **_photo_cases(),
    }


def _photo_cases():
    cases = {}

    for name in PHOTOS:
        image = photo(name)

        cases[f"photo_{name}"] = (image, {"phi_mask": centered_rectangle(image.shape)})

    # A few other settings on two photos, to cover the other code paths on real data.
    fish = photo(PHOTOS[0])
    helicopters = photo(PHOTOS[1])
    tree = photo(PHOTOS[3])

    cases["photo_fish_cycle2_disabled"] = (
        fish,
        {
            "phi_mask": centered_rectangle(fish.shape),
            "active_contour_params": _params(cycle2_enabled=False),
        },
    )
    cases["photo_fish_lab"] = (
        fish,
        {
            "phi_mask": centered_rectangle(fish.shape),
            "region_model_params": _region(color_space=fluvel.ColorSpaceOption.Lab),
        },
    )
    cases["photo_helicopters_yuv_rgb_order"] = (
        helicopters,
        {
            "phi_mask": centered_rectangle(helicopters.shape),
            "channel_order": fluvel.ChannelOrder.RGB,
            "region_model_params": _region(color_space=fluvel.ColorSpaceOption.YUV),
        },
    )
    cases["photo_tree_long_cycle1"] = (
        tree,
        {
            "phi_mask": centered_rectangle(tree.shape),
            "active_contour_params": _params(Na=50, Ns=5, disk_radius=3),
        },
    )

    return cases


CASE_NAMES = list(_cases())


#
# Fingerprints
#


def _digest(array):
    array = np.ascontiguousarray(array)

    return hashlib.sha256(array.tobytes()).hexdigest()


def _sorted_points(points):
    points = np.asarray(points, np.int32).reshape(-1, 2)
    order = np.lexsort((points[:, 1], points[:, 0]))

    return points[order]


def fingerprint(name):
    image, kwargs = _cases()[name]
    result = fluvel.active_contour(image, **kwargs)

    return {
        "region": {
            "grid": [int(result.grid_height), int(result.grid_width)],
            "inside_pixels": int((result.mask == 255).sum()),
            "outer_points": int(len(result.outer)),
            "inner_points": int(len(result.inner)),
            "mask": _digest(result.mask),
            "outer_set": _digest(_sorted_points(result.outer)),
            "inner_set": _digest(_sorted_points(result.inner)),
        },
        "order": {
            "outer_sequence": _digest(np.asarray(result.outer, np.int32)),
            "inner_sequence": _digest(np.asarray(result.inner, np.int32)),
        },
    }


def _reference():
    if not REFERENCE_FILE.exists():
        pytest.fail(
            f"{REFERENCE_FILE.name} is missing: run this file as a script to create it"
        )

    return json.loads(REFERENCE_FILE.read_text())


#
# Tests
#


def test_the_reference_covers_every_case():
    assert sorted(_reference()) == sorted(CASE_NAMES)


@pytest.mark.parametrize("name", CASE_NAMES)
def test_the_region_matches_the_reference(name):
    expected = _reference()[name]["region"]

    assert fingerprint(name)["region"] == expected


@pytest.mark.parametrize("name", CASE_NAMES)
def test_the_point_order_matches_the_reference(name):
    expected = _reference()[name]["order"]

    assert fingerprint(name)["order"] == expected


def test_the_variants_give_different_regions():
    """Guards the cases: a variant that changes nothing is not tested by its reference."""
    reference = _reference()

    def mask(name):
        return reference[name]["region"]["mask"]

    variants = {
        "gray_default": [
            "gray_cycle2_disabled",
            "gray_long_cycle1",
            "gray_short_cycle1",
            "gray_big_disk_radius",
            "gray_unbalanced_lambdas",
            "gray_initial_rectangle",
            "gray_initial_small_disk",
        ],
        "photo_bream_in_basin": [
            "photo_fish_cycle2_disabled",
            "photo_fish_lab",
        ],
        "color_default": [
            "color_weights",
            "color_yuv",
            "color_lab",
            "color_luv",
            "color_rgb_order_with_weights",
            "color_rgb_order_yuv",
        ],
    }

    for base, others in variants.items():
        for other in others:
            assert mask(other) != mask(base), f"{other} gives the same region as {base}"

    assert mask("color_rgb_order_with_weights") != mask("color_weights")
    assert mask("color_rgb_order_yuv") != mask("color_yuv")


@pytest.mark.parametrize("name", CASE_NAMES)
def test_every_case_converges_to_a_non_trivial_region(name):
    """Guards the cases themselves: a reference of an empty result proves nothing."""
    region = _reference()[name]["region"]
    height, width = region["grid"]

    assert 0 < region["inside_pixels"] < height * width
    assert region["outer_points"] > 0
    assert region["inner_points"] > 0


#
# Regeneration
#


def regenerate():
    reference = {name: fingerprint(name) for name in CASE_NAMES}

    REFERENCE_FILE.write_text(json.dumps(reference, indent=2, sort_keys=True) + "\n")

    print(f"{len(reference)} cases written to {REFERENCE_FILE}")


if __name__ == "__main__":
    sys.exit(regenerate())
