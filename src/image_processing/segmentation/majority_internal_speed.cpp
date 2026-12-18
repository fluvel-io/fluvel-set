// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "majority_internal_speed.hpp"

namespace fluvel_ip
{

template <int N>
MajorityInternalSpeedND<N>::MajorityInternalSpeedND(int radius, const Offset<N>& extents)
    : kernel_(makeInternalKernel<N>(radius, extents))
{
}

template <int N>
void MajorityInternalSpeedND<N>::computeSpeed(ContourPointND<N>& point,
                                              const DiscreteLevelSetND<N>& phi)
{
    // Internal speed Fint is computed using a local majority vote
    // on the interior/exterior labeling of neighboring pixels, as in the
    // reference paper: only the sign of the speed matters, so counting
    // the neighbors is enough.

    // Note: the direction is intentionally inverted.
    // If the neighborhood is mostly inside, the boundary locally
    // protrudes outward and must be pushed outward to smooth curvature.

    const Offset<N>& position = point.position();
    const int base = static_cast<int>(phi.offset(position));

    int neighborOffset;

    int inside = 0;
    int outside = 0;

    if (kernel_.fullyInside(position, phi.extents()))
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
            if (phi.valid(shifted<N>(position, kernel_.displacements[i])))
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

// Only the 2D case exists for now; other dimensions fail at link time.
template class MajorityInternalSpeedND<2>;
template class MajorityInternalSpeedND<3>;

} // namespace fluvel_ip
