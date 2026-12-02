// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_preprocess.hpp"

namespace fluvel
{

std::shared_ptr<const AnyVolume> preprocessVolume(std::shared_ptr<const AnyVolume> volume,
                                                  const VolumeComputeConfig& config,
                                                  std::pair<double, double> noiseRange)
{
    if (!volume || volume->isEmpty())
        return volume;

    // The downscale comes first: the next steps work on the smaller volume.
    if (config.downscale.downscaleEnabled && config.downscale.downscaleFactor > 1)
    {
        if (auto reduced = volume->downscaledByMean(config.downscale.downscaleFactor))
            volume = std::move(reduced);
    }

    if (auto noisy = volume->withNoise(config.noise, noiseRange))
        volume = std::move(noisy);

    if (auto smoothed = volume->filtered(config.filter, noiseRange))
        volume = std::move(smoothed);

    return volume;
}

} // namespace fluvel
