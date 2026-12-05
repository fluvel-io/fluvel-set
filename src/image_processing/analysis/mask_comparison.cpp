// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace fluvel_ip
{

namespace
{

constexpr float kFar = 1e20f;

/// Squared distance transform of one line (Felzenszwalb and Huttenlocher): replaces f by
/// min over q of f(q) + (step * (p - q))^2. @p v and @p z are work buffers.
void transformLine(float* f, int n, float step, std::vector<int>& v, std::vector<float>& z,
                   std::vector<float>& out)
{
    const float step2 = step * step;

    int k = 0;
    v[0] = 0;
    z[0] = -std::numeric_limits<float>::infinity();
    z[1] = std::numeric_limits<float>::infinity();

    for (int q = 1; q < n; ++q)
    {
        float s;
        while (true)
        {
            const int p = v[k];
            s = ((f[q] + step2 * q * q) - (f[p] + step2 * p * p)) / (2.f * step2 * (q - p));
            if (s <= z[k] && k > 0)
                --k;
            else
                break;
        }

        if (s <= z[k])
        {
            // k == 0 and the new parabola is below the first everywhere.
            v[0] = q;
            z[0] = -std::numeric_limits<float>::infinity();
            z[1] = std::numeric_limits<float>::infinity();
            continue;
        }

        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = std::numeric_limits<float>::infinity();
    }

    k = 0;
    for (int q = 0; q < n; ++q)
    {
        while (z[k + 1] < static_cast<float>(q))
            ++k;
        const float d = static_cast<float>(q - v[k]);
        out[q] = step2 * d * d + f[v[k]];
    }

    std::copy(out.begin(), out.begin() + n, f);
}

/// Squared distance, in the unit of the spacing, from each voxel to the nearest voxel where
/// @p grid is 0 (the other voxels must hold kFar). Returns false when cancelled.
bool distanceTransform(std::vector<float>& grid, int w, int h, int d, const VoxelSpacing& spacing,
                       const MaskComparisonProgress& goOn)
{
    const int longest = std::max({w, h, d});
    std::vector<int> v(static_cast<std::size_t>(longest));
    std::vector<float> z(static_cast<std::size_t>(longest) + 1);
    std::vector<float> out(static_cast<std::size_t>(longest));
    std::vector<float> line(static_cast<std::size_t>(longest));

    const std::size_t sliceSize = static_cast<std::size_t>(w) * h;

    // Along x.
    for (int k = 0; k < d; ++k)
    {
        if (goOn && !goOn())
            return false;

        for (int j = 0; j < h; ++j)
            transformLine(&grid[k * sliceSize + static_cast<std::size_t>(j) * w], w,
                          static_cast<float>(spacing.x), v, z, out);
    }

    // Along y.
    for (int k = 0; k < d; ++k)
    {
        if (goOn && !goOn())
            return false;

        for (int i = 0; i < w; ++i)
        {
            for (int j = 0; j < h; ++j)
                line[j] = grid[k * sliceSize + static_cast<std::size_t>(j) * w + i];

            transformLine(line.data(), h, static_cast<float>(spacing.y), v, z, out);

            for (int j = 0; j < h; ++j)
                grid[k * sliceSize + static_cast<std::size_t>(j) * w + i] = line[j];
        }
    }

    // Along z.
    for (int j = 0; j < h; ++j)
    {
        if (goOn && !goOn())
            return false;

        for (int i = 0; i < w; ++i)
        {
            const std::size_t base = static_cast<std::size_t>(j) * w + i;

            for (int k = 0; k < d; ++k)
                line[k] = grid[k * sliceSize + base];

            transformLine(line.data(), d, static_cast<float>(spacing.z), v, z, out);

            for (int k = 0; k < d; ++k)
                grid[k * sliceSize + base] = line[k];
        }
    }

    return true;
}

/// Tells whether a voxel inside the mask is on its surface. A mask of depth 1 is an image: its
/// surface is its contour, so the neighbors along z do not count.
bool isSurface(const std::uint8_t* m, int w, int h, int d, int i, int j, int k)
{
    const std::size_t sliceSize = static_cast<std::size_t>(w) * h;
    const std::size_t index = k * sliceSize + static_cast<std::size_t>(j) * w + i;

    const bool inPlane = i == 0 || j == 0 || i == w - 1 || j == h - 1 || m[index - 1] == 0 ||
                         m[index + 1] == 0 || m[index - w] == 0 || m[index + w] == 0;

    if (inPlane || d == 1)
        return inPlane;

    return k == 0 || k == d - 1 || m[index - sliceSize] == 0 || m[index + sliceSize] == 0;
}

/// Squared distances, from the surface voxels of @p from, to the surface of @p to.
bool surfaceDistances(const std::uint8_t* from, const std::uint8_t* to, int w, int h, int d,
                      const VoxelSpacing& spacing, std::vector<float>& grid,
                      std::vector<float>& distances, const MaskComparisonProgress& goOn)
{
    const std::size_t sliceSize = static_cast<std::size_t>(w) * h;

    for (int k = 0; k < d; ++k)
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
            {
                const std::size_t index = k * sliceSize + static_cast<std::size_t>(j) * w + i;
                grid[index] = (to[index] != 0 && isSurface(to, w, h, d, i, j, k)) ? 0.f : kFar;
            }

    if (!distanceTransform(grid, w, h, d, spacing, goOn))
        return false;

    distances.clear();

    for (int k = 0; k < d; ++k)
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
            {
                const std::size_t index = k * sliceSize + static_cast<std::size_t>(j) * w + i;
                if (from[index] != 0 && isSurface(from, w, h, d, i, j, k))
                    distances.push_back(grid[index]);
            }

    return true;
}

/// Quantile of the (squared) distances, as a distance. Reorders @p squared.
double quantileOf(std::vector<float>& squared, double quantile)
{
    const std::size_t rank = static_cast<std::size_t>(
        std::ceil(quantile * static_cast<double>(squared.size()))); // 1-based rank
    const std::size_t index = rank == 0 ? 0 : std::min(rank - 1, squared.size() - 1);

    std::nth_element(squared.begin(), squared.begin() + static_cast<std::ptrdiff_t>(index),
                     squared.end());

    return std::sqrt(static_cast<double>(squared[index]));
}

} // namespace

MaskComparisonResult compareMasks(const std::uint8_t* a, const std::uint8_t* b, int width,
                                  int height, int depth, const VoxelSpacing& spacing,
                                  double quantile, const MaskComparisonProgress& goOn)
{
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

    MaskComparisonResult result;
    MaskComparison& m = result.measures;

    const std::size_t total = static_cast<std::size_t>(width) * height * depth;

    for (std::size_t i = 0; i < total; ++i)
    {
        const bool inA = a[i] != 0;
        const bool inB = b[i] != 0;

        m.voxelsA += inA;
        m.voxelsB += inB;
        m.intersection += inA && inB;
    }

    const double voxelVolume = spacing.x * spacing.y * spacing.z;
    m.volumeA = static_cast<double>(m.voxelsA) * voxelVolume;
    m.volumeB = static_cast<double>(m.voxelsB) * voxelVolume;

    const std::size_t unionSize = m.voxelsA + m.voxelsB - m.intersection;

    m.dice = (m.voxelsA + m.voxelsB) == 0
                 ? kNaN
                 : 2.0 * static_cast<double>(m.intersection) /
                       static_cast<double>(m.voxelsA + m.voxelsB);
    m.jaccard = unionSize == 0 ? kNaN
                               : static_cast<double>(m.intersection) / static_cast<double>(unionSize);

    m.hausdorff = m.hausdorffQuantile = m.meanSurfaceDistance = kNaN;

    if (m.voxelsA == 0 || m.voxelsB == 0)
        return result;

    std::vector<float> grid(total);
    std::vector<float> distancesAB;
    std::vector<float> distancesBA;

    if (!surfaceDistances(a, b, width, height, depth, spacing, grid, distancesAB, goOn) ||
        !surfaceDistances(b, a, width, height, depth, spacing, grid, distancesBA, goOn))
    {
        result.completed = false;
        return result;
    }

    double sum = 0.0;
    float largest = 0.f;

    for (const auto* set : {&distancesAB, &distancesBA})
        for (const float squared : *set)
        {
            sum += std::sqrt(static_cast<double>(squared));
            largest = std::max(largest, squared);
        }

    m.hausdorff = std::sqrt(static_cast<double>(largest));
    m.meanSurfaceDistance = sum / static_cast<double>(distancesAB.size() + distancesBA.size());
    m.hausdorffQuantile =
        std::max(quantileOf(distancesAB, quantile), quantileOf(distancesBA, quantile));

    return result;
}

} // namespace fluvel_ip
