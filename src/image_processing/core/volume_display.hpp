// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "image_format.hpp"
#include "image_owner.hpp"
#include "volume_view.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Range of voxel values shown on screen (window / level).
 *
 * Values <= low are displayed black and values >= high white, linearly in between.
 */
struct VoxelWindow
{
    double low{0.0};
    double high{255.0};
};

namespace detail
{

/// Linear mapping of a value to [0, 255]. NaN is mapped to 0.
inline std::uint8_t mapToGray8(double value, double low, double scale) noexcept
{
    const double t = (value - low) * scale;

    if (!(t > 0.0))
        return 0;

    if (t >= 255.0)
        return 255;

    return static_cast<std::uint8_t>(t + 0.5);
}

} // namespace detail

/**
 * @brief Smallest and largest voxel values of a volume (NaN values are ignored).
 *
 * @return (0, 0) for an empty volume.
 */
template <Voxel T>
[[nodiscard]]
std::pair<double, double> valueRange(const VolumeView<T>& volume)
{
    if (volume.isEmpty())
        return {0.0, 0.0};

    // The first value that is not NaN starts the range: a NaN as first voxel must not stay as
    // the smallest and the largest value (a comparison with NaN is always false).
    T lowest{};
    T highest{};
    bool found = false;

    for (int z = 0; z < volume.depth(); ++z)
    {
        for (int y = 0; y < volume.height(); ++y)
        {
            const T* row = volume.data() + static_cast<std::ptrdiff_t>(z) * volume.sliceStride() +
                           static_cast<std::ptrdiff_t>(y) * volume.rowStride();

            for (int x = 0; x < volume.width(); ++x)
            {
                const T value = row[x];

                if constexpr (std::is_floating_point_v<T>)
                {
                    if (value != value)
                        continue;
                }

                if (!found)
                {
                    lowest = value;
                    highest = value;
                    found = true;
                    continue;
                }

                lowest = std::min(lowest, value);
                highest = std::max(highest, value);
            }
        }
    }

    // A volume of NaN only has no range.
    if (!found)
        return {0.0, 0.0};

    return {static_cast<double>(lowest), static_cast<double>(highest)};
}

/**
 * @brief Number of voxels for each range of values of a volume.
 *
 * The values between @c low and @c high are split into @c counts.size() bins of the same
 * width. For a volume of integers whose values fit (every 16-bit volume does), there is one bin
 * per value (@c exact), so nothing is lost.
 */
struct VoxelHistogram
{
    double low{0.0};
    double high{0.0};
    bool exact{false};
    std::vector<std::uint64_t> counts;

    bool isEmpty() const noexcept
    {
        return counts.empty();
    }

    /// Number of voxels counted (voxels that are not NaN).
    std::uint64_t total() const noexcept
    {
        std::uint64_t sum = 0;

        for (const std::uint64_t c : counts)
            sum += c;

        return sum;
    }

    /// Value at the middle of bin @p index.
    double binValue(std::size_t index) const noexcept
    {
        if (exact)
            return low + static_cast<double>(index);

        const double width = (high - low) / static_cast<double>(counts.size());
        return low + (static_cast<double>(index) + 0.5) * width;
    }

    /**
     * @brief Copy without the voxels of a padding value.
     *
     * Scanners fill what is outside their field of view with one value, often the largest or the
     * smallest of the file, far from the other values. The largest (or smallest) value is taken
     * for such a value, and its voxels are removed, when it is shared by more than @p minShare of
     * the voxels and the next value present is farther than @p minGap of the range. The zero of
     * the air of an MRI, which is next to the other values, is therefore kept.
     *
     * @param minShare Fraction of the voxels (0.01 = 1 %).
     * @param minGap Fraction of the number of bins (0.05 = 5 %).
     */
    VoxelHistogram withoutPadding(double minShare, double minGap) const
    {
        VoxelHistogram out = *this;

        const double limit = minShare * static_cast<double>(total());
        const double gap = minGap * static_cast<double>(counts.size());

        std::size_t first = 0;
        std::size_t last = counts.size();

        while (first < last && counts[first] == 0)
            ++first;

        while (last > first && counts[last - 1] == 0)
            --last;

        // Fewer than two different values: nothing to compare with.
        if (last - first < 2)
            return out;

        std::size_t second = first + 1;

        while (counts[second] == 0)
            ++second;

        std::size_t beforeLast = last - 2;

        while (counts[beforeLast] == 0)
            --beforeLast;

        const bool lowIsPadding =
            static_cast<double>(counts[first]) > limit && static_cast<double>(second - first) > gap;

        const bool highIsPadding = static_cast<double>(counts[last - 1]) > limit &&
                                   static_cast<double>(last - 1 - beforeLast) > gap;

        if (lowIsPadding)
            out.counts[first] = 0;

        if (highIsPadding)
            out.counts[last - 1] = 0;

        return out;
    }

    /**
     * @brief Smallest and largest values that are present.
     *
     * For bins wider than one value, the edges of the first and of the last bin that is not
     * empty. @c low and @c high for an empty histogram.
     */
    std::pair<double, double> occupiedRange() const noexcept
    {
        std::size_t first = 0;
        std::size_t last = counts.size();

        while (first < last && counts[first] == 0)
            ++first;

        while (last > first && counts[last - 1] == 0)
            --last;

        if (first == last)
            return {low, high};

        if (exact)
            return {low + static_cast<double>(first), low + static_cast<double>(last - 1)};

        const double width = (high - low) / static_cast<double>(counts.size());

        return {low + static_cast<double>(first) * width,
                std::min(high, low + static_cast<double>(last) * width)};
    }

    /**
     * @brief Value below which a fraction of the voxels lies.
     *
     * @param fraction Between 0 and 1 (0.01 = 1 % of the voxels). The precision is the width of
     *        a bin.
     * @return @c low for an empty histogram.
     */
    double percentile(double fraction) const noexcept
    {
        const std::uint64_t count = total();

        if (count == 0)
            return low;

        const double target = std::clamp(fraction, 0.0, 1.0) * static_cast<double>(count);

        std::uint64_t cumulative = 0;

        for (std::size_t i = 0; i < counts.size(); ++i)
        {
            cumulative += counts[i];

            if (static_cast<double>(cumulative) >= target && counts[i] > 0)
                return binValue(i);
        }

        return high;
    }
};

/**
 * @brief Histogram of the values of a volume.
 *
 * @param volume Volume to count.
 * @param low Smallest value of the volume (see valueRange()).
 * @param high Largest value of the volume.
 * @param maxBins Largest number of bins.
 *
 * @return An empty histogram for an empty volume.
 */
template <Voxel T>
[[nodiscard]]
VoxelHistogram voxelHistogram(const VolumeView<T>& volume, double low, double high,
                              std::size_t maxBins = 65536)
{
    VoxelHistogram h;
    h.low = low;
    h.high = high;

    if (volume.isEmpty() || maxBins == 0)
        return h;

    std::size_t bins = maxBins;

    // One bin per value when the integers of the volume fit in the bins.
    if constexpr (std::is_integral_v<T>)
    {
        const double values = high - low + 1.0;

        if (values <= static_cast<double>(maxBins))
        {
            bins = static_cast<std::size_t>(values);
            h.exact = true;
        }
    }

    h.counts.assign(bins, 0);

    const double scale = high > low ? static_cast<double>(bins) / (high - low) : 0.0;
    const std::size_t last = bins - 1;

    for (int z = 0; z < volume.depth(); ++z)
    {
        for (int y = 0; y < volume.height(); ++y)
        {
            const T* row = volume.data() + static_cast<std::ptrdiff_t>(z) * volume.sliceStride() +
                           static_cast<std::ptrdiff_t>(y) * volume.rowStride();

            for (int x = 0; x < volume.width(); ++x)
            {
                const double value = static_cast<double>(row[x]);

                if (value != value) // NaN
                    continue;

                std::size_t bin = 0;

                if (h.exact)
                    bin = static_cast<std::size_t>(value - low);
                else
                    bin = std::min(static_cast<std::size_t>((value - low) * scale), last);

                ++h.counts[bin];
            }
        }
    }

    return h;
}

/**
 * @brief Slice of a volume converted to an 8-bit image through a window.
 *
 * Works for every voxel type. When the window is empty (high <= low) the image is black.
 *
 * @param volume Non-empty volume.
 * @param axis Cutting axis.
 * @param index Slice index along @p axis.
 * @param window Range of values mapped to [0, 255].
 *
 * @pre !volume.isEmpty() and 0 <= index < volume.sliceCount(axis)
 */
template <Voxel T>
[[nodiscard]]
ImageOwner sliceToGray8(const VolumeView<T>& volume, VolumeAxis axis, int index,
                        const VoxelWindow& window)
{
    assert(!volume.isEmpty());
    assert(index >= 0 && index < volume.sliceCount(axis));

    const double scale = window.high > window.low ? 255.0 / (window.high - window.low) : 0.0;

    int outWidth = volume.width();
    int outHeight = volume.height();

    switch (axis)
    {
        case VolumeAxis::Axial:
            break;
        case VolumeAxis::Coronal:
            outHeight = volume.depth();
            break;
        case VolumeAxis::Sagittal:
            outWidth = volume.height();
            outHeight = volume.depth();
            break;
    }

    ImageOwner out(outWidth, outHeight, ImageFormat::Gray8);

    for (int j = 0; j < outHeight; ++j)
    {
        std::uint8_t* dst = out.rowPtr(j);

        for (int i = 0; i < outWidth; ++i)
        {
            T value{};

            switch (axis)
            {
                case VolumeAxis::Axial:
                    value = volume.at(i, j, index);
                    break;
                case VolumeAxis::Coronal:
                    value = volume.at(i, index, j);
                    break;
                case VolumeAxis::Sagittal:
                    value = volume.at(index, i, j);
                    break;
            }

            dst[i] = detail::mapToGray8(static_cast<double>(value), window.low, scale);
        }
    }

    return out;
}

} // namespace fluvel_ip
