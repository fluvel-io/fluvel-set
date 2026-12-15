// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "contour_types.hpp"
#include "image_view.hpp"
#include "volume_view.hpp"

#include <cstdint>
#include <variant>

namespace fluvel_ip
{

template <int N>
class ContourPointND;
using ContourPoint = ContourPointND<2>;
template <int N>
class ContourDataND;
using ContourData = ContourDataND<2>;
struct ContourDiagnostics;
enum class SwitchDirection;

/**
 * @brief Status of a speed model.
 *
 * Used to report initialization or runtime failures during contour evolution.
 */
enum class SpeedModelStatus
{
    Ok,            ///< Model is valid and operational.
    InitFailed,    ///< Initialization failed (e.g. invalid data).
    RuntimeFailure ///< Runtime error occurred during evolution.
};

/**
 * @brief Image view type received by the speed models of N-dimensional images.
 *
 * It names the view the speed models receive: ImageView for 2D images.
 * Further dimensions specialize AnyViewOf, e.g. as a std::variant of the
 * supported volume views, so that a single virtual function covers every
 * supported pixel type.
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
struct AnyViewOf;

template <>
struct AnyViewOf<2>
{
    using type = ImageView;
};

/// Volumes: one alternative per supported voxel type.
template <>
struct AnyViewOf<3>
{
    using type = std::variant<VolumeView<uint8_t>, VolumeView<int8_t>, VolumeView<uint16_t>,
                              VolumeView<int16_t>, VolumeView<uint32_t>, VolumeView<int32_t>,
                              VolumeView<float>>;
};

template <int N>
using AnyView = typename AnyViewOf<N>::type;

/// Size of a 2D view along each axis.
[[nodiscard]]
inline Offset<2> viewExtents(const ImageView& image) noexcept
{
    return {image.width(), image.height()};
}

/// Size of a volume view along each axis.
template <Voxel T>
[[nodiscard]]
inline Offset<3> viewExtents(const VolumeView<T>& volume) noexcept
{
    return {volume.width(), volume.height(), volume.depth()};
}

/// Size of any supported volume view along each axis.
/// The variant is never valueless, so visit() cannot throw.
[[nodiscard]]
// NOLINTNEXTLINE(bugprone-exception-escape)
inline Offset<3> viewExtents(const AnyView<3>& volume) noexcept
{
    return std::visit(
        [](const auto& v)
        {
            return viewExtents(v);
        },
        volume);
}

/**
 * @brief Interface for speed models used in active contour evolution.
 *
 * A speed model defines how the contour evolves by computing a speed value
 * for each contour point. It can optionally react to lifecycle events such as:
 * - image change
 * - iteration steps
 * - topology changes (switch in/out)
 *
 * This interface enables interchangeable models (e.g. grayscale, color, texture).
 *
 * @tparam N Number of dimensions of the grid: 2 for an image, 3 for a volume.
 */
template <int N>
class SpeedModelND
{
public:
    /// Virtual destructor.
    virtual ~SpeedModelND() = default;

    /// Interface: not copyable, to avoid slicing.
    SpeedModelND() = default;
    SpeedModelND(const SpeedModelND&) = delete;
    SpeedModelND& operator=(const SpeedModelND&) = delete;

    /**
     * @brief Called when a new input image is provided.
     *
     * This method can be used to initialize or update internal state
     * (e.g. region statistics, histograms, precomputed terms).
     *
     * ⚠️ Lifetime requirement:
     * The provided view may be stored and reused by the implementation.
     * The underlying image data MUST remain valid for the entire duration
     * of its usage (typically until the next call to onImageChanged()).
     *
     * Passing a temporary or short-lived view may lead to undefined behavior.
     * Use an ImageOwner to guarantee safe lifetime when needed.
     *
     * @param image Input image.
     * @param contour Current contour data.
     */
    virtual void onImageChanged([[maybe_unused]] const AnyView<N>& image,
                                [[maybe_unused]] const ContourDataND<N>& contour)
    {
    }

    /**
     * @brief Called at the beginning of each Cycle 1 iteration.
     *
     * Can be used to update internal statistics incrementally.
     */
    virtual void onStepCycle1()
    {
    }

    /**
     * @brief Compute speed for a contour point.
     *
     * This is the core method of the speed model.
     *
     * @param point Contour point to update.
     * @param phi Discrete level-set function.
     */
    virtual void computeSpeed(ContourPointND<N>& point, const DiscreteLevelSetND<N>& phi) = 0;

    /**
     * @brief Called when a point switches region (in/out).
     *
     * Useful to update incremental statistics.
     *
     * @param point Contour point involved in the switch.
     * @param direction Direction of the switch.
     */
    virtual void onSwitch([[maybe_unused]] const ContourPointND<N>& point,
                          [[maybe_unused]] SwitchDirection direction)
    {
    }

    /**
     * @brief Fill diagnostic information.
     *
     * @param diagnostics Output diagnostics structure.
     */
    virtual void fillDiagnostics([[maybe_unused]] ContourDiagnostics& diagnostics) const
    {
    }

    /**
     * @brief Get current model status.
     *
     * @return Status of the model.
     */
    virtual SpeedModelStatus status() const
    {
        return status_;
    }

protected:
    /// Internal status of the model.
    SpeedModelStatus status_{SpeedModelStatus::Ok};
};

/// Speed model of 2D images.
using ISpeedModel = SpeedModelND<2>;

} // namespace fluvel_ip
