// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_filters.hpp"
#include "volume_noise.hpp"

#include <atomic>
#include <memory>
#include <utility>

/**
 * @brief Processings that make a new volume from a volume of any voxel type (see AnyVolume).
 *
 * The volume holds the voxels; these functions work on them: they find the type of the voxels
 * (AnyVolume::visit()) and call the algorithms of fluvel_ip. The volume given is never changed:
 * the result is a new volume, shared like the others. They are used by the preparation of the
 * segmentation (see preprocessVolume()) and by the previews.
 */
namespace fluvel::volume_processing
{

/**
 * @brief Copy with each block of @p factor x @p factor x @p factor voxels replaced by their mean.
 *
 * The spacing is multiplied by the factor, so the volume keeps its physical size. Meant to run
 * the segmentation on a smaller volume.
 *
 * @param factor Reduction factor along each axis (at least 2).
 * @return The reduced volume; null when the volume is empty or the factor is lower than 2.
 * @param volume The source volume.
 */
[[nodiscard]] std::shared_ptr<const AnyVolume> downscaledByMean(const AnyVolume& volume,
                                                                int factor);

/**
 * @brief Intensity range that gives the strength of the additive noises and of the anisotropic
 *        diffusion: the range of the content (AnyVolume::displayRange()), or the whole range of
 *        the data if it is reduced to a point.
 */
[[nodiscard]] std::pair<double, double> noiseRange(const AnyVolume& volume) noexcept;

/**
 * @brief Copy with the noises of @p params added (see fluvel_ip::VolumeNoiseParams).
 *
 * The strength of the additive noises is a percentage of the width of @p contentRange, so it
 * means the same thing for a CT in Hounsfield units and for a 12 bits MRI. The values stay in
 * the range of the voxel type.
 *
 * @param params Noises to add.
 * @param contentRange Range that gives the strength of the additive noises: the noiseRange() of
 *                     the whole source volume, so that a part of a volume, or its downscaled
 *                     version, gets the same noise as the whole volume.
 * @return The noisy volume; null when the volume is empty or no noise is enabled.
 * @param volume The source volume.
 */
[[nodiscard]] std::shared_ptr<const AnyVolume> withNoise(const AnyVolume& volume,
                                                         const fluvel_ip::VolumeNoiseParams& params,
                                                         std::pair<double, double> contentRange);

/**
 * @brief Copy of the axial slices from @p first (included) to @p last (excluded).
 *
 * The spacing is kept. Slices are those of the stored volume, which are the axial ones (see
 * VolumeAxis::Axial).
 *
 * @return The slab; null when the volume is empty or the range is empty.
 */
[[nodiscard]] std::shared_ptr<const AnyVolume> axialSlab(const AnyVolume& volume, int first,
                                                         int last);

/**
 * @brief Copy with the filters of @p params applied (see fluvel_ip::VolumeFilterParams).
 *
 * The sizes are in the unit of the spacing of the volume, so the smoothing is the same in
 * millimeters along each axis whatever the spacing. The filters run in this order: median,
 * anisotropic diffusion, then Gaussian smoothing.
 *
 * @param params Filters to apply.
 * @param contentRange Range of the intensities that gives the conduction coefficient of the
 *                     anisotropic diffusion (a percentage of its width). It should come from the
 *                     whole source volume (see noiseRange()).
 * @param cancel Optional flag, checked during the long filters (median, anisotropic diffusion)
 *               and between the filters.
 * @return The filtered volume; null when the volume is empty, no filter is enabled or @p cancel
 *         became true.
 * @param volume The source volume.
 */
[[nodiscard]] std::shared_ptr<const AnyVolume> filtered(const AnyVolume& volume,
                                                        const fluvel_ip::VolumeFilterParams& params,
                                                        std::pair<double, double> contentRange,
                                                        const std::atomic<bool>* cancel = nullptr);

/**
 * @brief Copy with half the voxels along each axis (the maximum of every block of 2 x 2 x 2): a
 *        light version for a fast preview.
 *
 * @param cancel Stops the work early when it becomes true (not used when null).
 * @param ignorePadding Leaves out the values outside AnyVolume::displayRange() (a padding value)
 *                      when taking the maximum of a block.
 *
 * @return Null if the work was cancelled.
 *
 * @pre !volume.isEmpty()
 * @param volume The source volume.
 */
[[nodiscard]] std::shared_ptr<const AnyVolume>
reducedByMaximum(const AnyVolume& volume, const std::atomic<bool>* cancel = nullptr,
                 bool ignorePadding = false);

} // namespace fluvel::volume_processing
