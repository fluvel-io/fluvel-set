// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_py.hpp"

#include "mask_comparison.hpp"
#include "py_validation.hpp"

#include <pybind11/numpy.h>

#include <string>

namespace
{

constexpr auto kMaskComparisonDoc = R"(

Measures that compare two masks of the same size.

Attributes
----------
dice
    Dice coefficient, 2 |A n B| / (|A| + |B|).

jaccard
    Jaccard index (IoU), |A n B| / |A u B|.

area_a
    Number of pixels inside the first mask.

area_b
    Number of pixels inside the second mask.

intersection
    Number of pixels inside both masks.

hausdorff
    Hausdorff distance between the contours of the masks, in pixels.

hausdorff_quantile
    Quantile of the distances between the contours (HD95 by default),
    in pixels. The quantile is taken in each direction (nearest rank)
    and the larger value is kept.

assd
    Average symmetric surface distance: mean of the distances between
    the contours, in pixels.

Notes
-----
A measure that cannot be defined is NaN: the overlap measures when both
masks are empty, the distances when one mask is empty.

)";

constexpr auto kCompareMasksDoc = R"(

Compare two masks with overlap and distance measures.

The distances are exact and are measured in pixels, between the
contours of the masks: the contour of a mask is made of its pixels
that have a neighbor (among the 4 sharing an edge) outside the mask
or outside the image. A translation between the masks therefore
increases the distances, like in MONAI or MedPy.

Parameters
----------
mask_a
    First mask (uint8, shape (H, W) or (H, W, 1)). A pixel is inside
    the mask when its value is not 0.

mask_b
    Second mask, with the same shape as ``mask_a``.

quantile
    Quantile of the distances between the contours, in [0, 100].

    Typical values are:

    - 95 for HD95
    - 90 for HD90
    - 80 for HD80

Returns
-------
MaskComparison

Examples
--------
>>> result = fluvel.active_contour(image)
>>> measures = fluvel.compare_masks(result.mask, reference_mask)
>>> measures.dice, measures.hausdorff_quantile

)";

struct MaskComparison
{
    double dice;
    double jaccard;
    std::size_t areaA;
    std::size_t areaB;
    std::size_t intersection;
    double hausdorff;
    double hausdorffQuantile;
    double assd;
};

// Mask validated and made contiguous, with its size.
struct PyMask
{
    PyImageArray pixels;
    int width{0};
    int height{0};
};

PyMask toMask(const py::array& mask, const char* name)
{
    PyImageArray pixels = toImageArray(mask);

    if (pixels.ndim() == 3 && pixels.shape(2) != 1)
        throw py::value_error(std::string(name) + " must have the shape (H, W) or (H, W, 1)");

    return PyMask{pixels, static_cast<int>(pixels.shape(1)), static_cast<int>(pixels.shape(0))};
}

} // namespace

void bindMaskComparison(py::module_& m)
{
    py::class_<MaskComparison>(m, "MaskComparison", kMaskComparisonDoc)
        .def_readonly("dice", &MaskComparison::dice)
        .def_readonly("jaccard", &MaskComparison::jaccard)
        .def_readonly("area_a", &MaskComparison::areaA)
        .def_readonly("area_b", &MaskComparison::areaB)
        .def_readonly("intersection", &MaskComparison::intersection)
        .def_readonly("hausdorff", &MaskComparison::hausdorff)
        .def_readonly("hausdorff_quantile", &MaskComparison::hausdorffQuantile)
        .def_readonly("assd", &MaskComparison::assd)
        .def("__repr__",
             [](const MaskComparison& r)
             {
                 return "MaskComparison(dice=" + std::to_string(r.dice) +
                        ", jaccard=" + std::to_string(r.jaccard) +
                        ", area_a=" + std::to_string(r.areaA) +
                        ", area_b=" + std::to_string(r.areaB) +
                        ", hausdorff=" + std::to_string(r.hausdorff) +
                        ", hausdorff_quantile=" + std::to_string(r.hausdorffQuantile) +
                        ", assd=" + std::to_string(r.assd) + ")";
             });

    m.def(
        "compare_masks",

        [](const py::array& maskA, const py::array& maskB, double quantile)
        {
            if (!(quantile >= 0.0 && quantile <= 100.0))
                throw py::value_error("quantile must be in the range [0, 100]");

            const PyMask a = toMask(maskA, "mask_a");
            const PyMask b = toMask(maskB, "mask_b");

            if (a.width != b.width || a.height != b.height)
                throw py::value_error("mask_a and mask_b must have the same shape");

            fluvel_ip::MaskComparisonResult result;

            {
                py::gil_scoped_release release;

                result =
                    fluvel_ip::compareMasks(a.pixels.data(), b.pixels.data(), a.width, a.height, 1,
                                            fluvel_ip::VoxelSpacing{}, quantile / 100.0);
            }

            const fluvel_ip::MaskComparison& r = result.measures;

            return MaskComparison{
                r.dice,         r.jaccard,   r.voxelsA,           r.voxelsB,
                r.intersection, r.hausdorff, r.hausdorffQuantile, r.meanSurfaceDistance};
        },

        py::arg("mask_a"), py::arg("mask_b"), py::arg("quantile") = 95, kCompareMasksDoc);
}
