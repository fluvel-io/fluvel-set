// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <array>
#include <cstddef>

namespace fluvel_ip
{

/**
 * @brief 2D integer vector representing a relative offset.
 *
 * This structure is mainly used to encode neighbor displacements
 * in a discrete grid (e.g., for connectivity traversal or kernel iteration).
 */
struct Vec2i
{
    int dx{0}; ///< Horizontal offset (x-axis)
    int dy{0}; ///< Vertical offset (y-axis)
};

/**
 * @brief 4-connectivity neighbors (cardinal directions).
 *
 * Defines offsets for face-adjacent pixels in a 2D grid:
 * - left  (-1,  0)
 * - right ( 1,  0)
 * - up    ( 0, -1)
 * - down  ( 0,  1)
 *
 * Commonly used in:
 * - region growing
 * - contour evolution (Lin / Lout)
 * - morphological operations
 */
constexpr std::array<Vec2i, 4> kNeighbors4{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};

/**
 * @brief Diagonal neighbors complement for 8-connectivity.
 *
 * Provides the diagonal offsets required to extend 4-connectivity
 * to full 8-connectivity:
 * - top-left     (-1, -1)
 * - top-right    ( 1, -1)
 * - bottom-left  (-1,  1)
 * - bottom-right ( 1,  1)
 *
 * Typically used together with kNeighbors4.
 */
constexpr std::array<Vec2i, 4> kNeighbors4Diag{{{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};

/**
 * @brief Check if a pixel is strictly inside the image domain (8-connectivity safe zone).
 *
 * A pixel is considered "fully inside" if all its 8-connected neighbors
 * are guaranteed to lie within image bounds.
 *
 * This allows skipping boundary checks when accessing neighbors,
 * which is useful for performance-critical inner loops.
 *
 * @param x Pixel x-coordinate.
 * @param y Pixel y-coordinate.
 * @param w Image width.
 * @param h Image height.
 *
 * @return true if all 8 neighbors are valid, false otherwise.
 */
[[nodiscard]]
constexpr bool fullyInside8(int x, int y, int w, int h) noexcept
{
    return x > 0 && x + 1 < w && y > 0 && y + 1 < h;
}

/**
 * @brief Relative offset of a neighbor in a grid of N dimensions.
 *
 * Component i is the displacement along axis i (axis 0 is x, axis 1 is y,
 * axis 2 is z).
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
using Offset = std::array<int, static_cast<std::size_t>(N)>;

namespace detail
{

/// 3 to the power n.
constexpr int power3(int n) noexcept
{
    int result = 1;

    for (int i = 0; i < n; ++i)
    {
        result *= 3;
    }

    return result;
}

/// Number of ways to choose k axes among n.
constexpr int binomial(int n, int k) noexcept
{
    int result = 1;

    for (int i = 1; i <= k; ++i)
    {
        result = result * (n - k + i) / i;
    }

    return result;
}

/// Number of neighbors with 1 to maxNonZero non-zero components in n dimensions.
constexpr int neighborCount(int n, int maxNonZero) noexcept
{
    int count = 0;

    for (int k = 1; k <= maxNonZero; ++k)
    {
        count += binomial(n, k) * (1 << k);
    }

    return count;
}

} // namespace detail

/**
 * @brief Face-adjacent neighbors in N dimensions (2N offsets).
 *
 * Generalizes kNeighbors4: for each axis, the negative then the positive
 * displacement. In 2D this gives left, right, up, down, in the same order
 * as kNeighbors4. In 3D it gives the 6 face neighbors.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
[[nodiscard]]
constexpr std::array<Offset<N>, static_cast<std::size_t>(2 * N)> faceOffsets() noexcept
{
    std::array<Offset<N>, static_cast<std::size_t>(2 * N)> result{};

    for (int axis = 0; axis < N; ++axis)
    {
        result[static_cast<std::size_t>(2 * axis)][static_cast<std::size_t>(axis)] = -1;
        result[static_cast<std::size_t>(2 * axis + 1)][static_cast<std::size_t>(axis)] = 1;
    }

    return result;
}

/**
 * @brief Neighbors with at most M non-zero components, in N dimensions.
 *
 * The offsets are in {-1, 0, 1}^N, the zero offset excluded. M selects the
 * connectivity:
 * - M = 1: the face neighbors (4 in 2D, 6 in 3D);
 * - M = 2: plus the neighbors sharing an edge (8 in 2D, 18 in 3D);
 * - M = 3: plus the neighbors sharing a corner (26 in 3D).
 *
 * The face neighbors come first, in the order of faceOffsets(), then the ones
 * with 2 non-zero components, then 3, and so on. Inside a group the axis 0 varies
 * fastest. In 2D, neighborOffsets<2, 2>() is kNeighbors4 followed by
 * kNeighbors4Diag, which is the order in which the algorithm visits them.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 * @tparam M Largest number of non-zero components of an offset (1 = faces, 2 = edges too,
 *         3 = corners too).
 */
template <int N, int M>
[[nodiscard]]
constexpr std::array<Offset<N>, static_cast<std::size_t>(detail::neighborCount(N, M))>
neighborOffsets() noexcept
{
    static_assert(M >= 1 && M <= N, "M must be between 1 and the number of dimensions");

    std::array<Offset<N>, static_cast<std::size_t>(detail::neighborCount(N, M))> result{};
    std::size_t next = 0;

    for (const auto& offset : faceOffsets<N>())
    {
        result[next++] = offset;
    }

    for (int count = 2; count <= M; ++count)
    {
        for (int code = 0; code < detail::power3(N); ++code)
        {
            Offset<N> offset{};
            int rest = code;
            int nonZero = 0;

            for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
            {
                offset[axis] = rest % 3 - 1;
                rest /= 3;

                if (offset[axis] != 0)
                {
                    ++nonZero;
                }
            }

            if (nonZero == count)
            {
                result[next++] = offset;
            }
        }
    }

    return result;
}

/**
 * @brief Check if a point is strictly inside the domain on every axis.
 *
 * Generalizes fullyInside8: all the neighbors of the point, whatever the
 * connectivity, lie within the bounds when this returns true.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 * @param point Coordinates of the point.
 * @param size Size of the domain along each axis.
 */
template <int N>
[[nodiscard]]
constexpr bool fullyInside(const Offset<N>& point, const Offset<N>& size) noexcept
{
    for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
    {
        if (point[axis] <= 0 || point[axis] + 1 >= size[axis])
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief Translate a point by an offset.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 * @param point Coordinates of the point.
 * @param offset Offset to add along each axis.
 */
template <int N>
[[nodiscard]]
constexpr Offset<N> shifted(const Offset<N>& point, const Offset<N>& offset) noexcept
{
    Offset<N> result{};
    for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
    {
        result[axis] = point[axis] + offset[axis];
    }

    return result;
}

/**
 * @brief Check if a point lies within the domain on every axis.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 * @param point Coordinates of the point.
 * @param size Size of the domain along each axis.
 */
template <int N>
[[nodiscard]]
constexpr bool inBounds(const Offset<N>& point, const Offset<N>& size) noexcept
{
    for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
    {
        if (point[axis] < 0 || point[axis] >= size[axis])
        {
            return false;
        }
    }

    return true;
}

namespace detail
{

/// True if the table equals count offsets of the generic table starting at first.
template <std::size_t Count, std::size_t GenericCount>
constexpr bool sameAs2D(const std::array<Vec2i, Count>& table,
                        const std::array<Offset<2>, GenericCount>& generic,
                        std::size_t first) noexcept
{
    for (std::size_t i = 0; i < Count; ++i)
    {
        if (table[i].dx != generic[first + i][0] || table[i].dy != generic[first + i][1])
        {
            return false;
        }
    }

    return true;
}

/// True if no offset is zero and no two offsets are equal.
template <std::size_t Count, std::size_t Dim>
constexpr bool distinctAndNonZero(const std::array<std::array<int, Dim>, Count>& offsets) noexcept
{
    for (std::size_t i = 0; i < Count; ++i)
    {
        bool zero = true;

        for (std::size_t axis = 0; axis < Dim; ++axis)
        {
            zero = zero && offsets[i][axis] == 0;
        }

        if (zero)
        {
            return false;
        }

        for (std::size_t j = i + 1; j < Count; ++j)
        {
            if (offsets[i] == offsets[j])
            {
                return false;
            }
        }
    }

    return true;
}

} // namespace detail

// The generic tables must give exactly the 2D tables above, in the same order: the
// order of the neighbors is the order in which the contour points are processed,
// and the results of the algorithm depend on it.
static_assert(detail::sameAs2D(kNeighbors4, faceOffsets<2>(), 0));
static_assert(detail::sameAs2D(kNeighbors4, neighborOffsets<2, 1>(), 0));
static_assert(detail::sameAs2D(kNeighbors4, neighborOffsets<2, 2>(), 0));
static_assert(detail::sameAs2D(kNeighbors4Diag, neighborOffsets<2, 2>(), 4));
static_assert(fullyInside<2>({1, 1}, {3, 3}) && !fullyInside<2>({0, 1}, {3, 3}) &&
              !fullyInside<2>({1, 2}, {3, 3}));

// 3D: 6, 18 and 26 neighbors, all different, each connectivity extending the previous one.
static_assert(neighborOffsets<3, 1>().size() == 6);
static_assert(neighborOffsets<3, 2>().size() == 18);
static_assert(neighborOffsets<3, 3>().size() == 26);
static_assert(detail::distinctAndNonZero(neighborOffsets<3, 3>()));
static_assert(neighborOffsets<3, 3>()[5] == faceOffsets<3>()[5] &&
              neighborOffsets<3, 3>()[17] == neighborOffsets<3, 2>()[17]);
static_assert(fullyInside<3>({1, 1, 1}, {3, 3, 3}) && !fullyInside<3>({1, 1, 2}, {3, 3, 3}));

} // namespace fluvel_ip
