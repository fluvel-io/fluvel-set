// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_view.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>

namespace fluvel_ip
{

/**
 * @brief Measures that compare two masks (binary volumes) of the same grid.
 *
 * Distances are in the unit of the voxel spacing (millimeters for most files). A measure that
 * cannot be defined is NaN: the overlap measures when both masks are empty, the distances when
 * a mask is empty.
 */
struct MaskComparison
{
    std::size_t voxelsA{0};      ///< Voxels inside the first mask.
    std::size_t voxelsB{0};      ///< Voxels inside the second mask.
    std::size_t intersection{0}; ///< Voxels inside both masks.

    double volumeA{0.0}; ///< Volume of the first mask (voxels x volume of a voxel).
    double volumeB{0.0}; ///< Volume of the second mask.

    double dice{0.0};    ///< 2 |A n B| / (|A| + |B|).
    double jaccard{0.0}; ///< |A n B| / |A u B|.

    double hausdorff{0.0};        ///< Largest distance between the surfaces.
    double hausdorffQuantile{0.0}; ///< Quantile of the distances between the surfaces (HD95).
    double meanSurfaceDistance{0.0}; ///< Mean distance between the surfaces (ASSD).
};

/**
 * @brief Tells whether to go on: called now and then, returning false cancels the computation.
 */
using MaskComparisonProgress = std::function<bool()>;

/**
 * @brief Measures of a comparison, and whether the computation went to its end.
 */
struct MaskComparisonResult
{
    MaskComparison measures;
    bool completed{true};
};

/**
 * @brief Compares two masks of the same grid.
 *
 * A voxel is inside a mask when its value is not 0. The surface of a mask is made of its voxels
 * that have a neighbor (among the 6 sharing a face) outside the mask or outside the volume. A
 * mask of depth 1 is an image: its surface is its contour, made of the pixels that have a neighbor
 * (among the 4 sharing an edge) outside the mask or outside the image. The
 * distance from a surface voxel to a surface is measured between voxel centers, exactly, with
 * the spacing of the voxels (an exact Euclidean distance transform, so the cost is linear in the
 * number of voxels). Both directions are measured: the Hausdorff distance is the largest of all
 * these distances, the mean is taken over all of them, and the quantile is the largest of the
 * quantiles of each direction.
 *
 * @param a First mask.
 * @param b Second mask, with the same sizes as @p a.
 * @param spacing Distance between voxels.
 * @param quantile Quantile of the distances, in [0, 1] (0.95 for HD95).
 * @param goOn Optional function called now and then, which can cancel the computation.
 *
 * @return The measures, with @c completed false when the computation was cancelled (the measures
 *         that need the distances are then NaN).
 * @param width Width of the masks, in voxels.
 * @param height Height of the masks, in voxels.
 * @param depth Depth of the masks, in voxels (1 for an image).
 */
MaskComparisonResult compareMasks(const std::uint8_t* a, const std::uint8_t* b, int width,
                                  int height, int depth, const VoxelSpacing& spacing,
                                  double quantile = 0.95, const MaskComparisonProgress& goOn = {});

} // namespace fluvel_ip
