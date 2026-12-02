// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_display.hpp"
#include "volume_owner.hpp"
#include "volume_view.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <thread>
#include <vector>

namespace fluvel_ip
{

/**
 * @brief Direction from which a volume is looked at.
 *
 * The volume turns in front of a fixed screen. With both angles at 0 the volume is seen from
 * the front: the columns of the image follow the first display axis and its rows the second one
 * (see VolumeRenderFrame).
 */
struct ProjectionCamera
{
    /// Rotation around the vertical axis, in radians. A positive angle moves the side of the
    /// volume that faces the viewer toward the right of the screen.
    double yaw{0.0};

    /// Rotation around the horizontal axis of the screen, in radians. A positive angle moves
    /// the side of the volume that faces the viewer toward the bottom of the screen.
    double pitch{0.0};
};

/**
 * @brief How the axes of the volume lie on the screen when the angles are 0.
 *
 * The display axes are: right of the screen (X), bottom of the screen (V) and into the screen
 * (D), away from the viewer. For each axis of the volume (x, y, z), the sign tells if its index
 * grows along the display axis (+1) or against it (-1), and which display axis it follows:
 * x follows X, z follows V and y follows D. Pass the signs that give the display wanted (for a
 * medical volume, see AnyVolume::renderProjection()).
 */
struct VolumeRenderFrame
{
    double signX{1.0}; ///< Index x grows toward the right of the screen (+1) or the left (-1).
    double signY{1.0}; ///< Index y grows away from the viewer (+1) or toward it (-1).
    double signZ{1.0}; ///< Index z grows toward the bottom of the screen (+1) or the top (-1).
};

/// Position on an image of renderMaximumProjection(), in pixels (a pixel i covers [i, i + 1]).
struct ScreenPoint
{
    double x{0.0};
    double y{0.0};
};

/**
 * @brief Where a point of the volume appears on the image made by renderMaximumProjection().
 *
 * It uses the same geometry as the rendering, so a mark drawn at this place stays on the voxels
 * when the volume is turned.
 *
 * @param frame Same value as given to the rendering.
 * @param spacing Voxel spacing of the volume.
 * @param width Number of voxels along x.
 * @param height Number of voxels along y.
 * @param depth Number of voxels along z.
 * @param camera Same value as given to the rendering.
 * @param imageWidth Width of the image in pixels.
 * @param imageHeight Height of the image in pixels.
 * @param pixelSize Size of a pixel of the image, in the unit of the spacing.
 * @param fx Position along x, in voxels: the center of voxel i is at i.
 * @param fy Position along y.
 * @param fz Position along z.
 */
inline ScreenPoint projectIndexPoint(const VolumeRenderFrame& frame, const VoxelSpacing& spacing,
                                     int width, int height, int depth,
                                     const ProjectionCamera& camera, int imageWidth,
                                     int imageHeight, double pixelSize, double fx, double fy,
                                     double fz);

/// What a pixel takes from the voxels met along its ray.
enum class RenderMode
{
    /// The largest value (maximum intensity projection).
    Maximum,

    /**
     * The largest value after the values have been faded with the distance to the viewer: a
     * voxel at the back counts less than the same voxel at the front, so the structures near the
     * viewer are not hidden by brighter ones behind. See RenderOptions::depthStrength.
     */
    DepthWeighted,

    /**
     * Local maximum projection: the ray stops on the first structure above a threshold, at the
     * top of that structure, so a bright structure behind does not hide it. When no value
     * reaches the threshold, the largest value of the ray is used. See
     * RenderOptions::threshold.
     */
    Local,

    /**
     * Surface: the ray stops on the first voxel above a threshold, as a z-buffer would, and the
     * pixel gets the brightness of a lit surface, from the slope of the volume there (a light
     * coming from the viewer, a little from the upper left) and a slight fade with the
     * distance. The values of the result are brightnesses from 0 to 1, not values of the volume;
     * NaN where the ray meets nothing above the threshold. See RenderOptions::threshold.
     */
    Surface
};

/// Quality and speed of the rendering.
struct RenderOptions
{
    /**
     * @brief Distance between two samples along a ray, as a multiple of the smallest voxel
     *        spacing.
     *
     * 1 or less looks at every voxel; larger values are faster and may skip thin bright
     * features (good while the volume is being turned).
     */
    double stepScale{1.0};

    /// Reads the volume with a trilinear interpolation instead of the nearest voxel.
    bool interpolate{false};

    /// Number of threads (0 = all the cores of the machine).
    unsigned threads{0};

    /**
     * @brief Flag that stops the rendering early when it becomes true (not used when null).
     *
     * The rendering then returns quickly with a projection that is not complete and must be
     * thrown away. It lets the caller start a new image when the camera moves again.
     */
    const std::atomic<bool>* cancel{nullptr};

    /// What a pixel takes from its ray.
    RenderMode mode{RenderMode::Maximum};

    /**
     * @brief Loss of brightness at the back of the volume for RenderMode::DepthWeighted, from 0
     *        (none: the same as Maximum) to 1 (the back of the volume is black).
     */
    double depthStrength{0.5};

    /// Value toward which the values fade for RenderMode::DepthWeighted (usually the lowest
    /// value of the volume, shown as black).
    double depthFloor{0.0};

    /// Value that a structure must reach to stop the ray, for RenderMode::Local and
    /// RenderMode::Surface.
    double threshold{0.0};

    /**
     * @brief Smallest and largest values taken into account: the voxels outside are ignored, as
     *        if there were nothing there.
     *
     * It leaves out the padding value that a scanner writes outside its field of view, which
     * would otherwise be the maximum of every ray that crosses it. NaN voxels are always ignored.
     */
    double validMin{-std::numeric_limits<double>::infinity()};
    double validMax{std::numeric_limits<double>::infinity()};

    /**
     * @brief Also fills VoxelProjection::depths, for the modes that stop on a surface
     *        (RenderMode::Surface and RenderMode::Local).
     */
    bool recordDepth{false};
};

/**
 * @brief Rotation matrix of the volume in front of the screen, for a camera.
 *
 * The rows and the columns are the display axes: X (right of the screen), V (bottom) and D (away
 * from the viewer). Column k is the direction taken on the screen by the axis k of the volume
 * (as drawn with all the angles at 0): used to draw a compass that follows the volume.
 */
[[nodiscard]]
inline std::array<std::array<double, 3>, 3> cameraMatrix(const ProjectionCamera& camera)
{
    // Rx(pitch) * Ry(-yaw), with the usual right-handed matrices in the (X, V, D) axes.
    const double a = -camera.yaw;
    const double ca = std::cos(a);
    const double sa = std::sin(a);
    const double cp = std::cos(camera.pitch);
    const double sp = std::sin(camera.pitch);

    const std::array<std::array<double, 3>, 3> ry{{{ca, 0.0, sa}, {0.0, 1.0, 0.0}, {-sa, 0.0, ca}}};
    const std::array<std::array<double, 3>, 3> rx{{{1.0, 0.0, 0.0}, {0.0, cp, -sp}, {0.0, sp, cp}}};

    std::array<std::array<double, 3>, 3> m{};

    for (int r = 0; r < 3; ++r)
    {
        for (int c = 0; c < 3; ++c)
        {
            for (int k = 0; k < 3; ++k)
                m[r][c] += rx[r][k] * ry[k][c];
        }
    }

    return m;
}

inline ScreenPoint projectIndexPoint(const VolumeRenderFrame& frame, const VoxelSpacing& spacing,
                                     int width, int height, int depth,
                                     const ProjectionCamera& camera, int imageWidth,
                                     int imageHeight, double pixelSize, double fx, double fy,
                                     double fz)
{
    const double sx = spacing.x > 0.0 ? spacing.x : 1.0;
    const double sy = spacing.y > 0.0 ? spacing.y : 1.0;
    const double sz = spacing.z > 0.0 ? spacing.z : 1.0;

    // The point in the axes of the display (X = x, V = z, D = y), from the middle of the volume.
    const double object[3] = {frame.signX * (fx - 0.5 * width + 0.5) * sx,
                              frame.signZ * (fz - 0.5 * depth + 0.5) * sz,
                              frame.signY * (fy - 0.5 * height + 0.5) * sy};

    const auto m = cameraMatrix(camera);

    const double u = m[0][0] * object[0] + m[0][1] * object[1] + m[0][2] * object[2];
    const double v = m[1][0] * object[0] + m[1][1] * object[1] + m[1][2] * object[2];

    return {u / pixelSize + 0.5 * imageWidth, v / pixelSize + 0.5 * imageHeight};
}

namespace detail
{

/// Local mode: share of the height of a structure (above the threshold) that the values must
/// lose to end it. A small noise on the top does not stop the ray.
constexpr double kLocalFall = 0.1;

struct Vec3
{
    double x{0.0};
    double y{0.0};
    double z{0.0};
};

} // namespace detail

/**
 * @brief Maximum intensity projection of a volume seen from any direction.
 *
 * Every pixel of the image is a ray that crosses the volume; the pixel gets the largest value
 * met along it. The rays are parallel (no perspective). The image is centered on the center of
 * the volume, with square pixels of @p pixelSize (same unit as the voxel spacing). The voxel
 * spacing is taken into account, so a volume with thick slices is not distorted.
 *
 * With both angles at 0 and a pixel size equal to the voxel spacing, the result is the same as
 * maximumProjection() along the y axis (coronal), for an image of x by z voxels, in the
 * orientation given by @p frame.
 *
 * @param volume Non-empty volume.
 * @param frame How the axes of the volume lie on the screen (the orientation).
 * @param camera Direction of the view.
 * @param width Width of the image, in pixels.
 * @param height Height of the image, in pixels.
 * @param pixelSize Side of a pixel, in the unit of the spacing (> 0).
 * @param options Quality and speed.
 *
 * @return The projection; NaN where the ray does not meet the volume (or only NaN voxels).
 *         An empty projection for an empty volume or an empty image.
 */
template <Voxel T>
[[nodiscard]]
VoxelProjection renderMaximumProjection(const VolumeView<T>& volume, const VolumeRenderFrame& frame,
                                        const ProjectionCamera& camera, int width, int height,
                                        double pixelSize, const RenderOptions& options = {})
{
    VoxelProjection out;

    if (volume.isEmpty() || width <= 0 || height <= 0 || !(pixelSize > 0.0))
        return out;

    out.width = width;
    out.height = height;
    out.values.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
                      std::numeric_limits<double>::quiet_NaN());

    const bool recordDepth = options.recordDepth && (options.mode == RenderMode::Surface ||
                                                     options.mode == RenderMode::Local);

    if (recordDepth)
        out.depths.assign(out.values.size(), std::numeric_limits<double>::quiet_NaN());

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    const auto& sp = volume.spacing();
    const double sx = sp.x > 0.0 ? sp.x : 1.0;
    const double sy = sp.y > 0.0 ? sp.y : 1.0;
    const double sz = sp.z > 0.0 ? sp.z : 1.0;

    // Half sizes of the volume, along the display axes (X = x, D = y, V = z).
    const double halfX = 0.5 * w * sx;
    const double halfD = 0.5 * h * sy;
    const double halfV = 0.5 * d * sz;

    const double radius = std::sqrt(halfX * halfX + halfD * halfD + halfV * halfV);

    const auto m = cameraMatrix(camera);

    // Screen axes expressed in the axes of the volume (transpose of m: the matrix is a rotation).
    const detail::Vec3 right{m[0][0], m[0][1], m[0][2]}; // screen X in the object (X, V, D)
    const detail::Vec3 down{m[1][0], m[1][1], m[1][2]};
    const detail::Vec3 depth{m[2][0], m[2][1], m[2][2]};

    const double step = std::max(options.stepScale, 1e-3) * std::min({sx, sy, sz});

    unsigned threads = options.threads != 0 ? options.threads : std::thread::hardware_concurrency();
    threads = std::max(1u, std::min(threads, static_cast<unsigned>(height)));

    // Brightness of the surface met at voxel (ix, iy, iz), at a depth (0 to 1) from the viewer.
    const auto shadeAt = [&](int ix, int iy, int iz, double depth)
    {
        const auto at = [&](int x, int y, int z)
        {
            const double value = static_cast<double>(volume.at(
                std::clamp(x, 0, w - 1), std::clamp(y, 0, h - 1), std::clamp(z, 0, d - 1)));

            // A NaN voxel or a value out of the valid range counts as nothing.
            return (value >= options.validMin && value <= options.validMax) ? value : 0.0;
        };

        // Gradient of the volume (3 x 3 x 3 Sobel, in values per unit of length).
        constexpr int kWeight[3] = {1, 2, 1};

        double gx = 0.0;
        double gy = 0.0;
        double gz = 0.0;

        for (int a = -1; a <= 1; ++a)
        {
            for (int b = -1; b <= 1; ++b)
            {
                const double k = kWeight[a + 1] * kWeight[b + 1] / 16.0;

                gx += k * (at(ix + 1, iy + a, iz + b) - at(ix - 1, iy + a, iz + b));
                gy += k * (at(ix + a, iy + 1, iz + b) - at(ix + a, iy - 1, iz + b));
                gz += k * (at(ix + a, iy + b, iz + 1) - at(ix + a, iy + b, iz - 1));
            }
        }

        // Along the display axes (X = x, V = z, D = y), then on the screen.
        const double go[3] = {frame.signX * gx / (2.0 * sx), frame.signZ * gz / (2.0 * sz),
                              frame.signY * gy / (2.0 * sy)};

        double gs[3];

        for (int k = 0; k < 3; ++k)
            gs[k] = m[k][0] * go[0] + m[k][1] * go[1] + m[k][2] * go[2];

        const double length = std::sqrt(gs[0] * gs[0] + gs[1] * gs[1] + gs[2] * gs[2]);

        // The values grow inside the object: the outward normal is the opposite of the gradient.
        // Without a gradient the surface faces the viewer.
        double nx = 0.0;
        double ny = 0.0;
        double nz = -1.0;

        if (length > 1e-12)
        {
            nx = -gs[0] / length;
            ny = -gs[1] / length;
            nz = -gs[2] / length;
        }

        // Light toward the viewer (-D), a little from the upper left.
        constexpr double kLx = -0.3;
        constexpr double kLy = -0.3;
        constexpr double kLz = -1.0;
        const double lightLength = std::sqrt(kLx * kLx + kLy * kLy + kLz * kLz);

        const double diffuse = std::max(0.0, (nx * kLx + ny * kLy + nz * kLz) / lightLength);

        constexpr double kAmbient = 0.18;
        constexpr double kDepthFade = 0.35;

        return std::clamp((kAmbient + (1.0 - kAmbient) * diffuse) * (1.0 - kDepthFade * depth), 0.0,
                          1.0);
    };

    const auto renderRows = [&](int firstRow, int endRow)
    {
        for (int j = firstRow; j < endRow; ++j)
        {
            if (options.cancel != nullptr && options.cancel->load(std::memory_order_relaxed))
                return;

            const double v = (j + 0.5 - 0.5 * height) * pixelSize;
            double* dst = out.values.data() + static_cast<std::size_t>(j) * width;
            double* depthDst =
                recordDepth ? out.depths.data() + static_cast<std::size_t>(j) * width : nullptr;

            for (int i = 0; i < width; ++i)
            {
                const double u = (i + 0.5 - 0.5 * width) * pixelSize;

                // Ray in the object axes (X, V, D): start at the screen plane, direction depth.
                const detail::Vec3 o{right.x * u + down.x * v - depth.x * radius,
                                     right.y * u + down.y * v - depth.y * radius,
                                     right.z * u + down.z * v - depth.z * radius};
                const detail::Vec3 dir = depth;

                // Part of the ray inside the box of the volume (slab method).
                double t0 = 0.0;
                double t1 = 2.0 * radius;

                const double os[3] = {o.x, o.y, o.z};
                const double ds[3] = {dir.x, dir.y, dir.z};
                const double hs[3] = {halfX, halfV, halfD};

                bool hit = true;

                for (int k = 0; k < 3 && hit; ++k)
                {
                    if (std::abs(ds[k]) < 1e-12)
                    {
                        hit = std::abs(os[k]) <= hs[k];
                        continue;
                    }

                    double ta = (-hs[k] - os[k]) / ds[k];
                    double tb = (hs[k] - os[k]) / ds[k];

                    if (ta > tb)
                        std::swap(ta, tb);

                    t0 = std::max(t0, ta);
                    t1 = std::min(t1, tb);
                    hit = t0 <= t1;
                }

                if (!hit)
                    continue;

                // Continuous voxel coordinates along the ray: index = sign * offset / spacing
                // + size / 2 - 1 / 2 (the center of voxel 0 is at -(size - 1) / 2 spacings).
                const double fx0 = frame.signX * (o.x + dir.x * t0) / sx + 0.5 * w - 0.5;
                const double fz0 = frame.signZ * (o.y + dir.y * t0) / sz + 0.5 * d - 0.5;
                const double fy0 = frame.signY * (o.z + dir.z * t0) / sy + 0.5 * h - 0.5;

                const double dfx = frame.signX * dir.x * step / sx;
                const double dfz = frame.signZ * dir.y * step / sz;
                const double dfy = frame.signY * dir.z * step / sy;

                const int count = static_cast<int>((t1 - t0) / step) + 1;

                double best = std::numeric_limits<double>::quiet_NaN();

                // Distance from the screen plane to the surface, when there is one.
                double surfaceDepth = std::numeric_limits<double>::quiet_NaN();

                // Local mode: the top of the first structure above the threshold.
                double peak = std::numeric_limits<double>::quiet_NaN();
                bool onStructure = false;

                double fx = fx0;
                double fy = fy0;
                double fz = fz0;

                for (int n = 0; n < count; ++n, fx += dfx, fy += dfy, fz += dfz)
                {
                    double value;

                    if (!options.interpolate)
                    {
                        const int ix = std::clamp(static_cast<int>(std::floor(fx + 0.5)), 0, w - 1);
                        const int iy = std::clamp(static_cast<int>(std::floor(fy + 0.5)), 0, h - 1);
                        const int iz = std::clamp(static_cast<int>(std::floor(fz + 0.5)), 0, d - 1);

                        value = static_cast<double>(volume.at(ix, iy, iz));
                    }
                    else
                    {
                        const double cx = std::clamp(fx, 0.0, w - 1.0);
                        const double cy = std::clamp(fy, 0.0, h - 1.0);
                        const double cz = std::clamp(fz, 0.0, d - 1.0);

                        const int x0 = std::min(static_cast<int>(cx), w - 2 < 0 ? 0 : w - 2);
                        const int y0 = std::min(static_cast<int>(cy), h - 2 < 0 ? 0 : h - 2);
                        const int z0 = std::min(static_cast<int>(cz), d - 2 < 0 ? 0 : d - 2);
                        const int x1 = std::min(x0 + 1, w - 1);
                        const int y1 = std::min(y0 + 1, h - 1);
                        const int z1 = std::min(z0 + 1, d - 1);

                        const double ax = cx - x0;
                        const double ay = cy - y0;
                        const double az = cz - z0;

                        const auto at = [&](int x, int y, int z)
                        {
                            return static_cast<double>(volume.at(x, y, z));
                        };

                        const double c00 = at(x0, y0, z0) * (1 - ax) + at(x1, y0, z0) * ax;
                        const double c10 = at(x0, y1, z0) * (1 - ax) + at(x1, y1, z0) * ax;
                        const double c01 = at(x0, y0, z1) * (1 - ax) + at(x1, y0, z1) * ax;
                        const double c11 = at(x0, y1, z1) * (1 - ax) + at(x1, y1, z1) * ax;

                        value = (c00 * (1 - ay) + c10 * ay) * (1 - az) +
                                (c01 * (1 - ay) + c11 * ay) * az;
                    }

                    // NaN voxels and values outside the valid range are ignored; the first
                    // usable value starts the maximum.
                    if (!(value >= options.validMin && value <= options.validMax))
                        continue;

                    switch (options.mode)
                    {
                        case RenderMode::Maximum:
                            if (!(best >= value))
                                best = value;
                            break;

                        case RenderMode::DepthWeighted:
                        {
                            // The depth is the distance from the screen plane, in [0, 1].
                            const double depth = (t0 + n * step) / (2.0 * radius);
                            const double weight = 1.0 - options.depthStrength * depth;
                            const double faded =
                                options.depthFloor + (value - options.depthFloor) * weight;

                            if (!(best >= faded))
                                best = faded;
                            break;
                        }

                        case RenderMode::Surface:
                            if (value >= options.threshold)
                            {
                                const double depth = (t0 + n * step) / (2.0 * radius);

                                best = shadeAt(
                                    std::clamp(static_cast<int>(std::floor(fx + 0.5)), 0, w - 1),
                                    std::clamp(static_cast<int>(std::floor(fy + 0.5)), 0, h - 1),
                                    std::clamp(static_cast<int>(std::floor(fz + 0.5)), 0, d - 1),
                                    depth);

                                surfaceDepth = t0 + n * step;

                                n = count; // the first surface hides the rest
                            }
                            break;

                        case RenderMode::Local:
                            if (!(best >= value))
                                best = value; // fallback: the largest value of the ray

                            if (!onStructure)
                            {
                                if (value >= options.threshold)
                                {
                                    onStructure = true;
                                    peak = value;
                                    surfaceDepth = t0 + n * step;
                                }
                            }
                            else if (value > peak)
                            {
                                peak = value;
                            }
                            else if (value < peak - detail::kLocalFall * (peak - options.threshold))
                            {
                                // The values went down: the top of the structure is behind us.
                                n = count;
                            }
                            break;
                    }
                }

                if (options.mode == RenderMode::Local && onStructure)
                    best = peak;

                dst[i] = best;

                if (depthDst != nullptr)
                    depthDst[i] = surfaceDepth;
            }
        }
    };

    if (threads == 1)
    {
        renderRows(0, height);
        return out;
    }

    std::vector<std::thread> pool;
    pool.reserve(threads);

    // Interleaved bands of rows: the cost of a row changes with the direction, so a few rows
    // for each thread in turn balance the work better than one block per thread.
    constexpr int kBand = 4;
    const int bands = (height + kBand - 1) / kBand;

    for (unsigned t = 0; t < threads; ++t)
    {
        pool.emplace_back(
            [&, t]
            {
                for (int band = static_cast<int>(t); band < bands;
                     band += static_cast<int>(threads))
                    renderRows(band * kBand, std::min(height, (band + 1) * kBand));
            });
    }

    for (auto& thread : pool)
        thread.join();

    return out;
}

/**
 * @brief Draws three planes of the volume over an image of renderMaximumProjection().
 *
 * Each plane is a rectangle with the size of the volume, filled lightly and framed. The planes
 * are drawn with the same rays as the rendering, so they sit on the voxels when the volume is
 * turned. Where the rendering met a surface (see VoxelProjection::depths), a part of a plane
 * that lies behind it is hidden.
 *
 * @param frame Same value as given to the rendering.
 * @param spacing Voxel spacing of the volume.
 * @param w Number of voxels along x.
 * @param h Number of voxels along y.
 * @param d Number of voxels along z.
 * @param camera Same value as given to the rendering.
 * @param width Width of the overlay in pixels.
 * @param height Height of the overlay in pixels.
 * @param pixelSize Size of a pixel of the overlay, in the unit of the spacing.
 * @param at Position of the planes along x, y and z, in voxels (the center of voxel i is at i).
 * @param colors Red, green and blue of the planes perpendicular to x, y and z.
 * @param surface Result of the rendering with its depths, or null to draw the planes over
 *                everything. It may have another size than the overlay.
 * @param borderPixels Width of the frame of the planes, in pixels.
 *
 * @return width * height pixels of 4 bytes (red, green, blue, alpha), with the colors
 *         multiplied by the alpha, row by row.
 */
inline std::vector<std::uint8_t>
renderPlaneOverlay(const VolumeRenderFrame& frame, const VoxelSpacing& spacing, int w, int h, int d,
                   const ProjectionCamera& camera, int width, int height, double pixelSize,
                   const std::array<double, 3>& at,
                   const std::array<std::array<std::uint8_t, 3>, 3>& colors,
                   const VoxelProjection* surface, double borderPixels = 1.5)
{
    std::vector<std::uint8_t> out;

    if (w <= 0 || h <= 0 || d <= 0 || width <= 0 || height <= 0 || !(pixelSize > 0.0))
        return out;

    out.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);

    const double sx = spacing.x > 0.0 ? spacing.x : 1.0;
    const double sy = spacing.y > 0.0 ? spacing.y : 1.0;
    const double sz = spacing.z > 0.0 ? spacing.z : 1.0;

    // Half sizes along the display axes (X = x, V = z, D = y), as in renderMaximumProjection().
    const double hs[3] = {0.5 * w * sx, 0.5 * d * sz, 0.5 * h * sy};
    const double radius = std::sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]);

    const auto m = cameraMatrix(camera);

    // The display axis of each index axis (x, y, z), its sign and the position of its plane.
    constexpr int kDisplayAxis[3] = {0, 2, 1};
    const double sign[3] = {frame.signX, frame.signY, frame.signZ};
    const double size[3] = {static_cast<double>(w), static_cast<double>(h), static_cast<double>(d)};
    const double spacings[3] = {sx, sy, sz};

    double planeAt[3];
    for (int k = 0; k < 3; ++k)
        planeAt[k] = sign[k] * (at[k] - 0.5 * size[k] + 0.5) * spacings[k];

    const bool hasSurface = surface != nullptr && surface->width > 0 && surface->height > 0 &&
                            surface->depths.size() == surface->values.size();

    constexpr double kFillAlpha = 0.16;
    constexpr double kBorderAlpha = 0.9;

    for (int j = 0; j < height; ++j)
    {
        const double v = (j + 0.5 - 0.5 * height) * pixelSize;

        for (int i = 0; i < width; ++i)
        {
            const double u = (i + 0.5 - 0.5 * width) * pixelSize;

            // The ray of the pixel, in the display axes (X, V, D).
            const double o[3] = {m[0][0] * u + m[1][0] * v - m[2][0] * radius,
                                 m[0][1] * u + m[1][1] * v - m[2][1] * radius,
                                 m[0][2] * u + m[1][2] * v - m[2][2] * radius};
            const double dir[3] = {m[2][0], m[2][1], m[2][2]};

            double surfaceDepth = std::numeric_limits<double>::quiet_NaN();

            if (hasSurface)
            {
                const int si = std::min(i * surface->width / width, surface->width - 1);
                const int sj = std::min(j * surface->height / height, surface->height - 1);

                surfaceDepth = surface->depths[static_cast<std::size_t>(sj) * surface->width + si];
            }

            struct Hit
            {
                double t;
                int plane;
                bool border;
            };

            Hit hits[3];
            int count = 0;

            for (int k = 0; k < 3; ++k)
            {
                const int a = kDisplayAxis[k];

                if (std::abs(dir[a]) < 1e-9)
                    continue;

                const double t = (planeAt[k] - o[a]) / dir[a];

                if (t < 0.0 || t > 2.0 * radius)
                    continue;

                // Inside the rectangle: the two other display axes stay within the volume.
                double edge = std::numeric_limits<double>::infinity();
                bool inside = true;

                for (int b = 0; b < 3 && inside; ++b)
                {
                    if (b == a)
                        continue;

                    const double margin = hs[b] - std::abs(o[b] + dir[b] * t);

                    inside = margin >= 0.0;
                    edge = std::min(edge, margin);
                }

                if (!inside)
                    continue;

                // Behind the surface that the rendering met: hidden.
                if (hasSurface && !std::isnan(surfaceDepth) && t > surfaceDepth + pixelSize)
                    continue;

                hits[count++] = {t, k, edge < borderPixels * pixelSize};
            }

            if (count == 0)
                continue;

            // From the farthest to the nearest, each one over the previous.
            std::sort(hits, hits + count,
                      [](const Hit& l, const Hit& r)
                      {
                          return l.t > r.t;
                      });

            double rgba[4] = {0.0, 0.0, 0.0, 0.0};

            for (int n = 0; n < count; ++n)
            {
                const double alpha = hits[n].border ? kBorderAlpha : kFillAlpha;
                const auto& color = colors[static_cast<std::size_t>(hits[n].plane)];

                for (int c = 0; c < 3; ++c)
                    rgba[c] = color[static_cast<std::size_t>(c)] * alpha + rgba[c] * (1.0 - alpha);

                rgba[3] = 255.0 * alpha + rgba[3] * (1.0 - alpha);
            }

            std::uint8_t* px =
                out.data() +
                (static_cast<std::size_t>(j) * width + static_cast<std::size_t>(i)) * 4;

            for (int c = 0; c < 4; ++c)
                px[c] = static_cast<std::uint8_t>(std::clamp(rgba[c] + 0.5, 0.0, 255.0));
        }
    }

    return out;
}

/// Distance, in voxels, under which two voxels met by the same ray belong to the same layer of a
/// surface drawn by renderVoxelSurface() (a boundary is two voxels thick).
inline constexpr double kVoxelLayerGap{3.0};

/// Share of its opacity that a shell keeps where it lies behind the surface of the rendering
/// (see renderVoxelSurface()).
inline constexpr double kVoxelHiddenShare{0.55};

/// Opacity of the shell drawn by renderVoxelSurface() unless another one is asked.
inline constexpr double kVoxelSurfaceAlpha{0.65};

/// Index of a voxel of a volume.
struct VoxelIndex
{
    int x{0};
    int y{0};
    int z{0};
};

/**
 * @brief Draws one layer of a surface made of voxels (such as the boundary of a segmentation) as
 *        a lit, translucent shell over an image of renderMaximumProjection().
 *
 * The voxels have their own depth buffer, so the shell is drawn whatever the rendering shows:
 * a segmentation lies inside the body, and a surface rendering would hide it. A ray may cross
 * several layers of the surface (the skin, the skull, the brain...): the voxels met along it are
 * grouped by depth into layers, and the layer asked for is the one drawn. In each pixel the
 * nearest voxel of the layer wins, then the brightness comes from the slope of the depth (a light
 * coming from the viewer, a little from the upper left), as in RenderMode::Surface. The rim of
 * the shell is a little more opaque, so that its outline stays visible over a bright image.
 *
 * @param frame Same value as given to the rendering.
 * @param spacing Voxel spacing of the volume.
 * @param w Number of voxels along x.
 * @param h Number of voxels along y.
 * @param d Number of voxels along z.
 * @param camera Same value as given to the rendering.
 * @param width Width of the overlay in pixels.
 * @param height Height of the overlay in pixels.
 * @param pixelSize Size of a pixel of the overlay, in the unit of the spacing.
 * @param voxels The voxels of the surface.
 * @param color Red, green and blue of the shell where it is lit the most.
 * @param layer The layer to draw: 0 is the one nearest to the viewer, 1 the next one behind it,
 *              and so on; -1 is the farthest one, -2 the one before it, and so on. A pixel
 *              crossed by fewer layers is left empty.
 * @param alpha Opacity of the shell, from 0 to 1.
 * @param stride Only one voxel out of @p stride is drawn (1 = all), to bound the time of a
 *               very large surface.
 * @param surface Result of the rendering with its depths (see VoxelProjection::depths), or null
 *                to draw the shell over everything. Where the shell lies behind the surface that
 *                the rendering met, it keeps only kVoxelHiddenShare of its opacity, as seen
 *                through a glass: it stays visible but the viewer can tell what is in front. The
 *                surface may have another size than the overlay.
 * @param voxelScale Size of a drawn voxel, in voxels of the volume (1 = one voxel). A surface
 *                   computed on a downscaled volume has voxels that cover several voxels of
 *                   the volume: the voxel indices are then those of the volume (the center of
 *                   the block), and this is the size of the block.
 *
 * @return width * height pixels of 4 bytes (red, green, blue, alpha), with the colors
 *         multiplied by the alpha, row by row; empty when an argument is not valid.
 */
inline std::vector<std::uint8_t>
renderVoxelSurface(const VolumeRenderFrame& frame, const VoxelSpacing& spacing, int w, int h, int d,
                   const ProjectionCamera& camera, int width, int height, double pixelSize,
                   const std::vector<VoxelIndex>& voxels, const std::array<std::uint8_t, 3>& color,
                   int layer = 0, double alpha = kVoxelSurfaceAlpha, std::size_t stride = 1,
                   const VoxelProjection* surface = nullptr, double voxelScale = 1.0)
{
    if (w <= 0 || h <= 0 || d <= 0 || width <= 0 || height <= 0 || !(pixelSize > 0.0) ||
        stride == 0 || !(voxelScale > 0.0))
        return {};

    const double sx = spacing.x > 0.0 ? spacing.x : 1.0;
    const double sy = spacing.y > 0.0 ? spacing.y : 1.0;
    const double sz = spacing.z > 0.0 ? spacing.z : 1.0;

    const double hs[3] = {0.5 * w * sx, 0.5 * d * sz, 0.5 * h * sy};
    const double radius = std::sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]);

    const auto m = cameraMatrix(camera);

    // Side of the square drawn for a voxel: wide enough to leave no hole between neighbors.
    const double footprint = voxelScale * std::min({sx, sy, sz}) / pixelSize;
    const int splat = std::max(2, static_cast<int>(std::ceil(footprint)) + 1);

    // Two voxels of the same pixel closer than this belong to the same layer.
    const double gap = kVoxelLayerGap * std::max({sx, sy, sz});

    // The depth is counted from the viewer (layers 0, 1...) or from the back (layers -1, -2...).
    const double direction = layer >= 0 ? 1.0 : -1.0;
    const int passes = (layer >= 0 ? layer : -layer - 1) + 1;

    struct Splat
    {
        int column;
        int row;
        double depth; ///< From the viewer, or from the back when direction is -1.
    };

    std::vector<Splat> splats;
    splats.reserve(voxels.size() / stride + 1);

    for (std::size_t n = 0; n < voxels.size(); n += stride)
    {
        const auto& voxel = voxels[n];

        // The voxel in the axes of the display (X = x, V = z, D = y), from the middle.
        const double object[3] = {frame.signX * (voxel.x - 0.5 * w + 0.5) * sx,
                                  frame.signZ * (voxel.z - 0.5 * d + 0.5) * sz,
                                  frame.signY * (voxel.y - 0.5 * h + 0.5) * sy};

        const double u = m[0][0] * object[0] + m[0][1] * object[1] + m[0][2] * object[2];
        const double v = m[1][0] * object[0] + m[1][1] * object[1] + m[1][2] * object[2];
        const double t = m[2][0] * object[0] + m[2][1] * object[1] + m[2][2] * object[2] + radius;

        splats.push_back(
            {static_cast<int>(std::floor(u / pixelSize + 0.5 * width)) - splat / 2 + 1,
             static_cast<int>(std::floor(v / pixelSize + 0.5 * height)) - splat / 2 + 1,
             direction * t});
    }

    constexpr double kFar = std::numeric_limits<double>::infinity();

    const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    // Depth peeling: each pass keeps, in each pixel, the nearest voxel that lies behind the layer
    // of the previous pass.
    std::vector<double> previous(count, -kFar);
    std::vector<double> depthBuffer(count, kFar);

    for (int pass = 0; pass < passes; ++pass)
    {
        std::fill(depthBuffer.begin(), depthBuffer.end(), kFar);

        for (const auto& s : splats)
        {
            for (int j = std::max(s.row, 0); j < std::min(s.row + splat, height); ++j)
            {
                for (int i = std::max(s.column, 0); i < std::min(s.column + splat, width); ++i)
                {
                    const auto k = static_cast<std::size_t>(j) * width + i;

                    if (s.depth > previous[k] + gap && s.depth < depthBuffer[k])
                        depthBuffer[k] = s.depth;
                }
            }
        }

        if (pass + 1 < passes)
            previous = depthBuffer;
    }

    std::vector<std::uint8_t> out(count * 4, 0);

    const bool hasSurface = surface != nullptr && surface->width > 0 && surface->height > 0 &&
                            surface->depths.size() == surface->values.size();

    // The depth of the viewer's point of view, whatever the direction of the layers.
    const auto depthAt = [&](int i, int j, double fallback)
    {
        const double z = depthBuffer[static_cast<std::size_t>(j) * width + i];
        return std::isinf(z) ? fallback : direction * z;
    };

    for (int j = 1; j < height - 1; ++j)
    {
        for (int i = 1; i < width - 1; ++i)
        {
            if (std::isinf(depthBuffer[static_cast<std::size_t>(j) * width + i]))
                continue;

            const double z = depthAt(i, j, 0.0);

            // Normal from the slope of the depth (the depth grows away from the viewer).
            const double gx = (depthAt(i + 1, j, z) - depthAt(i - 1, j, z)) / (2.0 * pixelSize);
            const double gy = (depthAt(i, j + 1, z) - depthAt(i, j - 1, z)) / (2.0 * pixelSize);
            const double norm = std::sqrt(gx * gx + gy * gy + 1.0);
            const double nx = gx / norm;
            const double ny = gy / norm;
            const double nz = -1.0 / norm;

            const double light = std::clamp(-0.8 * nz - 0.3 * nx - 0.3 * ny, 0.0, 1.0);
            const double shade = 0.25 + 0.75 * light;

            bool rim = false;

            for (int dj = -1; dj <= 1 && !rim; ++dj)
                for (int di = -1; di <= 1 && !rim; ++di)
                    rim =
                        std::isinf(depthBuffer[static_cast<std::size_t>(j + dj) * width + i + di]);

            constexpr double kRimBoost = 0.3;
            double a = std::min(1.0, rim ? alpha + kRimBoost : alpha);

            // Behind the surface that the rendering met: seen through a glass.
            if (hasSurface)
            {
                const int si = std::min(i * surface->width / width, surface->width - 1);
                const int sj = std::min(j * surface->height / height, surface->height - 1);
                const double surfaceDepth =
                    surface->depths[static_cast<std::size_t>(sj) * surface->width + si];

                if (!std::isnan(surfaceDepth) && z > surfaceDepth + pixelSize)
                    a *= kVoxelHiddenShare;
            }

            std::uint8_t* px = out.data() + (static_cast<std::size_t>(j) * width + i) * 4;

            for (int c = 0; c < 3; ++c)
                px[c] = static_cast<std::uint8_t>(
                    std::clamp(color[static_cast<std::size_t>(c)] * shade * a + 0.5, 0.0, 255.0));

            px[3] = static_cast<std::uint8_t>(std::clamp(255.0 * a + 0.5, 0.0, 255.0));
        }
    }

    return out;
}

/**
 * @brief Volume with half the voxels along each axis, each one being the maximum of a block of
 *        2 x 2 x 2 voxels (NaN voxels are ignored).
 *
 * The spacing is doubled. Keeping the maximum, not the mean, keeps the bright details of a
 * maximum intensity projection: it is a fast preview of the full volume (one eighth of the
 * memory).
 *
 * @param volume Non-empty volume.
 * @param cancel Stops the work early when it becomes true (not used when null); the result is
 *               then incomplete and must be thrown away.
 * @param validMin Voxels below this value are left out of the maximum of their block (a padding
 *                 value would otherwise win everywhere near it), unless the whole block is out.
 * @param validMax Voxels above this value are left out in the same way.
 *
 * @return An empty volume for an empty volume.
 */
template <Voxel T>
[[nodiscard]]
VolumeOwner<T> reduceByMaximum(const VolumeView<T>& volume,
                               const std::atomic<bool>* cancel = nullptr,
                               double validMin = -std::numeric_limits<double>::infinity(),
                               double validMax = std::numeric_limits<double>::infinity())
{
    if (volume.isEmpty())
        return {};

    const int w = volume.width();
    const int h = volume.height();
    const int d = volume.depth();

    const int ow = (w + 1) / 2;
    const int oh = (h + 1) / 2;
    const int od = (d + 1) / 2;

    const auto& sp = volume.spacing();

    VolumeOwner<T> out(ow, oh, od, T{}, VoxelSpacing{sp.x * 2.0, sp.y * 2.0, sp.z * 2.0});

    for (int oz = 0; oz < od; ++oz)
    {
        if (cancel != nullptr && cancel->load(std::memory_order_relaxed))
            return out;

        for (int oy = 0; oy < oh; ++oy)
        {
            for (int ox = 0; ox < ow; ++ox)
            {
                T best{};
                bool found = false;

                // A block with no valid voxel gets the largest value anyway.
                T fallback{};
                bool anyValue = false;

                for (int z = 2 * oz; z < std::min(d, 2 * oz + 2); ++z)
                {
                    for (int y = 2 * oy; y < std::min(h, 2 * oy + 2); ++y)
                    {
                        for (int x = 2 * ox; x < std::min(w, 2 * ox + 2); ++x)
                        {
                            const T value = volume.at(x, y, z);

                            if constexpr (std::is_floating_point_v<T>)
                            {
                                if (value != value)
                                    continue;
                            }

                            if (!anyValue || value > fallback)
                            {
                                fallback = value;
                                anyValue = true;
                            }

                            const double asDouble = static_cast<double>(value);

                            if (asDouble < validMin || asDouble > validMax)
                                continue;

                            if (!found || value > best)
                            {
                                best = value;
                                found = true;
                            }
                        }
                    }
                }

                if (!found)
                {
                    best = fallback;
                    found = anyValue;
                }

                // A block of NaN stays NaN.
                if constexpr (std::is_floating_point_v<T>)
                    out.at(ox, oy, oz) = found ? best : std::numeric_limits<T>::quiet_NaN();
                else
                    out.at(ox, oy, oz) = best;
            }
        }
    }

    return out;
}

} // namespace fluvel_ip
