// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "contour_types.hpp"
#include "grid.hpp"
#include "neighborhood.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Hausdorff distance between two sets of points of a grid, capped at a maximum distance.
 *
 * The stopping condition of the active contour only needs to know whether the distance is below
 * a small threshold, so the distance is not computed beyond @c maxDistance. This keeps the cost
 * proportional to the number of points, whatever the size of the sets: an exact Hausdorff
 * distance between two surfaces of tens of thousands of voxels would compare every pair.
 *
 * The points of one set are marked in a grid. The nearest marked point of every point of the
 * other set is searched among the offsets of a ball, by increasing distance, so a nearby point is
 * found after a few tests. The distances are Euclidean, in grid units.
 *
 * The object keeps its buffers (the mark grid and the offsets of the ball) between two calls.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class BoundedHausdorff
{
public:
    /**
     * @brief Hausdorff distance between two sets of points, capped at @p maxDistance.
     *
     * @param a First set of points, inside the grid.
     * @param b Second set of points, inside the grid.
     * @param extents Size of the grid.
     * @param maxDistance Distance from which the result is no longer computed.
     * @return The distance when it is below @p maxDistance, else @p maxDistance. NaN when a set
     *         is empty.
     */
    [[nodiscard]]
    float distance(const ContourPointsND<N>& a, const ContourPointsND<N>& b,
                   const Offset<N>& extents, float maxDistance)
    {
        if (a.empty() || b.empty())
            return std::numeric_limits<float>::quiet_NaN();

        prepare(extents, maxDistance);

        // a -> b
        mark(b, 1);
        const float fromAToB = directedDistance(a, maxDistance);
        mark(b, 0);

        if (fromAToB >= maxDistance)
            return maxDistance;

        // b -> a
        mark(a, 1);
        const float fromBToA = directedDistance(b, maxDistance);
        mark(a, 0);

        return std::max(fromAToB, fromBToA);
    }

private:
    /// Sizes the mark grid and builds the offsets of the ball of radius @p maxDistance.
    void prepare(const Offset<N>& extents, float maxDistance)
    {
        if (marks_.extents() != extents)
        {
            marks_ = Grid<std::uint8_t, N>(extents);
            marks_.fill(0);
        }

        if (maxDistance < ballRadius_ || maxDistance > ballRadius_)
        {
            ballRadius_ = maxDistance;
            buildBall(maxDistance);
        }
    }

    void buildBall(float radius)
    {
        ball_.clear();
        ballNorms_.clear();

        const int reach = static_cast<int>(std::ceil(radius));
        const float radiusSquared = radius * radius;

        // Every offset of the cube [-reach, reach]^N, in lexicographic order.
        Offset<N> offset{};
        offset.fill(-reach);

        while (true)
        {
            float normSquared = 0.f;
            for (int axis = 0; axis < N; ++axis)
                normSquared += static_cast<float>(offset[axis] * offset[axis]);

            if (normSquared < radiusSquared)
                ball_.push_back(offset);

            int axis = 0;
            while (axis < N && ++offset[axis] > reach)
            {
                offset[axis] = -reach;
                ++axis;
            }

            if (axis == N)
                break;
        }

        std::sort(ball_.begin(), ball_.end(),
                  [](const Offset<N>& l, const Offset<N>& r)
                  {
                      return norm2(l) < norm2(r);
                  });

        ballNorms_.reserve(ball_.size());
        for (const Offset<N>& o : ball_)
            ballNorms_.push_back(std::sqrt(static_cast<float>(norm2(o))));
    }

    static int norm2(const Offset<N>& offset)
    {
        int sum = 0;
        for (int axis = 0; axis < N; ++axis)
            sum += offset[axis] * offset[axis];

        return sum;
    }

    void mark(const ContourPointsND<N>& points, std::uint8_t value)
    {
        for (const auto& point : points)
            marks_.at(point.position()) = value;
    }

    /// Largest distance from a point of @p from to the marked points (capped at @p maxDistance).
    float directedDistance(const ContourPointsND<N>& from, float maxDistance) const
    {
        const Offset<N>& extents = marks_.extents();
        float largest = 0.f;

        for (const auto& point : from)
        {
            const Offset<N> position = point.position();
            float nearest = maxDistance;

            for (std::size_t i = 0; i < ball_.size(); ++i)
            {
                const Offset<N> candidate = shifted<N>(position, ball_[i]);

                if (inBounds<N>(candidate, extents) && marks_.at(candidate) != 0)
                {
                    nearest = ballNorms_[i];
                    break;
                }
            }

            // A single point at the maximum distance or farther gives the result.
            if (nearest >= maxDistance)
                return maxDistance;

            largest = std::max(largest, nearest);
        }

        return largest;
    }

    Grid<std::uint8_t, N> marks_;
    std::vector<Offset<N>> ball_{};
    std::vector<float> ballNorms_{};
    float ballRadius_{-1.f};
};

} // namespace fluvel_ip
