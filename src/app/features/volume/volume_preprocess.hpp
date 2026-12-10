// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "application_settings_types.hpp"

#include <atomic>
#include <memory>
#include <utility>

namespace fluvel
{

/**
 * @brief Runs the preprocessing cascade of a volume: downscale, noise, then filters.
 *
 * Each step is run only if it is enabled in @p config; the same pointer is returned when none
 * is.
 *
 * @param volume Volume to preprocess (the whole volume, or a part of it for a preview).
 * @param config Settings of the volume session.
 * @param noiseRange Range that gives the strength of the additive noises (see
 *                   volume_processing::noiseRange()). It comes from the whole source volume, so the
 *                   noise of a part of a volume or of the downscaled volume is the same as the
 *                   one of the whole volume.
 * @param cancel Optional flag, checked between the steps and during the long filters.
 * @return The preprocessed volume; null when @p cancel became true.
 */
std::shared_ptr<const AnyVolume> preprocessVolume(std::shared_ptr<const AnyVolume> volume,
                                                  const VolumeComputeConfig& config,
                                                  std::pair<double, double> noiseRange,
                                                  const std::atomic<bool>* cancel = nullptr);

} // namespace fluvel
