// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_preprocess.hpp"

#include "volume_processing.hpp"
namespace fluvel
{

std::shared_ptr<const AnyVolume> preprocessVolume(std::shared_ptr<const AnyVolume> volume,
                                                  const VolumeComputeConfig& config,
                                                  std::pair<double, double> noiseRange,
                                                  const std::atomic<bool>* cancel)
{
    if (!volume || volume->isEmpty())
        return volume;

    const auto cancelled = [cancel]
    {
        return cancel && cancel->load(std::memory_order_relaxed);
    };

    // The downscale comes first: the next steps work on the smaller volume.
    if (config.downscale.downscaleEnabled && config.downscale.downscaleFactor > 1)
    {
        if (auto reduced =
                volume_processing::downscaledByMean(*volume, config.downscale.downscaleFactor))
            volume = std::move(reduced);
    }

    if (cancelled())
        return nullptr;

    if (auto noisy = volume_processing::withNoise(*volume, config.noise, noiseRange))
        volume = std::move(noisy);

    if (cancelled())
        return nullptr;

    if (auto smoothed = volume_processing::filtered(*volume, config.filter, noiseRange, cancel))
        volume = std::move(smoothed);

    // A filter stopped by the flag gives no volume: the unfiltered one must not be used.
    if (cancelled())
        return nullptr;

    return volume;
}

} // namespace fluvel
