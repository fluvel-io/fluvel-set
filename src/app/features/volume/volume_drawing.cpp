// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_drawing.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fluvel::volume_drawing
{

namespace
{

/// Mirrors a gray image from left to right and/or from top to bottom.
void flip(fluvel_ip::ImageOwner& image, bool horizontal, bool vertical)
{
    const int width = image.width();
    const int height = image.height();

    if (horizontal)
    {
        for (int y = 0; y < height; ++y)
        {
            std::uint8_t* row = image.rowPtr(y);
            std::reverse(row, row + width);
        }
    }

    if (vertical)
    {
        for (int y = 0; y < height / 2; ++y)
        {
            std::uint8_t* top = image.rowPtr(y);
            std::uint8_t* bottom = image.rowPtr(height - 1 - y);
            std::swap_ranges(top, top + width, bottom);
        }
    }
}

/// Mirrors a slice (or a projection) cut along @p axis to the radiological convention: the columns
/// must go toward the left of the patient (toward the back in a sagittal image) and the rows
/// toward the feet (toward the back in an axial image). An axis that runs the other way is
/// mirrored.
void toRadiological(fluvel_ip::ImageOwner& image, fluvel_ip::VolumeAxis axis,
                    const fluvel::VolumeOrientation& orientation)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            flip(image, orientation.xToRight, orientation.yToAnterior);
            break;
        case fluvel_ip::VolumeAxis::Coronal:
            flip(image, orientation.xToRight, orientation.zToSuperior);
            break;
        case fluvel_ip::VolumeAxis::Sagittal:
            flip(image, orientation.yToAnterior, orientation.zToSuperior);
            break;
    }
}

/// Which volume axis runs along the columns and along the rows of a slice image, and whether the
/// radiological convention mirrors them (see toRadiological()).
struct SliceFrame
{
    int columnAxis; // 0 = x, 1 = y, 2 = z
    int rowAxis;
    bool flipColumns;
    bool flipRows;
};

SliceFrame sliceFrame(fluvel_ip::VolumeAxis axis, const fluvel::VolumeOrientation& o)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return {0, 1, o.xToRight, o.yToAnterior};
        case fluvel_ip::VolumeAxis::Coronal:
            return {0, 2, o.xToRight, o.zToSuperior};
        case fluvel_ip::VolumeAxis::Sagittal:
            return {1, 2, o.yToAnterior, o.zToSuperior};
    }

    return {0, 1, false, false};
}

int sliceAxisOf(fluvel_ip::VolumeAxis axis)
{
    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return 2;
        case fluvel_ip::VolumeAxis::Coronal:
            return 1;
        case fluvel_ip::VolumeAxis::Sagittal:
            return 0;
    }

    return 2;
}

/// The radiological display: the screen right is the left of the patient, the bottom of the
/// screen is the feet, and the viewer looks at the patient from the front (the depth goes toward
/// the back).
fluvel_ip::VolumeRenderFrame radiologicalFrame(const fluvel::VolumeOrientation& orientation)
{
    fluvel_ip::VolumeRenderFrame frame;
    frame.signX = orientation.xToRight ? -1.0 : 1.0;
    frame.signY = orientation.yToAnterior ? -1.0 : 1.0;
    frame.signZ = orientation.zToSuperior ? -1.0 : 1.0;

    return frame;
}

} // namespace

fluvel_ip::ImageOwner sliceToGray8(const AnyVolume& volume, const VolumeOrientation& orientation,
                                   fluvel_ip::VolumeAxis axis, int index,
                                   const fluvel_ip::VoxelWindow& window)
{
    auto image = volume.visit(
        [&](const auto& v)
        {
            return fluvel_ip::sliceToGray8(v, axis, index, window);
        });

    toRadiological(image, axis, orientation);

    return image;
}

std::array<int, 3> voxelAt(const AnyVolume& volume, const VolumeOrientation& orientation,
                           fluvel_ip::VolumeAxis axis, int slice, int column, int row)
{
    const std::array<int, 3> size{volume.width(), volume.height(), volume.depth()};
    const SliceFrame f = sliceFrame(axis, orientation);

    const auto clampTo = [&size](int axisIndex, int value)
    {
        return std::clamp(value, 0, std::max(size[axisIndex] - 1, 0));
    };

    std::array<int, 3> voxel{};
    voxel[sliceAxisOf(axis)] = clampTo(sliceAxisOf(axis), slice);

    column = clampTo(f.columnAxis, column);
    row = clampTo(f.rowAxis, row);

    voxel[f.columnAxis] = f.flipColumns ? size[f.columnAxis] - 1 - column : column;
    voxel[f.rowAxis] = f.flipRows ? size[f.rowAxis] - 1 - row : row;

    return voxel;
}

std::array<int, 2> pixelOf(const AnyVolume& volume, const VolumeOrientation& orientation,
                           fluvel_ip::VolumeAxis axis, int x, int y, int z)
{
    const std::array<int, 3> size{volume.width(), volume.height(), volume.depth()};
    const std::array<int, 3> voxel{x, y, z};
    const SliceFrame f = sliceFrame(axis, orientation);

    const int column =
        f.flipColumns ? size[f.columnAxis] - 1 - voxel[f.columnAxis] : voxel[f.columnAxis];
    const int row = f.flipRows ? size[f.rowAxis] - 1 - voxel[f.rowAxis] : voxel[f.rowAxis];

    return {column, row};
}

fluvel_ip::VolumeRenderFrame renderFrame(const VolumeOrientation& orientation)
{
    return radiologicalFrame(orientation);
}

fluvel_ip::VoxelProjection renderProjection(const AnyVolume& volume,
                                            const VolumeOrientation& orientation,
                                            const fluvel_ip::ProjectionCamera& camera, int width,
                                            int height, double pixelSize,
                                            const fluvel_ip::RenderOptions& options)
{
    const fluvel_ip::VolumeRenderFrame frame = radiologicalFrame(orientation);

    return volume.visit(
        [&](const auto& v)
        {
            return fluvel_ip::renderMaximumProjection(v, frame, camera, width, height, pixelSize,
                                                      options);
        });
}

std::array<double, 2> projectPoint(const AnyVolume& volume, const VolumeOrientation& orientation,
                                   const fluvel_ip::ProjectionCamera& camera, int width, int height,
                                   double pixelSize, double x, double y, double z)
{
    const auto point = fluvel_ip::projectIndexPoint(
        radiologicalFrame(orientation), volume.spacing(), volume.width(), volume.height(),
        volume.depth(), camera, width, height, pixelSize, x, y, z);

    return {point.x, point.y};
}

std::vector<std::uint8_t> renderPlanes(const AnyVolume& volume,
                                       const VolumeOrientation& orientation,
                                       const fluvel_ip::ProjectionCamera& camera, int width,
                                       int height, double pixelSize,
                                       const std::array<double, 3>& at,
                                       const std::array<std::array<std::uint8_t, 3>, 3>& colors,
                                       const fluvel_ip::VoxelProjection* surface)
{
    return fluvel_ip::renderPlaneOverlay(radiologicalFrame(orientation), volume.spacing(),
                                         volume.width(), volume.height(), volume.depth(), camera,
                                         width, height, pixelSize, at, colors, surface);
}

std::vector<std::uint8_t>
renderVoxelSurface(const AnyVolume& volume, const VolumeOrientation& orientation,
                   const fluvel_ip::ProjectionCamera& camera, int width, int height,
                   double pixelSize, const std::vector<fluvel_ip::VoxelIndex>& voxels,
                   const std::array<std::uint8_t, 3>& color, int layer, double alpha,
                   std::size_t stride, const fluvel_ip::VoxelProjection* surface, double voxelScale)
{
    return fluvel_ip::renderVoxelSurface(radiologicalFrame(orientation), volume.spacing(),
                                         volume.width(), volume.height(), volume.depth(), camera,
                                         width, height, pixelSize, voxels, color, layer, alpha,
                                         stride, surface, voxelScale);
}

std::vector<std::uint16_t> toNormalizedU16(const AnyVolume& volume, double low, double high)
{
    if (volume.isEmpty() || !(high > low))
        return {};

    return volume.visit(
        [&](const auto& owner)
        {
            const std::size_t count = static_cast<std::size_t>(owner.width()) *
                                      static_cast<std::size_t>(owner.height()) *
                                      static_cast<std::size_t>(owner.depth());

            const auto* voxels = owner.data();

            const double scale = 65535.0 / (high - low);

            std::vector<std::uint16_t> result(count);

            for (std::size_t i = 0; i < count; ++i)
            {
                const double normalized = (static_cast<double>(voxels[i]) - low) * scale;

                result[i] =
                    static_cast<std::uint16_t>(std::lround(std::clamp(normalized, 0.0, 65535.0)));
            }

            return result;
        });
}

} // namespace fluvel::volume_drawing
