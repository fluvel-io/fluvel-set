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
#include <limits>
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

/**
 * @brief Maximum intensity projection of a volume along one axis.
 *
 * The values are kept as they are in the volume (converted to double), so that the display
 * window can change without computing the projection again.
 */
struct VoxelProjection
{
    int width{0};
    int height{0};

    /// Row by row, width * height values. NaN where every voxel of the ray is NaN.
    std::vector<double> values;

    /**
     * @brief Row by row, the distance from the screen plane to the surface met by each ray.
     *
     * Only filled by the modes that stop on a surface, when RenderOptions::recordDepth is set
     * (empty otherwise). NaN where the ray meets no surface.
     */
    std::vector<double> depths;

    [[nodiscard]]
    bool isEmpty() const noexcept
    {
        return values.empty();
    }
};

/**
 * @brief Smaller copy of a projection, where every pixel is the mean of a block of
 *        @p factor x @p factor pixels: an antialiased image from one rendered larger.
 *
 * @param factor Size of the blocks, in pixels (1 or less gives a plain copy). The size of the
 *               projection should be a multiple of it; the pixels beyond are ignored.
 * @param nanAsZero Counts the NaN pixels as 0 in the mean instead of ignoring them. It softens
 *                  the edge of what is rendered over the empty background (a pixel half covered
 *                  gets half of the brightness), and it is right when 0 is black (a surface).
 *                  The result is NaN only where the whole block is NaN.
 * @return The reduced values and, if the projection has them, the mean of the depths that are
 *         known (NaN where the whole block has none).
 * @param projection Projection to reduce.
 */
[[nodiscard]]
inline VoxelProjection reduceProjection(const VoxelProjection& projection, int factor,
                                        bool nanAsZero)
{
    if (factor <= 1 || projection.isEmpty())
        return projection;

    VoxelProjection out;
    out.width = projection.width / factor;
    out.height = projection.height / factor;

    if (out.width <= 0 || out.height <= 0)
        return projection;

    const std::size_t count = static_cast<std::size_t>(out.width) * out.height;
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    const bool hasDepths = projection.depths.size() == projection.values.size();

    out.values.assign(count, kNaN);

    if (hasDepths)
        out.depths.assign(count, kNaN);

    for (int j = 0; j < out.height; ++j)
    {
        for (int i = 0; i < out.width; ++i)
        {
            double sum = 0.0;
            int known = 0;
            double depthSum = 0.0;
            int knownDepths = 0;

            for (int v = 0; v < factor; ++v)
            {
                const std::size_t row = static_cast<std::size_t>(j * factor + v) *
                                        static_cast<std::size_t>(projection.width);

                for (int u = 0; u < factor; ++u)
                {
                    const std::size_t k = row + static_cast<std::size_t>(i * factor + u);

                    if (!std::isnan(projection.values[k]))
                    {
                        sum += projection.values[k];
                        ++known;
                    }

                    if (hasDepths && !std::isnan(projection.depths[k]))
                    {
                        depthSum += projection.depths[k];
                        ++knownDepths;
                    }
                }
            }

            const std::size_t index = static_cast<std::size_t>(j) * out.width + i;

            if (known > 0)
                out.values[index] = sum / (nanAsZero ? factor * factor : known);

            if (knownDepths > 0)
                out.depths[index] = depthSum / knownDepths;
        }
    }

    return out;
}

/**
 * @brief Maximum of the voxels along @p axis (maximum intensity projection, or MIP).
 *
 * The result has the size of a slice cut along @p axis (see sliceToGray8()). NaN voxels are
 * ignored.
 *
 * @return An empty projection for an empty volume.
 */
template <Voxel T>
[[nodiscard]]
VoxelProjection maximumProjection(const VolumeView<T>& volume, VolumeAxis axis)
{
    VoxelProjection out;

    if (volume.isEmpty())
        return out;

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    switch (axis)
    {
        case VolumeAxis::Axial:
            out.width = w;
            out.height = h;
            break;
        case VolumeAxis::Coronal:
            out.width = w;
            out.height = d;
            break;
        case VolumeAxis::Sagittal:
            out.width = h;
            out.height = d;
            break;
    }

    constexpr double kNone = std::numeric_limits<double>::quiet_NaN();

    out.values.assign(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height),
                      kNone);

    // The current maximum becomes the value when it is larger, or when there is none yet (NaN).
    const auto keepMax = [](double& current, T voxel)
    {
        const double value = static_cast<double>(voxel);

        if (value == value && !(current >= value))
            current = value;
    };

    // Rows are read in memory order: x is the innermost loop (or the whole row for sagittal).
    for (int z = 0; z < d; ++z)
    {
        for (int y = 0; y < h; ++y)
        {
            const T* row = volume.data() + static_cast<std::ptrdiff_t>(z) * volume.sliceStride() +
                           static_cast<std::ptrdiff_t>(y) * volume.rowStride();

            switch (axis)
            {
                case VolumeAxis::Axial:
                {
                    double* dst = out.values.data() + static_cast<std::size_t>(y) * w;

                    for (int x = 0; x < w; ++x)
                        keepMax(dst[x], row[x]);
                    break;
                }
                case VolumeAxis::Coronal:
                {
                    double* dst = out.values.data() + static_cast<std::size_t>(z) * w;

                    for (int x = 0; x < w; ++x)
                        keepMax(dst[x], row[x]);
                    break;
                }
                case VolumeAxis::Sagittal:
                {
                    double& dst = out.values[static_cast<std::size_t>(z) * h + y];

                    for (int x = 0; x < w; ++x)
                        keepMax(dst, row[x]);
                    break;
                }
            }
        }
    }

    return out;
}

/**
 * @brief Projection converted to an 8-bit image through a window.
 *
 * Same mapping as sliceToGray8(): values <= low are black, values >= high white, NaN black.
 * The image is black when the window is empty (high <= low).
 */
[[nodiscard]]
inline ImageOwner projectionToGray8(const VoxelProjection& projection, const VoxelWindow& window)
{
    ImageOwner out(projection.width, projection.height, ImageFormat::Gray8);

    const double scale = window.high > window.low ? 255.0 / (window.high - window.low) : 0.0;

    for (int j = 0; j < projection.height; ++j)
    {
        const double* src =
            projection.values.data() + static_cast<std::size_t>(j) * projection.width;
        std::uint8_t* dst = out.rowPtr(j);

        for (int i = 0; i < projection.width; ++i)
            dst[i] = detail::mapToGray8(src[i], window.low, scale);
    }

    return out;
}

} // namespace fluvel_ip
