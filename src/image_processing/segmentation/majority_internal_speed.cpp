// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "majority_internal_speed.hpp"

namespace fluvel_ip
{

MajorityInternalSpeed::MajorityInternalSpeed(int diskRadius, int gridWidth)
    : kernel_(makeInternalKernelOffsets(diskRadius, gridWidth))
{
}

InternalKernel MajorityInternalSpeed::makeInternalKernelOffsets(int diskRadius, int gridWidth)
{
    const int r = diskRadius;
    const int w = gridWidth;

    InternalKernel kernel;
    kernel.offsets.reserve(static_cast<std::size_t>(2 * r + 1) *
                           static_cast<std::size_t>(2 * r + 1));
    kernel.displacements.reserve(kernel.offsets.capacity());

    kernel.support.minDx = r;
    kernel.support.maxDx = -r;
    kernel.support.minDy = r;
    kernel.support.maxDy = -r;

    for (int dy = -r; dy <= r; ++dy)
    {
        for (int dx = -r; dx <= r; ++dx)
        {
            if (dx * dx + dy * dy <= r * r)
            {
                kernel.offsets.push_back(dy * w + dx);
                kernel.displacements.push_back({dx, dy});

                kernel.support.minDx = std::min(kernel.support.minDx, dx);
                kernel.support.maxDx = std::max(kernel.support.maxDx, dx);
                kernel.support.minDy = std::min(kernel.support.minDy, dy);
                kernel.support.maxDy = std::max(kernel.support.maxDy, dy);
            }
        }
    }

    return kernel;
}

void MajorityInternalSpeed::computeSpeed(ContourPoint& point, const DiscreteLevelSet& phi)
{
    // Internal speed Fint is computed using a local majority vote
    // on the interior/exterior labeling of neighboring pixels.
    // This is equivalent to a smoothed Heaviside convolution
    // described in the reference paper.

    // Note: the direction is intentionally inverted.
    // If the neighborhood is mostly inside, the boundary locally
    // protrudes outward and must be pushed outward to smooth curvature.

    const int base = phi.offset(point.x(), point.y());

    int neighborOffset;

    int inside = 0;
    int outside = 0;

    if (kernel_.fullyInside(point.x(), point.y(), phi.width(), phi.height()))
    {
        // fast path without all neighbors existence checks

        for (int delta : kernel_.offsets)
        {
            neighborOffset = base + delta;

            PhiValue v = phi[neighborOffset];

            if (phi_value::isInside(v))
                ++inside;
            else
                ++outside;
        }
    }
    else
    {
        // Near the borders, only the neighbors that exist take part in the vote.
        // The test is made on the coordinates: a linear offset that stays inside
        // the array can still belong to another row (wrap-around).
        for (std::size_t i = 0; i < kernel_.offsets.size(); ++i)
        {
            const Vec2i& d = kernel_.displacements[i];

            if (phi.valid(point.x() + d.dx, point.y() + d.dy))
            {
                PhiValue v = phi[base + kernel_.offsets[i]];

                if (phi_value::isInside(v))
                    ++inside;
                else
                    ++outside;
            }
        }
    }

    // intentionally inverted, here.
    if (inside > outside)
        point.setSpeed(SpeedValue::GoOutward);
    else if (outside > inside)
        point.setSpeed(SpeedValue::GoInward);
    else
        point.setSpeed(SpeedValue::NoMove);
}

} // namespace fluvel_ip
