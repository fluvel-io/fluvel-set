// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "image_owner.hpp"
#include "volume_display.hpp"
#include "volume_geometry.hpp"
#include "volume_rendering.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief What the views draw from a volume of any voxel type (see AnyVolume): its slices, its
 *        projections and what goes over them, and the 3D texture.
 *
 * The volume holds the voxels as they are stored in the file; where they lie relative to the
 * patient is its orientation (see VolumeGeometry), given to each function. The images follow the
 * radiological convention whatever the orientation: the head at the top, the right of the patient
 * on the left of the image (as if facing the patient), the front on the left of a sagittal slice.
 * The orientation can so change without a new volume.
 *
 * These functions find the type of the voxels (AnyVolume::visit()) and call the algorithms of
 * fluvel_ip (volume_display, volume_rendering); the volume is never changed. They are used by
 * the views (slices, MIP, 3D) and by the previews.
 */
namespace fluvel::volume_drawing
{

/**
 * @name Slices
 * @{
 */

/**
 * @brief Slice converted to an 8-bit image for display.
 *
 * The image follows the radiological convention: the head is at the top and the right of the
 * patient is on the left of the image (as if facing the patient), whatever the orientation of
 * the stored volume. In a sagittal slice the front is on the left.
 *
 * @pre !volume.isEmpty() and 0 <= index < volume.sliceCount(axis)
 */
[[nodiscard]] fluvel_ip::ImageOwner sliceToGray8(const AnyVolume& volume,
                                                 const VolumeOrientation& orientation,
                                                 fluvel_ip::VolumeAxis axis, int index,
                                                 const fluvel_ip::VoxelWindow& window);

/**
 * @brief Voxel shown at a pixel of a slice image (see sliceToGray8()).
 *
 * The image follows the radiological convention, so its columns and rows can run against the
 * axes of the volume. The result is clamped to the volume.
 *
 * @return The voxel indices {x, y, z}.
 */
[[nodiscard]] std::array<int, 3> voxelAt(const AnyVolume& volume,
                                         const VolumeOrientation& orientation,
                                         fluvel_ip::VolumeAxis axis, int slice, int column,
                                         int row);

/**
 * @brief Pixel of the slice image of @p axis showing a voxel: the inverse of voxelAt().
 *
 * @return The pair {column, row}.
 */
[[nodiscard]] std::array<int, 2> pixelOf(const AnyVolume& volume,
                                         const VolumeOrientation& orientation,
                                         fluvel_ip::VolumeAxis axis, int x, int y, int z);

/** @} */

/**
 * @name Projections (the MIP view)
 * @{
 */

/// How the axes of the volume lie on the screen in the radiological display (the one of
/// renderProjection()).
[[nodiscard]] fluvel_ip::VolumeRenderFrame renderFrame(const VolumeOrientation& orientation);

/**
 * @brief Maximum intensity projection seen from any direction (see
 *        fluvel_ip::renderMaximumProjection()).
 *
 * With both angles at 0 the image is the coronal projection, in the radiological convention
 * (head up, right of the patient on the left of the image). A positive yaw turns the front of
 * the patient toward the right of the screen, a positive pitch turns it toward the bottom. The
 * result goes to fluvel_ip::projectionToGray8() through a window: the orientation is already
 * applied.
 *
 * @pre !volume.isEmpty()
 */
[[nodiscard]] fluvel_ip::VoxelProjection
renderProjection(const AnyVolume& volume, const VolumeOrientation& orientation,
                 const fluvel_ip::ProjectionCamera& camera, int width, int height, double pixelSize,
                 const fluvel_ip::RenderOptions& options = {});

/**
 * @brief Where a point of the volume appears on an image made by renderProjection().
 *
 * @param x Position along x, in voxels (the center of voxel i is at i).
 * @param y Position along y.
 * @param z Position along z.
 * @return The pair {column, row} in pixels (a pixel i covers [i, i + 1]).
 * @see renderProjection() for the other parameters.
 * @param volume The volume.
 * @param orientation Its orientation.
 * @param camera Camera of the projection.
 * @param width Width of the image, in pixels.
 * @param height Height of the image, in pixels.
 * @param pixelSize Size of a pixel of the image (see renderProjection()).
 */
[[nodiscard]] std::array<double, 2> projectPoint(const AnyVolume& volume,
                                                 const VolumeOrientation& orientation,
                                                 const fluvel_ip::ProjectionCamera& camera,
                                                 int width, int height, double pixelSize, double x,
                                                 double y, double z);

/**
 * @brief Draws three planes of the volume over an image made by renderProjection().
 *
 * @param at Position of the planes along x, y and z, in voxels.
 * @param colors Red, green and blue of the planes perpendicular to x, y and z.
 * @param surface The rendering with its depths (RenderOptions::recordDepth), so that the parts
 *                of the planes behind a surface are hidden; null to draw over all.
 * @return RGBA pixels with premultiplied colors, row by row (see
 *         fluvel_ip::renderPlaneOverlay()).
 * @see renderProjection() for the other parameters.
 * @param volume The volume.
 * @param orientation Its orientation.
 * @param camera Camera of the projection.
 * @param width Width of the image, in pixels.
 * @param height Height of the image, in pixels.
 * @param pixelSize Size of a pixel of the image (see renderProjection()).
 */
[[nodiscard]] std::vector<std::uint8_t>
renderPlanes(const AnyVolume& volume, const VolumeOrientation& orientation,
             const fluvel_ip::ProjectionCamera& camera, int width, int height, double pixelSize,
             const std::array<double, 3>& at,
             const std::array<std::array<std::uint8_t, 3>, 3>& colors,
             const fluvel_ip::VoxelProjection* surface);

/**
 * @brief Draws a surface made of voxels (the boundary of a segmentation) as a translucent lit
 *        shell over an image made by renderProjection().
 *
 * @param voxels The voxels of the surface.
 * @param color Red, green and blue of the shell.
 * @param layer The layer of the surface to draw: 0 is the nearest to the viewer, 1 the next one,
 *              and so on; -1 is the farthest one, -2 the one before it...
 * @param alpha Opacity of the shell, from 0 to 1.
 * @param stride Only one voxel out of @p stride is drawn (1 = all).
 * @param surface The rendering with its depths (RenderOptions::recordDepth): the shell is
 *                fainter where it lies behind the surface that the rendering met; null to draw
 *                it over everything.
 * @param voxelScale Size of a drawn voxel in voxels of this volume (see
 *                   fluvel_ip::renderVoxelSurface()).
 * @return RGBA pixels with premultiplied colors, row by row (see
 *         fluvel_ip::renderVoxelSurface()).
 * @see renderProjection() for the other parameters.
 * @param volume The volume.
 * @param orientation Its orientation.
 * @param camera Camera of the projection.
 * @param width Width of the image, in pixels.
 * @param height Height of the image, in pixels.
 * @param pixelSize Size of a pixel of the image (see renderProjection()).
 */
[[nodiscard]] std::vector<std::uint8_t>
renderVoxelSurface(const AnyVolume& volume, const VolumeOrientation& orientation,
                   const fluvel_ip::ProjectionCamera& camera, int width, int height,
                   double pixelSize, const std::vector<fluvel_ip::VoxelIndex>& voxels,
                   const std::array<std::uint8_t, 3>& color, int layer = 0,
                   double alpha = fluvel_ip::kVoxelSurfaceAlpha, std::size_t stride = 1,
                   const fluvel_ip::VoxelProjection* surface = nullptr, double voxelScale = 1.0);

/** @} */

/**
 * @name 3D view
 * @{
 */

/**
 * @brief Voxels as 16-bit numbers, for a 3D texture: @p low becomes 0 and @p high 65535.
 *
 * The voxels outside the range are clamped. The order is the one of the storage (x, then y,
 * then z). The 3D view places the texture with renderFrame().
 *
 * @return One number per voxel; empty when the volume is empty or the range is empty.
 */
[[nodiscard]] std::vector<std::uint16_t> toNormalizedU16(const AnyVolume& volume, double low,
                                                         double high);

/** @} */

} // namespace fluvel::volume_drawing
