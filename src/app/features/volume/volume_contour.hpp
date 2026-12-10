// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QMetaType>

#ifndef Q_MOC_RUN

#include "neighborhood.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#endif

namespace fluvel
{

/**
 * @brief The two boundaries of the contour of a volume, at one state of the segmentation.
 *
 * The volume counterpart of the outer and inner contours that the image and video sessions
 * publish: what the views draw. The boundaries are a few voxels thick, so this is much smaller
 * than the level set, and a view only goes through the points it draws.
 *
 * The voxels are those of the grid of the segmentation, which may be coarser than the volume
 * shown (a downscaled segmentation): it covers the same box.
 */
struct VolumeContourData
{
    /// Number of voxels of the grid of the segmentation along x, y and z.
    std::array<int, 3> extents{0, 0, 0};

    /// Outer boundary (Lout): the voxels just outside the surface.
    std::vector<fluvel_ip::Offset<3>> outer;

    /// Inner boundary (Lin): the voxels just inside the surface.
    std::vector<fluvel_ip::Offset<3>> inner;

    /// True for a frame of a running contour, which the next one replaces soon; false when the
    /// contour stops (initial contour, pause, step, end of the run). A view can then prepare
    /// what it draws often, such as the points of each slice (see VolumeSliceView::setContour()).
    bool running{false};
};

/**
 * @brief The inside of the contour of a volume, at one state of the segmentation.
 *
 * One byte per voxel of the grid of the segmentation, x first, then y, then z: 1 inside (the
 * inside region and the inner boundary), 0 outside. It is what the 3D view draws and what a mask
 * is written from.
 */
struct VolumeInsideData
{
    /// Number of voxels of the grid of the segmentation along x, y and z.
    std::array<int, 3> extents{0, 0, 0};

    /// 1 inside, 0 outside, for each voxel of the grid.
    std::vector<std::uint8_t> voxels;
};

/// A contour shared with the receivers of the signals, which never modify it.
using VolumeContour = std::shared_ptr<const VolumeContourData>;

/// An inside shared with the receivers of the signals, which never modify it.
using VolumeInside = std::shared_ptr<const VolumeInsideData>;

} // namespace fluvel

Q_DECLARE_METATYPE(fluvel::VolumeContour)
Q_DECLARE_METATYPE(fluvel::VolumeInside)
