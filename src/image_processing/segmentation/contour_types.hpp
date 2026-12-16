// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "grid.hpp"
#include "neighborhood.hpp"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Discrete values of the level-set function.
 *
 * The level-set is represented using 4 discrete states:
 * - InsideRegion: strictly inside the contour
 * - InteriorBoundary: inner boundary (Lin)
 * - ExteriorBoundary: outer boundary (Lout)
 * - OutsideRegion: strictly outside the contour
 *
 * @note The zero level-set is conceptual and not explicitly stored.
 */
enum class PhiValue : int8_t
{
    InsideRegion = -3,     ///< Inside region
    InteriorBoundary = -1, ///< Inner boundary (Lin)
    ExteriorBoundary = 1,  ///< Outer boundary (Lout)
    OutsideRegion = 3      ///< Outside region
};

/**
 * @brief Discrete level-set representation, on a grid of N dimensions.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
using DiscreteLevelSetND = Grid<PhiValue, N>;

/// Discrete level-set of a 2D image.
using DiscreteLevelSet = DiscreteLevelSetND<2>;

namespace phi_value
{

/**
 * @brief Get the sign of a PhiValue.
 *
 * @param v Phi value.
 * @return -1 for inside, +1 for outside.
 */
constexpr int phiSign(PhiValue v);

/**
 * @brief Check if a value is inside the contour.
 */
constexpr bool isInside(PhiValue v);

/**
 * @brief Check if a value is outside the contour.
 */
constexpr bool isOutside(PhiValue v);

/**
 * @brief Check if two values are on opposite sides of the contour.
 */
constexpr bool differentSide(PhiValue a, PhiValue b);

/**
 * @brief Discrete sign of level-set function.
 *
 * Returns -1 for interior side, +1 for exterior side.
 */
constexpr int phiSign(PhiValue v)
{
    switch (v)
    {
        case PhiValue::InsideRegion:
        case PhiValue::InteriorBoundary:
            return -1;

        case PhiValue::ExteriorBoundary:
        case PhiValue::OutsideRegion:
            return 1;
    }

    assert(false);
    return 0; // unreachable
}

constexpr bool isInside(PhiValue v)
{
    return phiSign(v) < 0;
}

constexpr bool isOutside(PhiValue v)
{
    return !isInside(v);
}

constexpr bool differentSide(PhiValue a, PhiValue b)
{
    return phiSign(a) * phiSign(b) < 0;
}

} // namespace phi_value

/**
 * @brief Mask of the region delimited by the contour of a level-set.
 *
 * A pixel is inside the contour when its phi value is negative (inside region and inner
 * boundary): it is 255 in the mask, and the other pixels are 0.
 *
 * @param phi Level-set of a 2D image.
 * @return The pixels of the mask, row by row (width x height values).
 */
inline std::vector<std::uint8_t> maskFromPhi(const DiscreteLevelSet& phi)
{
    const std::size_t count = static_cast<std::size_t>(phi.width()) * phi.height();
    const PhiValue* values = phi.data();

    std::vector<std::uint8_t> mask(count);

    for (std::size_t i = 0; i < count; ++i)
        mask[i] = phi_value::isInside(values[i]) ? 255 : 0;

    return mask;
}

/**
 * @brief Discrete speed direction for contour evolution.
 *
 * Represents the direction of motion of a contour point.
 */
enum class SpeedValue : int8_t
{
    GoInward = -1, ///< Move toward inside
    NoMove = 0,    ///< No movement
    GoOutward = 1  ///< Move toward outside
};

namespace speed_value
{

/**
 * @brief Convert an integer speed to a discrete speed value.
 *
 * @param speed Signed speed value.
 * @return Corresponding discrete speed.
 */
constexpr SpeedValue getDiscreteSpeed(int64_t speed);

constexpr SpeedValue getDiscreteSpeed(int64_t speed)
{
    if (speed < 0)
        return SpeedValue::GoInward;
    if (speed > 0)
        return SpeedValue::GoOutward;
    return SpeedValue::NoMove;
}

} // namespace speed_value

/**
 * @brief Represents a point belonging to a contour, in a grid of N dimensions.
 *
 * Stores:
 * - spatial coordinates,
 * - current evolution speed (direction).
 *
 * ContourPoint is the 2D point, ContourPoint3D the 3D one.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class ContourPointND
{
    static_assert(N >= 2, "A contour point has at least 2 dimensions");

    /// True if the types are N values convertible to int.
    template <typename... Ints>
    static constexpr bool kAreCoordinates =
        sizeof...(Ints) == static_cast<std::size_t>(N) && (std::convertible_to<Ints, int> && ...);

public:
    /**
     * @brief Construct a contour point from coordinates, e.g. ContourPoint(x, y).
     */
    template <typename... Ints>
        requires(kAreCoordinates<Ints...>)
    ContourPointND(Ints... coordinates)
        : position_{static_cast<int>(coordinates)...}
        , speed_(SpeedValue::NoMove)
    {
    }

    /**
     * @brief Construct a contour point from its coordinates in an array.
     */
    explicit ContourPointND(const Offset<N>& position)
        : position_(position)
        , speed_(SpeedValue::NoMove)
    {
    }

    /**
     * @brief Construct a contour point from a 2D point.
     */
    ContourPointND(const Point2D_i& p)
        requires(N == 2)
        : position_{p.x, p.y}
        , speed_(SpeedValue::NoMove)
    {
    }

    /**
     * @brief Get position as a 2D point.
     */
    Point2D_i pos() const noexcept
        requires(N == 2)
    {
        return {position_[0], position_[1]};
    }

    /**
     * @brief Get position as an array of coordinates.
     */
    const Offset<N>& position() const noexcept
    {
        return position_;
    }

    /**
     * @brief Get x coordinate.
     */
    int x() const noexcept
    {
        return position_[0];
    }

    /**
     * @brief Get y coordinate.
     */
    int y() const noexcept
    {
        return position_[1];
    }

    /**
     * @brief Get z coordinate.
     */
    int z() const noexcept
        requires(N >= 3)
    {
        return position_[2];
    }

    /**
     * @brief Get current speed value.
     */
    SpeedValue speed() const noexcept
    {
        return speed_;
    }

    /**
     * @brief Set the speed value.
     */
    void setSpeed(SpeedValue s) noexcept
    {
        speed_ = s;
    }

    /**
     * @brief Equality comparison (the speed is not compared).
     */
    bool operator==(const ContourPointND& other) const noexcept
    {
        return position_ == other.position_;
    }

    /**
     * @brief Inequality comparison.
     */
    bool operator!=(const ContourPointND& other) const noexcept
    {
        return !(*this == other);
    }

private:
    /// Coordinates (x, y, then z in 3D).
    Offset<N> position_{};

    /**
     * @brief Pending speed used by the algorithm to drive contour evolution.
     */
    SpeedValue speed_;
};

/// Contour point of a 2D image.
using ContourPoint = ContourPointND<2>;

/// Contour point of a 3D volume.
using ContourPoint3D = ContourPointND<3>;

/**
 * @brief Contour points of a grid of N dimensions.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
using ContourPointsND = std::vector<ContourPointND<N>>;

using ContourPoints = ContourPointsND<2>;

/**
 * @brief Geometric contour represented as a list of 2D points.
 *
 * Unlike ContourPoints, this type does not store any
 * algorithm-specific information such as contour speed.
 */
using Contour = std::vector<Point2D_i>;

/**
 * @brief Convert a ContourPoint to a 2D point.
 */
constexpr inline Point2D_i toPoint2D(const ContourPoint& point)
{
    return {point.x(), point.y()};
}

/**
 * @brief Pair of contour boundaries associated with a grid domain.
 *
 * Stores the outer and inner contour representations together with
 * the dimensions of the grid on which they are defined.
 *
 * The grid dimensions allow contour-based operations to be performed
 * without requiring access to the underlying phi level-set.
 */
struct ContourPointsSet
{
    ContourPoints outer{};
    ContourPoints inner{};

    int gridWidth{0};
    int gridHeight{0};
};

/**
 * @brief Pixel connectivity used by the algorithm.
 *
 * Determines neighborhood definition:
 * - Four: 4-connected grid (2D)
 * - Eight: 8-connected grid (2D)
 * - Six: 6-connected grid, the neighbors by the faces (3D)
 * - Eighteen: 18-connected grid, the neighbors by the faces and the edges (3D)
 * - TwentySix: 26-connected grid, all the neighbors (3D)
 *
 * The 2D connectivities are the only ones valid in 2D, and the 3D ones in 3D.
 * The values of Four and Eight are stored in the settings: new values are only added
 * at the end.
 */
enum class Connectivity
{
    Four,
    Eight,
    Six,
    Eighteen,
    TwentySix
};

/**
 * @brief Check that a connectivity exists in a grid of N dimensions.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
[[nodiscard]]
constexpr bool isValidConnectivity(Connectivity connectivity) noexcept
{
    static_assert(N == 2 || N == 3, "Connectivities exist for 2D and 3D grids only.");

    if constexpr (N == 2)
    {
        return connectivity == Connectivity::Four || connectivity == Connectivity::Eight;
    }
    else
    {
        return connectivity == Connectivity::Six || connectivity == Connectivity::Eighteen ||
               connectivity == Connectivity::TwentySix;
    }
}

/**
 * @brief Number of neighbors of a point for a connectivity.
 *
 * They are the first entries of neighborOffsets<N, N>(), where the face
 * neighbors come first. A connectivity that does not exist in N dimensions
 * gives the neighbors by the faces.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
[[nodiscard]]
constexpr std::size_t neighborCount(Connectivity connectivity) noexcept
{
    static_assert(N == 2 || N == 3, "Connectivities exist for 2D and 3D grids only.");

    if constexpr (N == 2)
    {
        return connectivity == Connectivity::Eight ? 8 : 4;
    }
    else
    {
        if (connectivity == Connectivity::Eighteen)
            return 18;

        if (connectivity == Connectivity::TwentySix)
            return 26;

        return 6;
    }
}

// The counts are the sizes of the neighbor tables of neighborhood.hpp.
static_assert(neighborCount<2>(Connectivity::Four) == neighborOffsets<2, 1>().size());
static_assert(neighborCount<2>(Connectivity::Eight) == neighborOffsets<2, 2>().size());
static_assert(neighborCount<3>(Connectivity::Six) == neighborOffsets<3, 1>().size());
static_assert(neighborCount<3>(Connectivity::Eighteen) == neighborOffsets<3, 2>().size());
static_assert(neighborCount<3>(Connectivity::TwentySix) == neighborOffsets<3, 3>().size());

/**
 * @brief Convert connectivity to string.
 */
inline constexpr const char* to_string(Connectivity connectivity)
{
    switch (connectivity)
    {
        case Connectivity::Four:
            return "4";
        case Connectivity::Eight:
            return "8";
        case Connectivity::Six:
            return "6";
        case Connectivity::Eighteen:
            return "18";
        case Connectivity::TwentySix:
            return "26";
    }

    return "4";
}

/**
 * @brief Parse connectivity from string.
 */
inline Connectivity connectivityFromString(std::string_view c)
{
    if (c == "4")
        return Connectivity::Four;
    if (c == "8")
        return Connectivity::Eight;
    if (c == "6")
        return Connectivity::Six;
    if (c == "18")
        return Connectivity::Eighteen;
    if (c == "26")
        return Connectivity::TwentySix;

    return Connectivity::Four;
}

} // namespace fluvel_ip
