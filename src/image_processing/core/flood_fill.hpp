// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "grid.hpp"
#include "neighborhood.hpp"

#include <array>
#include <cstddef>
#include <stack>

namespace fluvel_ip
{

/**
 * @brief Replace a value by another in the face-connected region around a seed.
 *
 * The region is filled by scanning segments along the first axis: each segment is
 * filled in one pass, and a seed is stacked for every neighboring segment, on the
 * other axes, that is not filled yet. Only the neighbors by the faces are followed
 * (4-connected in 2D, 6-connected in 3D).
 *
 * The seed itself is not required to hold the target value: the scan starts from the
 * left-most point reachable along the first axis, as the filling of the contour does.
 *
 * @param grid Grid to fill.
 * @param seed Coordinates where the scan starts. Ignored if outside the grid.
 * @param targetValue Value to replace.
 * @param replacementValue New value. Nothing is done if it equals targetValue.
 */
template <typename T, int N>
void floodFill(Grid<T, N>& grid, const Offset<N>& seed, const T& targetValue,
               const T& replacementValue)
{
    if (targetValue == replacementValue || !grid.valid(seed))
        return;

    // Neighboring segments of a segment: one before and one after on each other axis.
    constexpr std::size_t kNeighborSegments = 2 * (static_cast<std::size_t>(N) - 1);

    const Offset<N>& size = grid.extents();

    std::stack<Offset<N>> seedsStack;
    seedsStack.push(seed);

    while (!seedsStack.empty())
    {
        // unstack the top seed
        const Offset<N> topSeed = seedsStack.top();
        seedsStack.pop();

        // start at the left-most point of the seed
        Offset<N> current = topSeed;
        while (current[0] > 0)
        {
            Offset<N> previous = current;
            --previous[0];

            if (grid.at(previous) != targetValue)
                break;

            current = previous;
        }

        // For each neighboring segment: is a seed already stacked for the run of
        // target values we are walking along?
        std::array<bool, kNeighborSegments> spanning{};

        // points are treated segment-wise along the first axis
        while (current[0] < size[0] && grid.at(current) == targetValue)
        {
            grid.at(current) = replacementValue;

            for (std::size_t k = 0; k < kNeighborSegments; ++k)
            {
                const std::size_t axis = 1 + k / 2;
                const int step = (k % 2 == 0) ? -1 : 1;

                Offset<N> neighbor = current;
                neighbor[axis] += step;

                if (neighbor[axis] < 0 || neighbor[axis] >= size[axis])
                    continue;

                const bool isTarget = grid.at(neighbor) == targetValue;

                if (!spanning[k] && isTarget)
                {
                    seedsStack.push(neighbor);
                    spanning[k] = true;
                }
                else if (spanning[k] && !isTarget)
                {
                    spanning[k] = false;
                }
            }

            ++current[0];
        }
    }
}

} // namespace fluvel_ip
