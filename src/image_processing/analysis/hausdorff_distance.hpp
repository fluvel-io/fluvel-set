// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "point_containers.hpp"
#include "shape.hpp"

#include <limits>

namespace fluvel_ip
{

/**
 * @brief Exact Hausdorff distance between two shapes.
 *
 * Computes the symmetric Hausdorff distance, max(d(A → B), d(B → A)),
 * with the algorithm of Taha and Hanbury (IEEE PAMI, 2015), which is
 * exact for the maximum:
 * - early breaking of the inner loop,
 * - random sampling of the points,
 * - exclusion of the points shared by both shapes.
 *
 * @note This algorithm discards most of the minimum distances it evaluates: it gives the
 *       maximum only. To compare two masks with the mean or the quantiles of the distances
 *       too, use compareMasks().
 */
class HausdorffDistance
{
public:
    /**
     * @brief Construct the object and compute the distance.
     *
     * The shapes are copied or moved into the object.
     *
     * @param shapeA First shape.
     * @param shapeB Second shape.
     * @param intersectionAB Optional set of points shared by both shapes. Such
     *        points are at distance 0, so they are not evaluated, which speeds
     *        up the computation when the shapes overlap.
     */
    HausdorffDistance(Shape shapeA, Shape shapeB, const PointSet* intersectionAB = nullptr);

    /**
     * @brief Symmetric Hausdorff distance, in pixels.
     *
     * @return max( d(A → B), d(B → A) ), or NaN if a shape is not valid.
     */
    [[nodiscard]]
    float distance() const;

private:
    /**
     * @brief Directed Hausdorff distance from one shape to the other.
     */
    [[nodiscard]]
    float computeDirected(const Shape& fromShape, const Shape& toShape) const;

    Shape shapeA_;
    Shape shapeB_;

    const PointSet* intersectionAB_{nullptr};

    float distanceFromAToB_{std::numeric_limits<float>::quiet_NaN()};
    float distanceFromBToA_{std::numeric_limits<float>::quiet_NaN()};
};

} // namespace fluvel_ip
