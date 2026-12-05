// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "boundary_factory.hpp"
#include "contour_data.hpp"
#include "flood_fill.hpp"
#include "neighborhood.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace fluvel_ip
{

template <int N>
BasicContourData<N>::BasicContourData(int phiWidth, int phiHeight, Connectivity connectivity)
    requires(N == 2)
    : BasicContourData(Offset<N>{phiWidth, phiHeight}, connectivity)
{
}

template <int N>
BasicContourData<N>::BasicContourData(const Offset<N>& extents, Connectivity connectivity)
    : phi_(extents)
    , connectivity_(connectivity)
{
    for (const int size : extents)
        assert(size >= 1);

    assert(isValidConnectivity<N>(connectivity_));

    allocateLists();

    if (isTrivialDomain())
    {
        // A zero-initialized phi holds no valid PhiValue: mark everything as outside.
        phi_.fill(PhiValue::OutsideRegion);
        outerBoundary_.clear();
        innerBoundary_.clear();
        return;
    }

    defineFromEllipse();

    // post condition
    assert(isValid());
}

template <int N>
BasicContourData<N>::BasicContourData(const Offset<N>& extents, const Offset<N>& center,
                                      const Offset<N>& radii, Connectivity connectivity)
    : phi_(extents)
    , connectivity_(connectivity)
{
    for (const int size : extents)
        assert(size >= 1);

    assert(isValidConnectivity<N>(connectivity_));

    allocateLists();

    if (isTrivialDomain())
    {
        // A zero-initialized phi holds no valid PhiValue: mark everything as outside.
        phi_.fill(PhiValue::OutsideRegion);
        outerBoundary_.clear();
        innerBoundary_.clear();
        return;
    }

    defineFromEllipsoid(center, radii);

    // post condition
    assert(isValid());
}

template <int N>
BasicContourData<N>::BasicContourData(const ImageView& binaryMask, Connectivity connectivity)
    requires(N == 2)
    : phi_(binaryMask.width(), binaryMask.height())
    , connectivity_(connectivity)
{
    assert(isValidConnectivity<N>(connectivity_));

    for (int y = 0; y < phi_.height(); ++y)
    {
        for (int x = 0; x < phi_.width(); ++x)
        {
            if (binaryMask.at(x, y) >= 128u)
                phi_.at(x, y) = PhiValue::InteriorBoundary;
            else
                phi_.at(x, y) = PhiValue::ExteriorBoundary;
        }
    }

    if (isTrivialDomain())
    {
        outerBoundary_.clear();
        innerBoundary_.clear();
        return;
    }

    defineListsAndPhiFromBinaryPhi();

    if (empty())
        defineFromEllipse();
    else
        eliminateRedundantPointsIfNeeded();

    // post condition
    assert(isValid());
}

template <int N>
BasicContourData<N>::BasicContourData(BasicContourPoints<N> outerBoundary,
                                      BasicContourPoints<N> innerBoundary, int phiWidth,
                                      int phiHeight, Connectivity connectivity)
    requires(N == 2)
    : BasicContourData(std::move(outerBoundary), std::move(innerBoundary),
                       Offset<N>{phiWidth, phiHeight}, connectivity)
{
}

template <int N>
BasicContourData<N>::BasicContourData(BasicContourPoints<N> outerBoundary,
                                      BasicContourPoints<N> innerBoundary,
                                      const Offset<N>& extents, Connectivity connectivity)
    : phi_(extents)
    , outerBoundary_(std::move(outerBoundary))
    , innerBoundary_(std::move(innerBoundary))
    , connectivity_(connectivity)
{
    assert(!outerBoundary_.empty());
    assert(!innerBoundary_.empty());

    for (const int size : extents)
        assert(size >= 1);

    assert(isValidConnectivity<N>(connectivity_));

    allocateLists();

    if (isTrivialDomain())
    {
        // A zero-initialized phi holds no valid PhiValue: mark everything as outside.
        phi_.fill(PhiValue::OutsideRegion);
        outerBoundary_.clear();
        innerBoundary_.clear();
        return;
    }

    if (empty())
        defineFromEllipse();
    else
        definePhiFromLists();

    // post condition
    assert(isValid());
}

template <int N>
BasicContourData<N>::BasicContourData(const BasicContourData& contour)
    : phi_(contour.phi_)
    , outerBoundary_(contour.outerBoundary_)
    , innerBoundary_(contour.innerBoundary_)
    , connectivity_(contour.connectivity_)
{
    allocateLists();
}

template <int N>
BasicContourData<N>::BasicContourData(BasicContourData&& contour) noexcept
    : phi_(std::move(contour.phi_))
    , outerBoundary_(std::move(contour.outerBoundary_))
    , innerBoundary_(std::move(contour.innerBoundary_))
    , connectivity_(contour.connectivity_)
{
    allocateLists();
}

template <int N>
void BasicContourData<N>::allocateLists()
{
    // Size of the boundary of the grid: its perimeter in 2D, its surface in 3D.
    size_t perimeter = 0;
    for (size_t axis = 0; axis < static_cast<size_t>(N); ++axis)
    {
        size_t faceSize = 1;
        for (size_t other = 0; other < static_cast<size_t>(N); ++other)
        {
            if (other != axis)
                faceSize *= static_cast<size_t>(phi_.extents()[other]);
        }

        perimeter += 2 * faceSize;
    }

    const size_t elemAllocSize = 3 * perimeter;

    outerBoundary_.reserve(elemAllocSize);
    innerBoundary_.reserve(elemAllocSize);
}

template <int N>
void BasicContourData<N>::defineFromEllipse()
{
    if constexpr (N == 2)
    {
        auto contourSet =
            BoundaryFactory::generateEllipse(phi_.width(), phi_.height(), 0.8f, 0.8f);

        outerBoundary_ = std::move(contourSet.outer);
        innerBoundary_ = std::move(contourSet.inner);

        definePhiFromLists();
    }
    else
    {
        defineFromEllipsoid();
    }
}

template <int N>
void BasicContourData<N>::defineFromEllipsoid()
{
    // Same size as the 2D ellipse: centered, with semi-axes of 0.4 times the size of the axis.
    const Offset<N>& size = phi_.extents();

    Offset<N> center{};
    Offset<N> radius{};

    for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
    {
        center[axis] = static_cast<int>(std::lround(0.5f * static_cast<float>(size[axis])));
        radius[axis] = std::max(1, static_cast<int>(std::lround(0.4f * static_cast<float>(size[axis]))));
    }

    defineFromEllipsoid(center, radius);
}

template <int N>
void BasicContourData<N>::defineFromEllipsoid(const Offset<N>& center, const Offset<N>& radius)
{
    // Binary mask of the ellipsoid, then the same extraction of the boundaries as for a mask.
    for (std::size_t offset = 0; offset < phi_.size(); ++offset)
    {
        const Offset<N> position = phi_.coordinates(offset);

        double squaredDistance = 0.0;
        for (std::size_t axis = 0; axis < static_cast<std::size_t>(N); ++axis)
        {
            const double d = static_cast<double>(position[axis] - center[axis]) /
                             static_cast<double>(radius[axis]);
            squaredDistance += d * d;
        }

        phi_[offset] = squaredDistance <= 1.0 ? PhiValue::InteriorBoundary
                                              : PhiValue::ExteriorBoundary;
    }

    outerBoundary_.clear();
    innerBoundary_.clear();

    defineListsAndPhiFromBinaryPhi();
    eliminateRedundantPointsIfNeeded();
}

template <int N>
void BasicContourData<N>::defineListsAndPhiFromBinaryPhi()
{
    for (size_t offset = 0; offset < phi_.size(); ++offset)
    {
        PhiValue& currentPhi = phi_[offset];
        PhiValue regionVal;
        BasicContourPoints<N>* boundary = nullptr;
        bool isBoundary = false;

        // get the generic currentMapping to eliminate redundant points
        if (currentPhi == PhiValue::ExteriorBoundary)
        {
            regionVal = PhiValue::OutsideRegion;
            boundary = &outerBoundary_;
            isBoundary = true;
        }
        else if (currentPhi == PhiValue::InteriorBoundary)
        {
            regionVal = PhiValue::InsideRegion;
            boundary = &innerBoundary_;
            isBoundary = true;
        }

        if (isBoundary)
        {
            const BasicContourPoint<N> point(phi_.coordinates(offset));

            if (isRedundant(point))
                currentPhi = regionVal;
            else
                boundary->push_back(point);
        }
    }
}

template <int N>
void BasicContourData<N>::definePhiFromLists()
{
    phi_.fill(PhiValue::OutsideRegion);

    for (const auto& point : outerBoundary_)
    {
        phi_.at(point.position()) = PhiValue::ExteriorBoundary;
    }

    for (const auto& point : innerBoundary_)
    {
        floodFill(point.position(), PhiValue::OutsideRegion, PhiValue::InsideRegion);

        phi_.at(point.position()) = PhiValue::InteriorBoundary;
    }

    eliminateRedundantPointsIfNeeded();
}

template <int N>
void BasicContourData<N>::floodFill(const Offset<N>& seed, PhiValue targetValue,
                                    PhiValue replacementValue)
{
    fluvel_ip::floodFill(phi_, seed, targetValue, replacementValue);
}

template <int N>
void BasicContourData<N>::eliminateRedundantPointsIfNeeded()
{
    eliminateRedundantPoints(outerBoundary_, PhiValue::OutsideRegion);
    eliminateRedundantPoints(innerBoundary_, PhiValue::InsideRegion);
}

template <int N>
void BasicContourData<N>::eliminateRedundantPoints(BasicContourPoints<N>& boundary, PhiValue regionValue)
{
    for (std::size_t i = 0; i < boundary.size();)
    {
        auto& point = boundary[i];

        if (isRedundant(point))
        {
            phi_.at(point.position()) = regionValue;
            point = boundary.back();
            boundary.pop_back();
        }
        else
        {
            ++i;
        }
    }
}

template <int N>
bool BasicContourData<N>::isRedundant(const BasicContourPoint<N>& point) const
{
    const Offset<N>& position = point.position();

    const auto phiCenter = phi_.at(position);

    // Face neighbors first, then the others: the first neighborCount() entries
    // are the neighbors of the connectivity.
    static constexpr auto kOffsets = neighborOffsets<N, N>();
    const std::size_t count = neighborCount<N>(connectivity_);

    if (fullyInside<N>(position, phi_.extents()))
    {
        // FAST PATH: no valid() check, no stray branch

        for (std::size_t i = 0; i < count; ++i)
        {
            if (phi_value::differentSide(phi_.at(shifted<N>(position, kOffsets[i])), phiCenter))
                return false;
        }
    }
    else
    {
        // SLOW PATH: borders

        for (std::size_t i = 0; i < count; ++i)
        {
            const Offset<N> neighbor = shifted<N>(position, kOffsets[i]);

            if (!phi_.valid(neighbor))
                continue;

            if (phi_value::differentSide(phi_.at(neighbor), phiCenter))
                return false;
        }
    }

    return true;
}

template <int N>
bool BasicContourData<N>::isValid() const
{
    if (empty())
        return false;

    for (const auto& p : outerBoundary_)
    {
        if (phi_.at(p.position()) != PhiValue::ExteriorBoundary)
            return false;

        if (isRedundant(p))
            return false;
    }

    for (const auto& p : innerBoundary_)
    {
        if (phi_.at(p.position()) != PhiValue::InteriorBoundary)
            return false;

        if (isRedundant(p))
            return false;
    }

    BasicContourPoints<N> result;
    result.reserve(outerBoundary_.size() + innerBoundary_.size());
    result.insert(result.end(), outerBoundary_.begin(), outerBoundary_.end());
    result.insert(result.end(), innerBoundary_.begin(), innerBoundary_.end());

    if (hasDuplicates(result))
        return false;

    return true;
}

template <int N>
Contour BasicContourData<N>::toContour(const BasicContourPoints<N>& boundary)
    requires(N == 2)
{
    Contour geometricBoundary;
    geometricBoundary.reserve(boundary.size());

    for (const auto& point : boundary)
    {
        geometricBoundary.emplace_back(point.x(), point.y());
    }

    return geometricBoundary;
}

// Only the 2D case exists for now; other dimensions fail at link time.
template class BasicContourData<2>;
template class BasicContourData<3>;

} // namespace fluvel_ip
