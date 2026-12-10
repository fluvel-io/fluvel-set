// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_noise.hpp"
#include "volume_owner.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Filters applied to a volume before the segmentation.
 *
 * They run after the noises, in the preprocessing cascade of the volume session.
 */
struct VolumeFilterParams
{
    static constexpr bool kDefaultDisabled{false};
    static constexpr float kDefaultGaussianSigma{1.f};
    static constexpr int kDefaultMedianRadius{1};
    static constexpr int kDefaultAnisoIterations{5};
    static constexpr float kDefaultAnisoKappaPercent{5.f};

    /// Gaussian smoothing.
    bool gaussianEnabled{kDefaultDisabled};

    /// Standard deviation, in the unit of the voxel spacing (millimeters for medical images).
    /// It is converted to voxels along each axis, so a volume with thick slices is not
    /// smoothed more along z than along x and y.
    float gaussianSigma{kDefaultGaussianSigma};

    /// Median of the cube of voxels around each voxel: removes the impulsive noise (salt and
    /// pepper) and keeps the edges. It runs first of the filters.
    bool medianEnabled{kDefaultDisabled};

    /// Half-width of the cube, in voxels: 1 is a 3x3x3 cube, 2 a 5x5x5 cube...
    int medianRadius{kDefaultMedianRadius};

    /// Perona-Malik anisotropic diffusion: smooths the homogeneous regions and keeps the edges.
    /// It runs after the median and before the Gaussian smoothing.
    bool anisoEnabled{kDefaultDisabled};

    /// Number of iterations. Each one spreads the filter by one voxel on each side.
    int anisoIterations{kDefaultAnisoIterations};

    /// Conduction coefficient, as a percentage of the width of the intensity range of the
    /// volume: the differences between neighbors much larger than it are kept (edges), the
    /// smaller ones are smoothed.
    float anisoKappaPercent{kDefaultAnisoKappaPercent};

    [[nodiscard]]
    bool isActive() const noexcept
    {
        return medianEnabled || gaussianEnabled || anisoEnabled;
    }
};

namespace filter
{

namespace detail
{

/// Largest kernel half-width, in voxels.
constexpr int kMaxGaussianRadius{64};

/// Smallest standard deviation, in voxels, that smooths anything.
constexpr double kMinGaussianSigma{0.1};

/// Normalized samples of a Gaussian, from -radius to +radius.
inline std::vector<float> gaussianKernel(double sigma, int& radius)
{
    radius = std::clamp(static_cast<int>(std::ceil(3.0 * sigma)), 1, kMaxGaussianRadius);

    std::vector<float> kernel(static_cast<std::size_t>(2 * radius + 1));

    double sum = 0.0;

    for (int i = -radius; i <= radius; ++i)
    {
        const double value = std::exp(-0.5 * (i * i) / (sigma * sigma));

        const int index = i + radius;

        kernel[static_cast<std::size_t>(index)] = static_cast<float>(value);
        sum += value;
    }

    for (float& value : kernel)
        value = static_cast<float>(value / sum);

    return kernel;
}

/// Convolution of the lines along x. The border is extended by its last voxel.
inline void gaussianAlongX(float* data, int w, int h, int d, const std::vector<float>& kernel,
                           int radius)
{
    std::vector<float> line(static_cast<std::size_t>(w));

    for (std::size_t row = 0; row < static_cast<std::size_t>(h) * static_cast<std::size_t>(d);
         ++row)
    {
        float* p = data + row * static_cast<std::size_t>(w);

        std::copy(p, p + w, line.begin());

        for (int x = 0; x < w; ++x)
        {
            float sum = 0.f;

            for (int k = -radius; k <= radius; ++k)
            {
                const int index = k + radius;

                sum += kernel[static_cast<std::size_t>(index)] *
                       line[static_cast<std::size_t>(std::clamp(x + k, 0, w - 1))];
            }

            p[x] = sum;
        }
    }
}

/// Convolution along y, plane by plane. Each output line is a sum of whole lines (contiguous).
inline void gaussianAlongY(float* data, int w, int h, int d, const std::vector<float>& kernel,
                           int radius)
{
    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    std::vector<float> plane(planeSize);

    for (int z = 0; z < d; ++z)
    {
        float* p = data + static_cast<std::size_t>(z) * planeSize;

        std::copy(p, p + planeSize, plane.begin());

        for (int y = 0; y < h; ++y)
        {
            float* out = p + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);

            std::fill(out, out + w, 0.f);

            for (int k = -radius; k <= radius; ++k)
            {
                const int index = k + radius;
                const float weight = kernel[static_cast<std::size_t>(index)];

                const float* in =
                    plane.data() + static_cast<std::size_t>(std::clamp(y + k, 0, h - 1)) *
                                       static_cast<std::size_t>(w);

                for (int x = 0; x < w; ++x)
                    out[x] += weight * in[x];
            }
        }
    }
}

/// Convolution along z, in place. The original planes that are overwritten but still needed by
/// the next ones are kept in a ring of @p radius planes.
inline void gaussianAlongZ(float* data, int w, int h, int d, const std::vector<float>& kernel,
                           int radius)
{
    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    std::vector<std::vector<float>> ring(static_cast<std::size_t>(radius),
                                         std::vector<float>(planeSize));

    std::vector<float> result(planeSize);

    for (int z = 0; z < d; ++z)
    {
        std::fill(result.begin(), result.end(), 0.f);

        for (int k = -radius; k <= radius; ++k)
        {
            const int index = k + radius;
            const float weight = kernel[static_cast<std::size_t>(index)];

            const int source = std::clamp(z + k, 0, d - 1);

            // The planes before z have been overwritten: their original is in the ring.
            const float* in = source >= z ? data + static_cast<std::size_t>(source) * planeSize
                                          : ring[static_cast<std::size_t>(source % radius)].data();

            for (std::size_t i = 0; i < planeSize; ++i)
                result[i] += weight * in[i];
        }

        float* p = data + static_cast<std::size_t>(z) * planeSize;

        std::copy(p, p + planeSize, ring[static_cast<std::size_t>(z % radius)].begin());
        std::copy(result.begin(), result.end(), p);
    }
}

/// Time step of the diffusion. The scheme is stable under 1/6 with the 6 neighbors of a voxel.
constexpr float kAnisoLambda{1.f / 7.f};

/// Conduction exp(-v), with v = (difference / kappa)^2, tabulated (it is the hot spot of the
/// diffusion). It is negligible beyond kAnisoMaxV.
constexpr float kAnisoMaxV{16.f};
constexpr int kAnisoTableSize{1024};

inline const std::vector<float>& anisoConductionTable()
{
    static const std::vector<float> table = []
    {
        std::vector<float> values(static_cast<std::size_t>(kAnisoTableSize) + 2);

        for (std::size_t i = 0; i < values.size(); ++i)
            values[i] = std::exp(-static_cast<float>(i) * kAnisoMaxV / kAnisoTableSize);

        return values;
    }();

    return table;
}

inline float anisoConduction(const std::vector<float>& table, float v) noexcept
{
    if (v >= kAnisoMaxV)
        return 0.f;

    const float position = v * (kAnisoTableSize / kAnisoMaxV);
    const auto index = static_cast<std::size_t>(position);
    const float fraction = position - static_cast<float>(index);

    return table[index] + fraction * (table[index + 1] - table[index]);
}

} // namespace detail

/// Largest half-width of the median cube, in voxels (the cost grows with its volume).
constexpr int kMaxMedianRadius{3};

/**
 * @brief Median filter of a volume: each voxel becomes the median of the cube around it.
 *
 * The cube is the same in voxels along each axis, whatever the spacing. Near the border it is
 * cut by the volume. The result is a voxel value of the input, so there is no rounding.
 *
 * @param volume Volume to filter, in place.
 * @param radius Half-width of the cube, in voxels (limited to kMaxMedianRadius).
 * @param cancel Optional flag, checked at each slice: when it becomes true the filter stops and
 *               leaves @p volume partly filtered (the caller discards it).
 */
template <typename T>
void median(VolumeOwner<T>& volume, int radius, const std::atomic<bool>* cancel = nullptr)
{
    if (volume.isEmpty() || radius < 1)
        return;

    radius = std::min(radius, kMaxMedianRadius);

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const std::size_t count = planeSize * static_cast<std::size_t>(d);

    T* voxels = volume.sliceData(0);

    const std::vector<T> source(voxels, voxels + count);

    const int side = 2 * radius + 1;

    std::vector<T> window(static_cast<std::size_t>(side) * static_cast<std::size_t>(side) *
                          static_cast<std::size_t>(side));

    for (int z = 0; z < d; ++z)
    {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return;

        const int z0 = std::max(z - radius, 0);
        const int z1 = std::min(z + radius, d - 1);

        for (int y = 0; y < h; ++y)
        {
            const int y0 = std::max(y - radius, 0);
            const int y1 = std::min(y + radius, h - 1);

            for (int x = 0; x < w; ++x)
            {
                const int x0 = std::max(x - radius, 0);
                const int x1 = std::min(x + radius, w - 1);

                std::size_t n = 0;

                for (int k = z0; k <= z1; ++k)
                {
                    for (int j = y0; j <= y1; ++j)
                    {
                        const T* row = source.data() + static_cast<std::size_t>(k) * planeSize +
                                       static_cast<std::size_t>(j) * static_cast<std::size_t>(w);

                        for (int i = x0; i <= x1; ++i)
                            window[n++] = row[i];
                    }
                }

                auto middle = window.begin() + static_cast<std::ptrdiff_t>(n / 2);

                std::nth_element(window.begin(), middle,
                                 window.begin() + static_cast<std::ptrdiff_t>(n));

                voxels[static_cast<std::size_t>(z) * planeSize +
                       static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                       static_cast<std::size_t>(x)] = *middle;
            }
        }
    }
}

/**
 * @brief Perona-Malik anisotropic diffusion of a volume (conduction exp(-(difference/kappa)^2)).
 *
 * Each voxel exchanges with its 6 face neighbors an amount proportional to their difference,
 * reduced when the difference is large: the homogeneous regions are smoothed and the edges are
 * kept. The exchanges across an axis are weighted by (smallest spacing / spacing)^2, so the
 * diffusion is the same in millimeters along each axis. There is no exchange through the border.
 * The computation is done in floating point and the result is rounded to the type of the voxels.
 *
 * @param volume Volume to filter, in place.
 * @param iterations Number of iterations.
 * @param kappa Conduction coefficient, in the unit of the voxel values.
 * @param cancel Optional flag, checked at each slice of each iteration: when it becomes true the
 *               filter stops and leaves @p volume unchanged.
 */
template <typename T>
void anisotropicDiffusion(VolumeOwner<T>& volume, int iterations, double kappa,
                          const std::atomic<bool>* cancel = nullptr)
{
    if (volume.isEmpty() || iterations <= 0 || !(kappa > 0.0))
        return;

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    const VoxelSpacing& spacing = volume.spacing();

    // Weight of the exchanges along an axis.
    double smallest = 0.0;

    for (const double s : {spacing.x, spacing.y, spacing.z})
    {
        if (s > 0.0 && (smallest == 0.0 || s < smallest))
            smallest = s;
    }

    const auto axisWeight = [&](double s)
    {
        return s > 0.0 ? static_cast<float>((smallest / s) * (smallest / s)) : 1.f;
    };

    const float weightX = axisWeight(spacing.x) * detail::kAnisoLambda;
    const float weightY = axisWeight(spacing.y) * detail::kAnisoLambda;
    const float weightZ = axisWeight(spacing.z) * detail::kAnisoLambda;

    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const std::size_t count = planeSize * static_cast<std::size_t>(d);

    T* voxels = volume.sliceData(0);

    std::vector<float> current(count);
    std::vector<float> next(count);

    for (std::size_t i = 0; i < count; ++i)
        current[i] = static_cast<float>(voxels[i]);

    const auto& table = detail::anisoConductionTable();
    const float inverseKappa2 = static_cast<float>(1.0 / (kappa * kappa));

    for (int it = 0; it < iterations; ++it)
    {
        next = current;

        // Each edge between two voxels is visited once, from its first voxel.
        const auto exchange = [&](std::size_t from, std::size_t to, float weight)
        {
            const float difference = current[to] - current[from];

            const float flux =
                weight * detail::anisoConduction(table, difference * difference * inverseKappa2) *
                difference;

            next[from] += flux;
            next[to] -= flux;
        };

        for (int z = 0; z < d; ++z)
        {
            // The voxels are written at the end only: stopping here leaves them unchanged.
            if (cancel && cancel->load(std::memory_order_relaxed))
                return;

            for (int y = 0; y < h; ++y)
            {
                std::size_t p = static_cast<std::size_t>(z) * planeSize +
                                static_cast<std::size_t>(y) * static_cast<std::size_t>(w);

                for (int x = 0; x < w; ++x, ++p)
                {
                    if (x + 1 < w)
                        exchange(p, p + 1, weightX);

                    if (y + 1 < h)
                        exchange(p, p + static_cast<std::size_t>(w), weightY);

                    if (z + 1 < d)
                        exchange(p, p + planeSize, weightZ);
                }
            }
        }

        current.swap(next);
    }

    for (std::size_t i = 0; i < count; ++i)
        voxels[i] = noise::detail::fromDouble<T>(static_cast<double>(current[i]));
}

/**
 * @brief Gaussian smoothing of a volume, separable (one pass per axis).
 *
 * The border is extended by its last voxel. The computation is done in floating point and the
 * result is rounded to the type of the voxels.
 *
 * @param volume Volume to smooth, in place.
 * @param sigma Standard deviation, in the unit of the voxel spacing of the volume.
 */
template <typename T>
void gaussian(VolumeOwner<T>& volume, double sigma)
{
    if (volume.isEmpty() || !(sigma > 0.0))
        return;

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    const VoxelSpacing& spacing = volume.spacing();

    const std::size_t count =
        static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * static_cast<std::size_t>(d);

    T* voxels = volume.sliceData(0);

    std::vector<float> work(count);

    for (std::size_t i = 0; i < count; ++i)
        work[i] = static_cast<float>(voxels[i]);

    const auto smooth = [&](double spacingAlongAxis, auto&& pass)
    {
        const double sigmaVoxels = spacingAlongAxis > 0.0 ? sigma / spacingAlongAxis : sigma;

        if (sigmaVoxels < detail::kMinGaussianSigma)
            return;

        int radius = 0;
        const std::vector<float> kernel = detail::gaussianKernel(sigmaVoxels, radius);

        pass(work.data(), w, h, d, kernel, radius);
    };

    smooth(spacing.x, detail::gaussianAlongX);
    smooth(spacing.y, detail::gaussianAlongY);
    smooth(spacing.z, detail::gaussianAlongZ);

    for (std::size_t i = 0; i < count; ++i)
        voxels[i] = noise::detail::fromDouble<T>(static_cast<double>(work[i]));
}

} // namespace filter

} // namespace fluvel_ip
