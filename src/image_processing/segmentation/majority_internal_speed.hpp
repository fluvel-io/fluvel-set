// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "neighborhood.hpp"
#include "speed_model.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Defines the spatial extent of a kernel.
 *
 * This structure describes the bounding box of a kernel in terms of
 * relative offsets along each axis.
 *
 * It is mainly used to quickly check whether a kernel centered at a given
 * position lies entirely inside an image domain.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
struct KernelSupport
{
    Offset<N> minimum{}; ///< Minimum offset along each axis (negative side).
    Offset<N> maximum{}; ///< Maximum offset along each axis (positive side).
};

/**
 * @brief Precomputed ball-shaped kernel for internal smoothing.
 *
 * This structure stores the offsets of a ball-shaped kernel (a disk in 2D)
 * used for internal speed computation (Fint).
 *
 * Offsets are stored in a linearized form (for fast iteration), together with
 * the same offsets per axis (to test that a neighbor exists near the borders),
 * and the bounding box is provided via KernelSupport.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
struct InternalKernel
{
    std::vector<int> offsets{};              ///< Linearized offsets of the kernel.
    std::vector<Offset<N>> displacements{};  ///< The same offsets per axis, in the same order.
    KernelSupport<N> support;              ///< Bounding box of the kernel.

    /**
     * @brief Check if the kernel is fully inside the image domain.
     *
     * This allows avoiding boundary checks when applying the kernel.
     *
     * @param center Coordinates of the center.
     * @param size Size of the domain along each axis.
     * @return true if the kernel is entirely inside the domain.
     */
    constexpr bool fullyInside(const Offset<N>& center, const Offset<N>& size) const
    {
        for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
        {
            if (center[axis] + support.minimum[axis] < 0 ||
                center[axis] + support.maximum[axis] >= size[axis])
            {
                return false;
            }
        }

        return true;
    }
};

/**
 * @brief Build the ball-shaped kernel of a given radius.
 *
 * The offsets are those whose squared norm is at most radius squared, visited
 * with the first axis varying fastest. The linear offsets follow the layout of
 * Grid: axis 0 is contiguous, then axis 1, and so on.
 *
 * @param radius Radius of the kernel.
 * @param extents Size of the grid along each axis (used for linear indexing).
 * @return Precomputed InternalKernel.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
[[nodiscard]]
constexpr InternalKernel<N> makeInternalKernel(int radius, const Offset<N>& extents)
{
    const int side = 2 * radius + 1;

    std::size_t total = 1;
    for (int axis = 0; axis < N; ++axis)
        total *= static_cast<std::size_t>(side);

    InternalKernel<N> kernel;
    kernel.offsets.reserve(total);
    kernel.displacements.reserve(total);

    kernel.support.minimum.fill(radius);
    kernel.support.maximum.fill(-radius);

    for (std::size_t index = 0; index < total; ++index)
    {
        Offset<N> delta{};
        std::size_t rest = index;
        int squaredNorm = 0;

        for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
        {
            delta[axis] = static_cast<int>(rest % static_cast<std::size_t>(side)) - radius;
            rest /= static_cast<std::size_t>(side);
            squaredNorm += delta[axis] * delta[axis];
        }

        if (squaredNorm > radius * radius)
            continue;

        int linear = 0;
        int stride = 1;
        for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
        {
            linear += delta[axis] * stride;
            stride *= extents[axis];
        }

        kernel.offsets.push_back(linear);
        kernel.displacements.push_back(delta);

        for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
        {
            kernel.support.minimum[axis] = std::min(kernel.support.minimum[axis], delta[axis]);
            kernel.support.maximum[axis] = std::max(kernel.support.maximum[axis], delta[axis]);
        }
    }

    return kernel;
}

// The kernel of the 2D disk and of the 3D ball (number of offsets, bounding box).
static_assert(makeInternalKernel<2>(1, {5, 5}).offsets.size() == 5);
static_assert(makeInternalKernel<2>(2, {9, 9}).offsets.size() == 13);
static_assert(makeInternalKernel<3>(1, {5, 5, 5}).offsets.size() == 7);
static_assert(makeInternalKernel<3>(2, {9, 9, 9}).offsets.size() == 33);
static_assert(makeInternalKernel<3>(3, {9, 9, 9}).offsets.size() == 123);
static_assert(makeInternalKernel<3>(2, {9, 9, 9}).support.minimum == Offset<3>{-2, -2, -2});
static_assert(makeInternalKernel<3>(2, {9, 9, 9}).support.maximum == Offset<3>{2, 2, 2});

/**
 * @brief Internal speed model based on majority voting.
 *
 * This class implements an internal smoothing speed (Fint) using
 * a ball-shaped neighborhood (a disk in 2D). The speed is determined by the
 * majority of neighboring points (inside vs outside region).
 *
 * It is typically used in Cycle2 of the active contour algorithm to
 * regularize the contour and enforce smoothness.
 *
 * It does not depend on the image, only on the dimension of the grid.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class MajorityInternalSpeedND : public SpeedModelND<N>
{
public:
    /**
     * @brief Construct the internal speed model.
     *
     * @param radius Radius of the ball-shaped kernel.
     * @param extents Size of the level-set grid (used for offset computation).
     */
    MajorityInternalSpeedND(int radius, const Offset<N>& extents);

    /**
     * @brief Compute internal speed for a contour point.
     *
     * This method evaluates the majority of neighboring points within
     * the kernel and assigns a speed accordingly. Near the borders, only the
     * neighbors that exist take part in the vote.
     *
     * @param point Contour point to update.
     * @param phi Discrete level-set function.
     */
    void computeSpeed(ContourPointND<N>& point, const DiscreteLevelSetND<N>& phi) override;

private:
    const InternalKernel<N> kernel_; ///< Precomputed kernel.
};

/// Internal speed model of 2D images.
using MajorityInternalSpeed = MajorityInternalSpeedND<2>;

extern template class MajorityInternalSpeedND<2>;
extern template class MajorityInternalSpeedND<3>;

} // namespace fluvel_ip
