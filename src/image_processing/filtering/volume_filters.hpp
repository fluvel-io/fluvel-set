// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_noise.hpp"
#include "volume_owner.hpp"

#include <algorithm>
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

    /// Gaussian smoothing.
    bool gaussianEnabled{kDefaultDisabled};

    /// Standard deviation, in the unit of the voxel spacing (millimeters for medical images).
    /// It is converted to voxels along each axis, so a volume with thick slices is not
    /// smoothed more along z than along x and y.
    float gaussianSigma{kDefaultGaussianSigma};

    [[nodiscard]]
    bool isActive() const noexcept
    {
        return gaussianEnabled;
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

        kernel[static_cast<std::size_t>(i + radius)] = static_cast<float>(value);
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
                sum += kernel[static_cast<std::size_t>(k + radius)] *
                       line[static_cast<std::size_t>(std::clamp(x + k, 0, w - 1))];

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
                const float weight = kernel[static_cast<std::size_t>(k + radius)];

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
            const float weight = kernel[static_cast<std::size_t>(k + radius)];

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

} // namespace detail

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
