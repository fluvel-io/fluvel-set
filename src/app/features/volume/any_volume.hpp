// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_display.hpp"
#include "volume_owner.hpp"

#include <cstdint>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace fluvel
{

/**
 * @brief Voxel types a loaded volume can have.
 */
enum class VoxelType
{
    UInt8,
    UInt16,
    Int16,
    Int32,
    Float32,
    Int8,
    UInt32
};

/// Size in bytes of one voxel of the given type.
[[nodiscard]]
int bytesPerVoxel(VoxelType type) noexcept;

/// Short name of a voxel type ("uint8", "int8", "uint16", "int16", "uint32", "int32", "float32").
[[nodiscard]]
const char* voxelTypeName(VoxelType type) noexcept;

/**
 * @brief The data of a volume whose voxel type is only known at run time (type erasure): its
 *        voxels, its spacing, and their statistics.
 *
 * The algorithms are written once as templates on fluvel_ip::VolumeView<T>. A volume read
 * from a file has a type given by the file, so the application holds it in an AnyVolume and
 * calls visit() at one place to reach the right instantiation.
 *
 * An AnyVolume only holds the data; what is done with them lives elsewhere:
 * - volume_processing makes a new volume from a volume (downscale, noise, filters...);
 * - volume_drawing makes the images of the views (slices, projections, 3D texture);
 * - the algorithms themselves are in fluvel_ip.
 *
 * The voxels are shared, behind a pointer to constant data, by the volumes that differ by their
 * spacing only (see withSpacing()): an AnyVolume has a spacing of its own, given to the views
 * that visit() passes. Nothing changes the voxels once they are in an AnyVolume, so threads can
 * read them at the same time.
 *
 * The statistics (the range of the values, the histogram, the window shown by default) are
 * computed once, when the volume is built: they describe the data and are shared by every view.
 *
 * The voxels are stored as in the file and do not depend on where the volume lies relative to
 * the patient: that is its orientation (see VolumeGeometry), kept beside it and given to what
 * draws it (see volume_drawing), so that it can change without a new volume.
 */
class AnyVolume
{
public:
    /// The voxels, shared (and never changed) by the volumes that differ by their spacing only.
    template <fluvel_ip::Voxel T>
    using SharedVoxels = std::shared_ptr<const fluvel_ip::VolumeOwner<T>>;

    using Storage =
        std::variant<SharedVoxels<std::uint8_t>, SharedVoxels<std::uint16_t>,
                     SharedVoxels<std::int16_t>, SharedVoxels<std::int32_t>, SharedVoxels<float>,
                     SharedVoxels<std::int8_t>, SharedVoxels<std::uint32_t>>;

    /// Empty volume.
    AnyVolume() = default;

    /// Take the ownership of a typed volume.
    template <fluvel_ip::Voxel T>
    explicit AnyVolume(fluvel_ip::VolumeOwner<T> volume)
        : spacing_(volume.spacing())
        , storage_(std::make_shared<const fluvel_ip::VolumeOwner<T>>(std::move(volume)))
    {
        range_ = visit(
            [](const auto& v)
            {
                return fluvel_ip::valueRange(v);
            });

        histogram_ = visit(
            [this](const auto& v)
            {
                return fluvel_ip::voxelHistogram(v, range_.first, range_.second);
            });

        computeDefaultWindow();
    }

    /**
     * @name Voxels
     * @{
     */

    [[nodiscard]]
    VoxelType type() const noexcept;

    [[nodiscard]]
    bool isEmpty() const noexcept;

    [[nodiscard]]
    int width() const noexcept;

    [[nodiscard]]
    int height() const noexcept;

    [[nodiscard]]
    int depth() const noexcept;

    [[nodiscard]]
    const fluvel_ip::VoxelSpacing& spacing() const noexcept
    {
        return spacing_;
    }

    /**
     * @brief The same volume with another spacing.
     *
     * The voxels are shared, not copied: only the spacing differs. Both volumes stay valid and
     * unchanged, so a thread that reads one of them is not disturbed.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> withSpacing(const fluvel_ip::VoxelSpacing& spacing) const;

    /// Number of slices along @p axis (0 for an empty volume).
    [[nodiscard]]
    int sliceCount(fluvel_ip::VolumeAxis axis) const noexcept;

    /// Value of a voxel (converted to double). @pre The indices lie inside the volume.
    [[nodiscard]]
    double valueAt(int x, int y, int z) const;

    /** @} */

    /**
     * @name Statistics, computed once at construction
     * @{
     */

    /// Smallest and largest voxel values, computed once at construction.
    [[nodiscard]]
    std::pair<double, double> valueRange() const noexcept
    {
        return range_;
    }

    /**
     * @brief Range of values worth showing: the values of the volume without a padding value.
     *
     * Same as valueRange(), except when a value shared by many voxels and far from the others
     * (the outside of the field of view of a scanner) hides the useful values: the range is then
     * the one of the other values. Always contains defaultWindow() (except for 8 bits, which
     * keeps the whole range).
     */
    [[nodiscard]]
    std::pair<double, double> displayRange() const noexcept
    {
        return displayRange_;
    }

    /// Number of voxels for each range of values, computed once at construction.
    [[nodiscard]]
    const fluvel_ip::VoxelHistogram& histogram() const noexcept
    {
        return histogram_;
    }

    /**
     * @brief Window shown by default.
     *
     * 0..255 for 8 bits, except for a mask or a map of labels (8 bits, with values from 0 to 15 at
     * most, at least two different ones) which is shown from its smallest to its largest value.
     * Otherwise the values between the 1st and the 99th percentile, so
     * that a few very high or very low voxels (noise) do not squeeze the interesting values into
     * a few gray levels. A padding value shared by more than 1 % of the voxels (the outside of the
     * field of view of a scanner) is not counted. The whole value range when these two percentiles
     * are equal.
     */
    [[nodiscard]]
    fluvel_ip::VoxelWindow defaultWindow() const noexcept
    {
        return defaultWindow_;
    }

    /** @} */

    /**
     * @name Typed access, for the algorithms (see volume_processing and volume_drawing)
     * @{
     */

    /**
     * @brief Call @p visitor with a view of the typed volume (a fluvel_ip::VolumeView<T>), which
     *        has the spacing of this volume.
     *
     * The view reads the voxels of this volume: it is valid as long as the volume is.
     */
    template <typename Visitor>
    decltype(auto) visit(Visitor&& visitor) const
    {
        return std::visit(
            [&](const auto& voxels) -> decltype(auto)
            {
                using View = decltype(voxels->view());

                // An empty volume (built by default) has no voxels.
                if (!voxels)
                    return visitor(View());

                const View own = voxels->view();

                if (own.isEmpty())
                    return visitor(own);

                // The same voxels, with the spacing of this volume.
                return visitor(
                    View(own.data(), own.width(), own.height(), own.depth(), 0, 0, spacing_));
            },
            storage_);
    }

    /**
     * @brief Call @p visitor with a copy of the typed voxels (a fluvel_ip::VolumeOwner<T>) that
     *        has the spacing of this volume, for an operation that changes them in place.
     *
     * @pre The volume is not empty.
     */
    template <typename Visitor>
    decltype(auto) visitCopy(Visitor&& visitor) const
    {
        return std::visit(
            [&](const auto& voxels) -> decltype(auto)
            {
                auto copy = *voxels;
                copy.setSpacing(spacing_);
                return visitor(std::move(copy));
            },
            storage_);
    }

    /** @} */

private:
    void computeDefaultWindow();

    // The spacing comes first: the constructor reads it before it moves the voxels.
    fluvel_ip::VoxelSpacing spacing_;
    Storage storage_;
    std::pair<double, double> range_{0.0, 0.0};
    std::pair<double, double> displayRange_{0.0, 0.0};
    fluvel_ip::VoxelHistogram histogram_;
    fluvel_ip::VoxelWindow defaultWindow_{0.0, 0.0};
};

} // namespace fluvel
