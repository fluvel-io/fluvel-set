// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_processing.hpp"

#include "volume_rendering.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

namespace fluvel::volume_processing
{

std::shared_ptr<const AnyVolume> downscaledByMean(const AnyVolume& volume, int factor)
{
    if (factor < 2 || volume.isEmpty())
        return nullptr;

    auto reduced = volume.visit(
        [&](const auto& owner)
        {
            using Voxel = std::decay_t<decltype(owner.at(0, 0, 0))>;

            const int w = owner.width();
            const int h = owner.height();
            const int d = owner.depth();

            const int rw = (w + factor - 1) / factor;
            const int rh = (h + factor - 1) / factor;
            const int rd = (d + factor - 1) / factor;

            const fluvel_ip::VoxelSpacing& s = owner.spacing();

            fluvel_ip::VolumeOwner<Voxel> out(
                rw, rh, rd, Voxel{},
                fluvel_ip::VoxelSpacing{s.x * factor, s.y * factor, s.z * factor});

            const auto& in = owner;

            for (int rz = 0; rz < rd; ++rz)
            {
                const int z0 = rz * factor;
                const int z1 = std::min(z0 + factor, d);

                for (int ry = 0; ry < rh; ++ry)
                {
                    const int y0 = ry * factor;
                    const int y1 = std::min(y0 + factor, h);

                    for (int rx = 0; rx < rw; ++rx)
                    {
                        const int x0 = rx * factor;
                        const int x1 = std::min(x0 + factor, w);

                        double sum = 0.0;

                        for (int z = z0; z < z1; ++z)
                            for (int y = y0; y < y1; ++y)
                                for (int x = x0; x < x1; ++x)
                                    sum += static_cast<double>(in.at(x, y, z));

                        const double count = static_cast<double>(z1 - z0) * (y1 - y0) * (x1 - x0);
                        const double mean = sum / count;

                        if constexpr (std::is_floating_point_v<Voxel>)
                            out.at(rx, ry, rz) = static_cast<Voxel>(mean);
                        else
                            out.at(rx, ry, rz) = static_cast<Voxel>(std::lround(mean));
                    }
                }
            }

            return AnyVolume(std::move(out));
        });

    return std::make_shared<const AnyVolume>(std::move(reduced));
}

std::pair<double, double> noiseRange(const AnyVolume& volume) noexcept
{
    // The range of the content; the whole range of the data if it is reduced to a point.
    const auto content = volume.displayRange();

    return content.second > content.first ? content : volume.valueRange();
}

std::shared_ptr<const AnyVolume> withNoise(const AnyVolume& volume,
                                           const fluvel_ip::VolumeNoiseParams& params,
                                           std::pair<double, double> contentRange)
{
    if (volume.isEmpty() || !params.isActive())
        return nullptr;

    const double low = contentRange.first;
    const double high = contentRange.second;
    const double range = high > low ? high - low : 1.0;

    auto noisy = volume.visitCopy(
        [&](auto copy)
        {
            using Voxel = std::decay_t<decltype(copy.at(0, 0, 0))>;

            Voxel* data = copy.sliceData(0);

            const std::size_t count = static_cast<std::size_t>(copy.width()) *
                                      static_cast<std::size_t>(copy.height()) *
                                      static_cast<std::size_t>(copy.depth());

            if (params.gaussianEnabled)
                fluvel_ip::noise::addGaussian(data, count, params.gaussianSigma / 100.0 * range);

            if (params.saltEnabled)
                fluvel_ip::noise::addImpulsive(data, count, params.saltProbability, low, high);

            if (params.speckleEnabled)
                fluvel_ip::noise::addSpeckle(data, count, params.speckleStdDev);

            if (params.ricianEnabled)
                fluvel_ip::noise::addRician(data, count, params.ricianSigma / 100.0 * range);

            return AnyVolume(std::move(copy));
        });

    return std::make_shared<const AnyVolume>(std::move(noisy));
}

std::shared_ptr<const AnyVolume> axialSlab(const AnyVolume& volume, int first, int last)
{
    if (volume.isEmpty())
        return nullptr;

    first = std::max(first, 0);
    last = std::min(last, volume.depth());

    if (first >= last)
        return nullptr;

    auto slab = volume.visit(
        [&](const auto& owner)
        {
            using Voxel = std::decay_t<decltype(owner.at(0, 0, 0))>;

            fluvel_ip::VolumeOwner<Voxel> out(owner.width(), owner.height(), last - first, Voxel{},
                                              owner.spacing());

            const auto& in = owner;

            const std::size_t planeSize =
                static_cast<std::size_t>(owner.width()) * static_cast<std::size_t>(owner.height());

            for (int z = first; z < last; ++z)
            {
                // An owner is contiguous: a slice follows the previous one.
                const Voxel* from = in.data() + static_cast<std::size_t>(z) * planeSize;

                std::copy(from, from + planeSize, out.sliceData(z - first));
            }

            return AnyVolume(std::move(out));
        });

    return std::make_shared<const AnyVolume>(std::move(slab));
}

std::shared_ptr<const AnyVolume> filtered(const AnyVolume& volume,
                                          const fluvel_ip::VolumeFilterParams& params,
                                          std::pair<double, double> contentRange,
                                          const std::atomic<bool>* cancel)
{
    if (volume.isEmpty() || !params.isActive())
        return nullptr;

    const auto cancelled = [cancel]
    {
        return cancel && cancel->load(std::memory_order_relaxed);
    };

    auto result = volume.visitCopy(
        [&](auto copy) -> std::optional<AnyVolume>
        {
            if (params.medianEnabled)
                fluvel_ip::filter::median(copy, params.medianRadius, cancel);

            if (cancelled())
                return std::nullopt;

            if (params.anisoEnabled)
            {
                const double kappa =
                    params.anisoKappaPercent / 100.0 * (contentRange.second - contentRange.first);

                fluvel_ip::filter::anisotropicDiffusion(copy, params.anisoIterations, kappa,
                                                        cancel);
            }

            if (cancelled())
                return std::nullopt;

            if (params.gaussianEnabled)
                fluvel_ip::filter::gaussian(copy, params.gaussianSigma);

            return AnyVolume(std::move(copy));
        });

    if (!result.has_value() || cancelled())
        return nullptr;

    return std::make_shared<const AnyVolume>(std::move(*result));
}

std::shared_ptr<const AnyVolume>
reducedByMaximum(const AnyVolume& volume, const std::atomic<bool>* cancel, bool ignorePadding)
{
    constexpr double kInfinity = std::numeric_limits<double>::infinity();

    const double low = ignorePadding ? volume.displayRange().first : -kInfinity;
    const double high = ignorePadding ? volume.displayRange().second : kInfinity;

    auto reduced = volume.visit(
        [&](const auto& v)
        {
            return AnyVolume(fluvel_ip::reduceByMaximum(v, cancel, low, high));
        });

    if (cancel != nullptr && cancel->load(std::memory_order_relaxed))
        return nullptr;

    return std::make_shared<const AnyVolume>(std::move(reduced));
}

} // namespace fluvel::volume_processing
