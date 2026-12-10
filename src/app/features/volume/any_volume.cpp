// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "any_volume.hpp"

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>

namespace fluvel
{

namespace
{

/// Fraction of the voxels left out at each end of the default window.
constexpr double kDefaultWindowFraction = 0.01;

/// An 8-bit volume whose values do not go above this is a mask or a map of labels, not an image.
constexpr double kMaxLabelValue = 15.0;

/// Share of the voxels of a padding value, and distance to the other values (fraction of the
/// range).
constexpr double kPaddingMinShare = 0.01;
constexpr double kPaddingMinGap = 0.05;

} // namespace

int bytesPerVoxel(VoxelType type) noexcept
{
    switch (type)
    {
        case VoxelType::UInt8:
        case VoxelType::Int8:
            return 1;
        case VoxelType::UInt16:
        case VoxelType::Int16:
            return 2;
        case VoxelType::Int32:
        case VoxelType::UInt32:
        case VoxelType::Float32:
            return 4;
    }

    return 1;
}

const char* voxelTypeName(VoxelType type) noexcept
{
    switch (type)
    {
        case VoxelType::UInt8:
            return "uint8";
        case VoxelType::Int8:
            return "int8";
        case VoxelType::UInt32:
            return "uint32";
        case VoxelType::UInt16:
            return "uint16";
        case VoxelType::Int16:
            return "int16";
        case VoxelType::Int32:
            return "int32";
        case VoxelType::Float32:
            return "float32";
    }

    return "";
}

VoxelType AnyVolume::type() const noexcept
{
    // The order of the alternatives of Storage gives the type.
    switch (storage_.index())
    {
        case 0:
            return VoxelType::UInt8;
        case 1:
            return VoxelType::UInt16;
        case 2:
            return VoxelType::Int16;
        case 3:
            return VoxelType::Int32;
        case 4:
            return VoxelType::Float32;
        case 5:
            return VoxelType::Int8;
        default:
            return VoxelType::UInt32;
    }
}

// The accessors below are noexcept on purpose: the variant is never valueless (its alternatives
// are never moved into it by an operation that throws), so visit() cannot throw.
// NOLINTNEXTLINE(bugprone-exception-escape)
bool AnyVolume::isEmpty() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.isEmpty();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::width() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.width();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::height() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.height();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::depth() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.depth();
        });
}

std::shared_ptr<const AnyVolume>
AnyVolume::withSpacing(const fluvel_ip::VoxelSpacing& spacing) const
{
    // The voxels are shared; the statistics do not depend on the spacing.
    auto volume = std::make_shared<AnyVolume>(*this);
    volume->spacing_ = spacing;
    return volume;
}

double AnyVolume::valueAt(int x, int y, int z) const
{
    return visit(
        [x, y, z](const auto& v)
        {
            return static_cast<double>(v.at(x, y, z));
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::sliceCount(fluvel_ip::VolumeAxis axis) const noexcept
{
    return visit(
        [axis](const auto& v)
        {
            return v.sliceCount(axis);
        });
}

void AnyVolume::computeDefaultWindow()
{
    displayRange_ = range_;

    if (type() == VoxelType::UInt8)
    {
        // A mask (0 and 1) or a map of labels would be almost black in 0..255: it is shown from
        // its smallest to its largest value (a window needs two different values).
        const bool labels = range_.second > range_.first && range_.second <= kMaxLabelValue;

        defaultWindow_ = labels ? fluvel_ip::VoxelWindow{range_.first, range_.second}
                                : fluvel_ip::VoxelWindow{0.0, 255.0};
        return;
    }

    defaultWindow_ = {range_.first, range_.second};

    // A padding value (outside the field of view of a scanner) must not count: it can be shared
    // by more than 1 % of the voxels and would become the end of the range.
    const auto data = histogram_.withoutPadding(kPaddingMinShare, kPaddingMinGap);

    if (data.total() == 0)
        return;

    displayRange_ = data.occupiedRange();

    const double low = data.percentile(kDefaultWindowFraction);
    const double high = data.percentile(1.0 - kDefaultWindowFraction);

    if (high > low)
        defaultWindow_ = {low, high};
}

} // namespace fluvel
