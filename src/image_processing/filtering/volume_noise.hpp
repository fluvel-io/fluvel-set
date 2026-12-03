// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <random>
#include <type_traits>

namespace fluvel_ip
{

/**
 * @brief Noise added to a volume, to test the robustness of the segmentation.
 *
 * The noises are applied in this order: Gaussian, impulsive, speckle, Rician. Unlike the images
 * (8 bits per pixel), the voxels of a volume have different types and scales (Hounsfield units,
 * 12 bits MRI, ...): the strength of an additive noise is given as a percentage of the intensity
 * range of the volume.
 */
struct VolumeNoiseParams
{
    static constexpr bool kDefaultDisabled{false};

    static constexpr float kDefaultSigmaPercent{2.f};
    static constexpr float kDefaultSaltProbability{0.01f};
    static constexpr float kDefaultSpeckleStdDev{0.16f};

    /// Additive Gaussian noise.
    bool gaussianEnabled{kDefaultDisabled};

    /// Standard deviation, in percent of the intensity range.
    float gaussianSigma{kDefaultSigmaPercent};

    /// Impulsive (salt-and-pepper) noise.
    bool saltEnabled{kDefaultDisabled};

    /// Probability that a voxel is replaced.
    float saltProbability{kDefaultSaltProbability};

    /// Multiplicative speckle noise.
    bool speckleEnabled{kDefaultDisabled};

    /// Standard deviation of the multiplicative factor (around 1).
    float speckleStdDev{kDefaultSpeckleStdDev};

    /// Rician noise (MRI): modulus of the signal with a Gaussian noise on both its parts.
    bool ricianEnabled{kDefaultDisabled};

    /// Standard deviation of each part, in percent of the intensity range.
    float ricianSigma{kDefaultSigmaPercent};

    [[nodiscard]]
    bool isActive() const noexcept
    {
        return gaussianEnabled || saltEnabled || speckleEnabled || ricianEnabled;
    }
};

namespace noise
{

namespace detail
{

/// Converts to the voxel type: rounded and clamped for integers, kept for floating point.
template <typename T>
T fromDouble(double value) noexcept
{
    if constexpr (std::is_floating_point_v<T>)
    {
        return static_cast<T>(value);
    }
    else
    {
        constexpr double kLowest = static_cast<double>(std::numeric_limits<T>::lowest());
        constexpr double kHighest = static_cast<double>(std::numeric_limits<T>::max());

        return static_cast<T>(std::lround(std::clamp(value, kLowest, kHighest)));
    }
}

} // namespace detail

/**
 * @brief Adds a Gaussian noise to each voxel.
 *
 * @param data Voxels.
 * @param count Number of voxels.
 * @param sigma Standard deviation, in the unit of the voxels.
 */
template <typename T>
void addGaussian(T* data, std::size_t count, double sigma)
{
    if (!(sigma > 0.0))
        return;

    std::normal_distribution<double> dist(0.0, sigma);

    auto& gen = rng();

    for (std::size_t i = 0; i < count; ++i)
        data[i] = detail::fromDouble<T>(static_cast<double>(data[i]) + dist(gen));
}

/**
 * @brief Replaces some voxels by the lowest or the highest value (salt-and-pepper noise).
 *
 * @param data Voxels.
 * @param count Number of voxels.
 * @param probability Probability that a voxel is replaced.
 * @param low Value of the pepper (the lowest intensity of the volume).
 * @param high Value of the salt (the highest intensity of the volume).
 */
template <typename T>
void addImpulsive(T* data, std::size_t count, double probability, double low, double high)
{
    probability = std::clamp(probability, 0.0, 1.0);

    if (!(probability > 0.0))
        return;

    std::uniform_real_distribution<double> dist01(0.0, 1.0);
    std::uniform_int_distribution<int> saltOrPepper(0, 1);

    auto& gen = rng();

    const T pepper = detail::fromDouble<T>(low);
    const T salt = detail::fromDouble<T>(high);

    for (std::size_t i = 0; i < count; ++i)
    {
        if (dist01(gen) < probability)
            data[i] = saltOrPepper(gen) ? salt : pepper;
    }
}

/**
 * @brief Multiplies each voxel by a random factor around 1 (speckle noise).
 *
 * @param data Voxels.
 * @param count Number of voxels.
 * @param stdDev Standard deviation of the factor.
 */
template <typename T>
void addSpeckle(T* data, std::size_t count, double stdDev)
{
    if (!(stdDev > 0.0))
        return;

    std::normal_distribution<double> dist(0.0, stdDev);

    auto& gen = rng();

    for (std::size_t i = 0; i < count; ++i)
        data[i] = detail::fromDouble<T>(static_cast<double>(data[i]) * (1.0 + dist(gen)));
}

/**
 * @brief Adds a Rician noise: the modulus of the voxel with a Gaussian noise on its real and on
 *        its imaginary part.
 *
 * It is the noise of a magnitude MRI. The result is never negative, and in the background (low
 * signal) it does not average to zero.
 *
 * @param data Voxels.
 * @param count Number of voxels.
 * @param sigma Standard deviation of each part, in the unit of the voxels.
 */
template <typename T>
void addRician(T* data, std::size_t count, double sigma)
{
    if (!(sigma > 0.0))
        return;

    std::normal_distribution<double> dist(0.0, sigma);

    auto& gen = rng();

    for (std::size_t i = 0; i < count; ++i)
    {
        const double real = static_cast<double>(data[i]) + dist(gen);
        const double imaginary = dist(gen);

        data[i] = detail::fromDouble<T>(std::hypot(real, imaginary));
    }
}

} // namespace noise

} // namespace fluvel_ip
