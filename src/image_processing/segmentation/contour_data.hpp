// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "contour_types.hpp"
#include "image_view.hpp"

#include <algorithm>
#include <vector>

namespace fluvel_ip
{

template <int N>
class ActiveContourND;

/**
 * @brief Represents the full data structure of an active contour.
 *
 * This class encapsulates:
 * - the discrete level-set function (@c phi),
 * - the outer boundary (Lout),
 * - the inner boundary (Lin).
 *
 * It provides multiple initialization modes:
 * - automatic ellipse initialization,
 * - initialization from a binary image,
 * - initialization from explicit boundary lists.
 *
 * It also ensures consistency between the level-set representation
 * and the boundary lists.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class ContourDataND
{
public:
    /**
     * @brief Construct a contour initialized with a default ellipse.
     *
     * @param phiWidth Width of the domain.
     * @param phiHeight Height of the domain.
     * @param connectivity Neighborhood connectivity (4 or 8).
     */
    ContourDataND(int phiWidth, int phiHeight, Connectivity connectivity = Connectivity::Four)
        requires(N == 2);

    /**
     * @brief Construct a contour initialized with a default ellipse (an ellipsoid in 3D).
     *
     * @param extents Size of the domain along each axis.
     * @param connectivity Neighborhood connectivity.
     */
    explicit ContourDataND(const Offset<N>& extents,
                           Connectivity connectivity = Connectivity::Four);

    /**
     * @brief Construct a contour initialized with an ellipse (an ellipsoid in 3D) that is placed
     *        and sized by the caller.
     *
     * The ellipsoid may go out of the domain: it is then cut by its borders.
     *
     * @param extents Size of the domain along each axis.
     * @param center Center of the ellipsoid, in voxels of the domain.
     * @param radii Semi-axes of the ellipsoid, in voxels (at least 1).
     * @param connectivity Neighborhood connectivity.
     */
    ContourDataND(const Offset<N>& extents, const Offset<N>& center, const Offset<N>& radii,
                  Connectivity connectivity = Connectivity::Four);

    /**
     * @brief Construct contour data from a binary initialization mask.
     *
     * The input image is interpreted as a binary region map.
     * Pixel values greater than or equal to 128 are considered inside,
     * lower values are considered outside.
     *
     * Pixel values are fully copied into the internal phi representation.
     * The provided ImageView is not stored and is only accessed during
     * construction, therefore temporary or short-lived ImageView instances
     * are safe to pass.
     *
     * @param binaryMask Input binary mask used to initialize the contour.
     * @param connectivity Neighborhood connectivity (4 or 8).
     */
    ContourDataND(const ImageView& binaryMask, Connectivity connectivity = Connectivity::Four)
        requires(N == 2);

    /**
     * @brief Construct a contour from explicit boundary lists.
     *
     * @param outerBoundary Exterior boundary (Lout).
     * @param innerBoundary Interior boundary (Lin).
     * @param phiWidth Width of the domain.
     * @param phiHeight Height of the domain.
     * @param connectivity Neighborhood connectivity (4 or 8).
     */
    // NOLINTNEXTLINE(readability-identifier-naming): false positive, ContourPointsND is a type.
    ContourDataND(ContourPointsND<N> outerBoundary, ContourPointsND<N> innerBoundary, int phiWidth,
                  int phiHeight, Connectivity connectivity = Connectivity::Four)
        requires(N == 2);

    /**
     * @brief Construct a contour from explicit boundary lists, on a domain of any dimension.
     *
     * @param outerBoundary Exterior boundary (Lout).
     * @param innerBoundary Interior boundary (Lin).
     * @param extents Size of the domain along each axis.
     * @param connectivity Neighborhood connectivity.
     */
    // NOLINTNEXTLINE(readability-identifier-naming): false positive, ContourPointsND is a type.
    ContourDataND(ContourPointsND<N> outerBoundary, ContourPointsND<N> innerBoundary,
                  const Offset<N>& extents, Connectivity connectivity = Connectivity::Four);

    /**
     * @brief Copy constructor.
     */
    ContourDataND(const ContourDataND& contour);

    /**
     * @brief Move constructor.
     */
    ContourDataND(ContourDataND&& contour) noexcept;

    /// Not assignable (kept explicit: the boundary lists are tied to the phi buffer).
    ContourDataND& operator=(const ContourDataND&) = delete;
    ContourDataND& operator=(ContourDataND&&) = delete;

    ~ContourDataND() = default;

    /**
     * @brief Convert an offset index into 2D coordinates.
     *
     * @param offet Linear offset in the phi buffer.
     * @return Corresponding 2D coordinates.
     */
    Point2D_i coord(size_t offet) const
        requires(N == 2)
    {
        return phi_.coord(offet);
    }

    /**
     * @brief Export the outer boundary as a geometric contour.
     *
     * @return A vector of 2D points representing Lout.
     */
    Contour exportOuterBoundary() const
        requires(N == 2)
    {
        return toContour(outerBoundary_);
    }

    /**
     * @brief Export the inner boundary as a geometric contour.
     *
     * @return A vector of 2D points representing Lin.
     */
    Contour exportInnerBoundary() const
        requires(N == 2)
    {
        return toContour(innerBoundary_);
    }

    /**
     * @brief Access the discrete level-set function.
     */
    DiscreteLevelSetND<N>& phi()
    {
        return phi_;
    }

    /**
     * @brief Const access to the discrete level-set function.
     */
    const DiscreteLevelSetND<N>& phi() const
    {
        return phi_;
    }

    /**
     * @brief Access the outer boundary (Lout).
     */
    ContourPointsND<N>& outerBoundary()
    {
        return outerBoundary_;
    }

    /**
     * @brief Const access to the outer boundary (Lout).
     */
    const ContourPointsND<N>& outerBoundary() const
    {
        return outerBoundary_;
    }

    /**
     * @brief Access the inner boundary (Lin).
     */
    ContourPointsND<N>& innerBoundary()
    {
        return innerBoundary_;
    }

    /**
     * @brief Const access to the inner boundary (Lin).
     */
    const ContourPointsND<N>& innerBoundary() const
    {
        return innerBoundary_;
    }

    /**
     * @brief Check if one of the boundary lists is empty.
     *
     * @return True if either Lout or Lin is empty.
     */
    bool empty() const
    {
        return outerBoundary_.empty() || innerBoundary_.empty();
    }

    /**
     * @brief Check if the contour data is valid.
     *
     * This typically ensures consistency between phi and the boundary lists.
     */
    bool isValid() const;

    /**
     * @brief Get the connectivity used by this contour.
     */
    Connectivity connectivity() const
    {
        return connectivity_;
    }

    /**
     * @brief Check if the domain is too small to be meaningful.
     *
     * @return True if width < 2 or height < 2.
     */
    bool isTrivialDomain() const
    {
        for (const int size : phi_.extents())
        {
            if (size < 2)
                return true;
        }

        return false;
    }

private:
    /**
     * @brief Initialize the contour with a default ellipse.
     *
     * Used when no valid boundary is provided.
     */
    void defineFromEllipse();

    /**
     * @brief Define the contour from the binary mask of the default ellipsoid: centered, with
     *        semi-axes of 0.4 times the size of the axis.
     */
    void defineFromEllipsoid();

    /**
     * @brief Define the contour from the binary mask of an ellipsoid.
     *
     * @param center Center of the ellipsoid, in voxels.
     * @param radii Semi-axes of the ellipsoid, in voxels.
     */
    void defineFromEllipsoid(const Offset<N>& center, const Offset<N>& radii);

    /**
     * @brief Remove redundant points from a boundary.
     *
     * Ensures the contour remains contiguous and minimal.
     */
    void eliminateRedundantPoints(ContourPointsND<N>& boundary, PhiValue regionValue);

    /**
     * @brief Allow ActiveContourND to access internal helpers.
     */
    template <int M>
    friend class ActiveContourND;

    /**
     * @brief Check if a point is redundant in the boundary.
     *
     * A point is redundant if all its neighbors belong to the same region.
     */
    bool isRedundant(const ContourPointND<N>& point) const;

    /**
     * @brief Allocate memory for boundary lists.
     */
    void allocateLists();

    /**
     * @brief Initialize phi and boundaries from a binary level-set.
     */
    void defineListsAndPhiFromBinaryPhi();

    /**
     * @brief Rebuild phi from boundary lists.
     */
    void definePhiFromLists();

    /**
     * @brief Flood fill used during phi reconstruction.
     */
    void floodFill(const Offset<N>& seed, PhiValue targetValue, PhiValue replacementValue);

    /**
     * @brief Remove redundant points in both boundaries if needed.
     */
    void eliminateRedundantPointsIfNeeded();

    /**
     * @brief Convert contour points to a geometric contour.
     */
    static Contour toContour(const ContourPointsND<N>& boundary)
        requires(N == 2);

    /**
     * @brief Check if a vector contains duplicate elements.
     */
    template <typename T>
    static bool hasDuplicates(const std::vector<T>& v);

    DiscreteLevelSetND<N> phi_; ///< Discrete level-set function (4 possible values).

    ContourPointsND<N> outerBoundary_; ///< Exterior boundary (Lout).
    ContourPointsND<N> innerBoundary_; ///< Interior boundary (Lin).

    const Connectivity connectivity_; ///< Pixel connectivity (4- or 8-connected).
};

/**
 * @brief Check if a vector contains duplicate elements.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
template <typename T>
bool ContourDataND<N>::hasDuplicates(const std::vector<T>& v)
{
    // Sorted positions put the duplicates side by side: O(n log n), where comparing every pair
    // took O(n^2) (minutes for the boundaries of a volume in a debug build).
    std::vector<Offset<N>> positions;
    positions.reserve(v.size());

    for (const auto& point : v)
        positions.push_back(point.position());

    std::ranges::sort(positions);

    return std::ranges::adjacent_find(positions) != positions.end();
}

/// Contour data of a 2D image.
using ContourData = ContourDataND<2>;

extern template class ContourDataND<2>;
extern template class ContourDataND<3>;

} // namespace fluvel_ip
