// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "image_owner.hpp"
#include "volume_display.hpp"
#include "volume_filters.hpp"
#include "volume_geometry.hpp"
#include "volume_noise.hpp"
#include "volume_owner.hpp"
#include "volume_rendering.hpp"

#include <array>
#include <atomic>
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
 * @brief Volume whose voxel type is only known at run time (type erasure).
 *
 * The algorithms are written once as templates on fluvel_ip::VolumeView<T>. A volume read
 * from a file has a type given by the file, so the application holds it in an AnyVolume and
 * calls visit() at one place to reach the right instantiation.
 *
 * The voxels are shared, behind a pointer to constant data, by the volumes that differ by their
 * spacing only (see withSpacing()): an AnyVolume has a spacing of its own, given to the views
 * that visit() passes. Nothing changes the voxels once they are in an AnyVolume, so threads can
 * read them at the same time.
 *
 * The voxels are stored as in the file and do not depend on where the volume lies relative to
 * the patient: the methods that show the volume in the radiological convention take that
 * orientation as a parameter (see VolumeGeometry), so that it can change without a new volume.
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

    /**
     * @brief Voxel shown at a pixel of a slice image (see sliceToGray8()).
     *
     * The image follows the radiological convention, so its columns and rows can run against
     * the axes of the volume. The result is clamped to the volume.
     *
     * @return The voxel indices {x, y, z}.
     */
    [[nodiscard]]
    std::array<int, 3> voxelAt(const VolumeOrientation& orientation, fluvel_ip::VolumeAxis axis,
                               int slice, int column, int row) const;

    /**
     * @brief Pixel of the slice image of @p axis showing a voxel: the inverse of voxelAt().
     *
     * @return The pair {column, row}.
     */
    [[nodiscard]]
    std::array<int, 2> pixelOf(const VolumeOrientation& orientation, fluvel_ip::VolumeAxis axis,
                               int x, int y, int z) const;

    /// Value of a voxel (converted to double). @pre The indices lie inside the volume.
    [[nodiscard]]
    double valueAt(int x, int y, int z) const;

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

    /**
     * @brief Slice converted to an 8-bit image for display.
     *
     * The image follows the radiological convention: the head is at the top and the right of
     * the patient is on the left of the image (as if facing the patient), whatever the
     * orientation of the stored volume. In a sagittal slice the front is on the left.
     *
     * @pre !isEmpty() and 0 <= index < sliceCount(axis)
     */
    [[nodiscard]]
    fluvel_ip::ImageOwner sliceToGray8(const VolumeOrientation& orientation,
                                       fluvel_ip::VolumeAxis axis, int index,
                                       const fluvel_ip::VoxelWindow& window) const;

    /**
     * @brief Maximum intensity projection (MIP) of the volume along @p axis.
     *
     * The values are those of the volume, so the display window can change without computing
     * the projection again: see projectionToGray8(). This is the long part (one pass over all
     * the voxels).
     *
     * @pre !isEmpty()
     */
    [[nodiscard]]
    fluvel_ip::VoxelProjection maximumProjection(fluvel_ip::VolumeAxis axis) const;

    /**
     * @brief Maximum intensity projection seen from any direction (see
     *        fluvel_ip::renderMaximumProjection()).
     *
     * With both angles at 0 the image is the coronal projection, in the radiological
     * convention (head up, right of the patient on the left of the image). A positive yaw turns
     * the front of the patient toward the right of the screen, a positive pitch turns it toward
     * the bottom. The result goes to fluvel_ip::projectionToGray8() through a window: the
     * orientation is already applied.
     *
     * @pre !isEmpty()
     */
    [[nodiscard]]
    fluvel_ip::VoxelProjection renderProjection(const VolumeOrientation& orientation,
                                                const fluvel_ip::ProjectionCamera& camera,
                                                int width, int height, double pixelSize,
                                                const fluvel_ip::RenderOptions& options = {}) const;

    /**
     * @brief Where a point of the volume appears on an image made by renderProjection().
     *
     * @param orientation How the volume lies relative to the patient (see VolumeGeometry).
     * @param x Position along x, in voxels (the center of voxel i is at i).
     * @param y Position along y.
     * @param z Position along z.
     * @return The pair {column, row} in pixels (a pixel i covers [i, i + 1]).
     * @see renderProjection() for the other parameters.
     */
    [[nodiscard]]
    std::array<double, 2>
    projectPoint(const VolumeOrientation& orientation, const fluvel_ip::ProjectionCamera& camera,
                 int width, int height, double pixelSize, double x, double y, double z) const;

    /**
     * @brief Draws three planes of the volume over an image made by renderProjection().
     *
     * @param orientation How the volume lies relative to the patient (see VolumeGeometry).
     * @param at Position of the planes along x, y and z, in voxels.
     * @param colors Red, green and blue of the planes perpendicular to x, y and z.
     * @param surface The rendering with its depths (RenderOptions::recordDepth), so that the
     *                parts of the planes behind a surface are hidden; null to draw over all.
     * @return RGBA pixels with premultiplied colors, row by row (see renderPlaneOverlay()).
     * @see renderProjection() for the other parameters.
     */
    [[nodiscard]]
    std::vector<std::uint8_t>
    renderPlanes(const VolumeOrientation& orientation, const fluvel_ip::ProjectionCamera& camera,
                 int width, int height, double pixelSize, const std::array<double, 3>& at,
                 const std::array<std::array<std::uint8_t, 3>, 3>& colors,
                 const fluvel_ip::VoxelProjection* surface) const;

    /**
     * @brief Draws a surface made of voxels (the boundary of a segmentation) as a translucent lit
     *        shell over an image made by renderProjection().
     *
     * @param orientation How the volume lies relative to the patient (see VolumeGeometry).
     * @param voxels The voxels of the surface.
     * @param color Red, green and blue of the shell.
     * @param layer The layer of the surface to draw: 0 is the nearest to the viewer, 1 the next
     *              one, and so on; -1 is the farthest one, -2 the one before it...
     * @param alpha Opacity of the shell, from 0 to 1.
     * @param stride Only one voxel out of @p stride is drawn (1 = all).
     * @param surface The rendering with its depths (RenderOptions::recordDepth): the shell is
     *                fainter where it lies behind the surface that the rendering met; null to
     *                draw it over everything.
     * @param voxelScale Size of a drawn voxel in voxels of this volume (see
     *                   fluvel_ip::renderVoxelSurface()).
     * @return RGBA pixels with premultiplied colors, row by row (see renderVoxelSurface()).
     * @see renderProjection() for the other parameters.
     */
    [[nodiscard]]
    std::vector<std::uint8_t> renderVoxelSurface(
        const VolumeOrientation& orientation, const fluvel_ip::ProjectionCamera& camera, int width,
        int height, double pixelSize, const std::vector<fluvel_ip::VoxelIndex>& voxels,
        const std::array<std::uint8_t, 3>& color, int layer = 0,
        double alpha = fluvel_ip::kVoxelSurfaceAlpha, std::size_t stride = 1,
        const fluvel_ip::VoxelProjection* surface = nullptr, double voxelScale = 1.0) const;

    /**
     * @brief Copy with @p factor times fewer voxels along each axis, each voxel being the mean of
     *        a block of the volume (the blocks at the far sides may be smaller).
     *
     * The spacing is multiplied by the factor, so the volume keeps its physical size. Meant to run
     * the segmentation on a smaller volume.
     *
     * @param factor Reduction factor along each axis (at least 2).
     * @return The reduced volume; null when the volume is empty or the factor is lower than 2.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> downscaledByMean(int factor) const;

    /**
     * @brief Copy with the noises of @p params added (see fluvel_ip::VolumeNoiseParams).
     *
     * The strength of the additive noises is a percentage of displayRange(), so it means the
     * same thing for a CT in Hounsfield units and for a 12 bits MRI. The values stay in the
     * range of the voxel type.
     *
     * @param params Noises to add.
     * @return The noisy volume; null when the volume is empty or no noise is enabled.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> withNoise(const fluvel_ip::VolumeNoiseParams& params) const;

    /**
     * @brief Intensity range that gives the strength of the additive noises: the range of the
     *        content (displayRange()), or the whole range of the data if it is reduced to a
     *        point.
     */
    [[nodiscard]]
    std::pair<double, double> noiseRange() const noexcept;

    /**
     * @brief Same as withNoise(), with the strength of the additive noises given by @p range
     *        (a percentage of its width) instead of noiseRange().
     *
     * Lets a part of a volume, or its downscaled version, get the same noise as the whole
     * volume.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> withNoise(const fluvel_ip::VolumeNoiseParams& params,
                                               std::pair<double, double> range) const;

    /**
     * @brief Copy of the axial slices from @p first (included) to @p last (excluded).
     *
     * The spacing is kept. Slices are those of the stored volume, which
     * are the axial ones (see VolumeAxis::Axial).
     *
     * @return The slab; null when the volume is empty or the range is empty.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> axialSlab(int first, int last) const;

    /// How the axes of the volume lie on the screen in the radiological display (the one of
    /// renderProjection()).
    [[nodiscard]]
    fluvel_ip::VolumeRenderFrame renderFrame(const VolumeOrientation& orientation) const;

    /**
     * @brief Voxels as 16-bit numbers, for a 3D texture: @p low becomes 0 and @p high 65535.
     *
     * The voxels outside the range are clamped. The order is the one of the storage (x, then y,
     * then z).
     *
     * @return One number per voxel; empty when the volume is empty or the range is empty.
     */
    [[nodiscard]]
    std::vector<std::uint16_t> toNormalizedU16(double low, double high) const;

    /**
     * @brief Copy with the filters of @p params applied (see fluvel_ip::VolumeFilterParams).
     *
     * The sizes are in the unit of the spacing of the volume, so the smoothing is the same in
     * millimeters along each axis whatever the spacing. The filters run in this order:
     * median, anisotropic diffusion, then Gaussian smoothing.
     *
     * @param params Filters to apply.
     * @param contentRange Range of the intensities that gives the conduction coefficient of the
     *                     anisotropic diffusion (a percentage of its width). It should come
     *                     from the whole source volume (see noiseRange()).
     * @param cancel Optional flag, checked during the long filters (median, anisotropic
     *               diffusion) and between the filters.
     * @return The filtered volume; null when the volume is empty, no filter is enabled or
     *         @p cancel became true.
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> filtered(const fluvel_ip::VolumeFilterParams& params,
                                              std::pair<double, double> contentRange,
                                              const std::atomic<bool>* cancel = nullptr) const;

    /**
     * @brief Copy with half the voxels along each axis (the maximum of every block of
     *        2 x 2 x 2): a light version for a fast preview.
     *
     * @param cancel Stops the work early when it becomes true (not used when null).
     * @param ignorePadding Leaves out the values outside displayRange() (a padding value) when
     *                      taking the maximum of a block.
     *
     * @return Null if the work was cancelled.
     *
     * @pre !isEmpty()
     */
    [[nodiscard]]
    std::shared_ptr<const AnyVolume> reducedByMaximum(const std::atomic<bool>* cancel = nullptr,
                                                      bool ignorePadding = false) const;

    /**
     * @brief Projection of maximumProjection() converted to an 8-bit image for display.
     *
     * The image follows the same radiological convention as sliceToGray8().
     */
    [[nodiscard]]
    fluvel_ip::ImageOwner projectionToGray8(const VolumeOrientation& orientation,
                                            const fluvel_ip::VoxelProjection& projection,
                                            fluvel_ip::VolumeAxis axis,
                                            const fluvel_ip::VoxelWindow& window) const;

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

private:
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
