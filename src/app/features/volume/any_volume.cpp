// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "any_volume.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>

namespace fluvel
{

namespace
{

/// Fraction of the voxels left out at each end of the default window.
constexpr double kDefaultWindowFraction = 0.01;

/// An 8-bit volume whose values do not go above this is a mask or a map of labels, not an image.
constexpr double kMaxLabelValue = 15.0;

/// Share of the voxels of a padding value, and distance to the other values (fraction of the
/// range).
constexpr double kPaddingMinShare = 0.01;
constexpr double kPaddingMinGap = 0.05;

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

} // namespace

int bytesPerVoxel(VoxelType type) noexcept
{
    switch (type)
    {
        case VoxelType::UInt8:
        case VoxelType::Int8:
            return 1;
        case VoxelType::UInt16:
        case VoxelType::Int16:
            return 2;
        case VoxelType::Int32:
        case VoxelType::UInt32:
        case VoxelType::Float32:
            return 4;
    }

    return 1;
}

const char* voxelTypeName(VoxelType type) noexcept
{
    switch (type)
    {
        case VoxelType::UInt8:
            return "uint8";
        case VoxelType::Int8:
            return "int8";
        case VoxelType::UInt32:
            return "uint32";
        case VoxelType::UInt16:
            return "uint16";
        case VoxelType::Int16:
            return "int16";
        case VoxelType::Int32:
            return "int32";
        case VoxelType::Float32:
            return "float32";
    }

    return "";
}

VoxelType AnyVolume::type() const noexcept
{
    // The order of the alternatives of Storage gives the type.
    switch (storage_.index())
    {
        case 0:
            return VoxelType::UInt8;
        case 1:
            return VoxelType::UInt16;
        case 2:
            return VoxelType::Int16;
        case 3:
            return VoxelType::Int32;
        case 4:
            return VoxelType::Float32;
        case 5:
            return VoxelType::Int8;
        default:
            return VoxelType::UInt32;
    }
}

// The accessors below are noexcept on purpose: the variant is never valueless (its alternatives
// are never moved into it by an operation that throws), so visit() cannot throw.
// NOLINTNEXTLINE(bugprone-exception-escape)
bool AnyVolume::isEmpty() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.isEmpty();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::width() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.width();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::height() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.height();
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::depth() const noexcept
{
    return visit(
        [](const auto& v)
        {
            return v.depth();
        });
}

std::shared_ptr<const AnyVolume>
AnyVolume::withSpacing(const fluvel_ip::VoxelSpacing& spacing) const
{
    // The voxels are shared; the statistics do not depend on the spacing.
    auto volume = std::make_shared<AnyVolume>(*this);
    volume->spacing_ = spacing;
    return volume;
}

namespace
{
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
} // namespace

std::array<int, 3> AnyVolume::voxelAt(const VolumeOrientation& orientation,
                                      fluvel_ip::VolumeAxis axis, int slice, int column,
                                      int row) const
{
    const std::array<int, 3> size{width(), height(), depth()};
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

std::array<int, 2> AnyVolume::pixelOf(const VolumeOrientation& orientation,
                                      fluvel_ip::VolumeAxis axis, int x, int y, int z) const
{
    const std::array<int, 3> size{width(), height(), depth()};
    const std::array<int, 3> voxel{x, y, z};
    const SliceFrame f = sliceFrame(axis, orientation);

    const int column =
        f.flipColumns ? size[f.columnAxis] - 1 - voxel[f.columnAxis] : voxel[f.columnAxis];
    const int row = f.flipRows ? size[f.rowAxis] - 1 - voxel[f.rowAxis] : voxel[f.rowAxis];

    return {column, row};
}

double AnyVolume::valueAt(int x, int y, int z) const
{
    return visit(
        [x, y, z](const auto& v)
        {
            return static_cast<double>(v.at(x, y, z));
        });
}

// NOLINTNEXTLINE(bugprone-exception-escape)
int AnyVolume::sliceCount(fluvel_ip::VolumeAxis axis) const noexcept
{
    return visit(
        [axis](const auto& v)
        {
            return v.sliceCount(axis);
        });
}

void AnyVolume::computeDefaultWindow()
{
    displayRange_ = range_;

    if (type() == VoxelType::UInt8)
    {
        // A mask (0 and 1) or a map of labels would be almost black in 0..255: it is shown from
        // its smallest to its largest value (a window needs two different values).
        const bool labels = range_.second > range_.first && range_.second <= kMaxLabelValue;

        defaultWindow_ = labels ? fluvel_ip::VoxelWindow{range_.first, range_.second}
                                : fluvel_ip::VoxelWindow{0.0, 255.0};
        return;
    }

    defaultWindow_ = {range_.first, range_.second};

    // A padding value (outside the field of view of a scanner) must not count: it can be shared
    // by more than 1 % of the voxels and would become the end of the range.
    const auto data = histogram_.withoutPadding(kPaddingMinShare, kPaddingMinGap);

    if (data.total() == 0)
        return;

    displayRange_ = data.occupiedRange();

    const double low = data.percentile(kDefaultWindowFraction);
    const double high = data.percentile(1.0 - kDefaultWindowFraction);

    if (high > low)
        defaultWindow_ = {low, high};
}

fluvel_ip::ImageOwner AnyVolume::sliceToGray8(const VolumeOrientation& orientation,
                                              fluvel_ip::VolumeAxis axis, int index,
                                              const fluvel_ip::VoxelWindow& window) const
{
    auto image = visit(
        [&](const auto& v)
        {
            return fluvel_ip::sliceToGray8(v, axis, index, window);
        });

    toRadiological(image, axis, orientation);

    return image;
}

fluvel_ip::VoxelProjection AnyVolume::maximumProjection(fluvel_ip::VolumeAxis axis) const
{
    return visit(
        [axis](const auto& v)
        {
            return fluvel_ip::maximumProjection(v, axis);
        });
}

namespace
{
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

fluvel_ip::VolumeRenderFrame AnyVolume::renderFrame(const VolumeOrientation& orientation) const
{
    return radiologicalFrame(orientation);
}

fluvel_ip::VoxelProjection
AnyVolume::renderProjection(const VolumeOrientation& orientation,
                            const fluvel_ip::ProjectionCamera& camera, int width, int height,
                            double pixelSize, const fluvel_ip::RenderOptions& options) const
{
    const fluvel_ip::VolumeRenderFrame frame = radiologicalFrame(orientation);

    return visit(
        [&](const auto& v)
        {
            return fluvel_ip::renderMaximumProjection(v, frame, camera, width, height, pixelSize,
                                                      options);
        });
}

std::array<double, 2> AnyVolume::projectPoint(const VolumeOrientation& orientation,
                                              const fluvel_ip::ProjectionCamera& camera, int width,
                                              int height, double pixelSize, double x, double y,
                                              double z) const
{
    const auto point = fluvel_ip::projectIndexPoint(radiologicalFrame(orientation), spacing(),
                                                    this->width(), this->height(), depth(), camera,
                                                    width, height, pixelSize, x, y, z);

    return {point.x, point.y};
}

std::vector<std::uint8_t>
AnyVolume::renderPlanes(const VolumeOrientation& orientation,
                        const fluvel_ip::ProjectionCamera& camera, int width, int height,
                        double pixelSize, const std::array<double, 3>& at,
                        const std::array<std::array<std::uint8_t, 3>, 3>& colors,
                        const fluvel_ip::VoxelProjection* surface) const
{
    return fluvel_ip::renderPlaneOverlay(radiologicalFrame(orientation), spacing(), this->width(),
                                         this->height(), depth(), camera, width, height, pixelSize,
                                         at, colors, surface);
}

std::vector<std::uint8_t> AnyVolume::renderVoxelSurface(
    const VolumeOrientation& orientation, const fluvel_ip::ProjectionCamera& camera, int width,
    int height, double pixelSize, const std::vector<fluvel_ip::VoxelIndex>& voxels,
    const std::array<std::uint8_t, 3>& color, int layer, double alpha, std::size_t stride,
    const fluvel_ip::VoxelProjection* surface, double voxelScale) const
{
    return fluvel_ip::renderVoxelSurface(radiologicalFrame(orientation), spacing(), this->width(),
                                         this->height(), depth(), camera, width, height, pixelSize,
                                         voxels, color, layer, alpha, stride, surface, voxelScale);
}

std::shared_ptr<const AnyVolume> AnyVolume::downscaledByMean(int factor) const
{
    if (factor < 2 || isEmpty())
        return nullptr;

    auto reduced = visit(
        [&](const auto& owner)
        {
            using Voxel = std::decay_t<decltype(owner.at(0, 0, 0))>;

            const int w = owner.width();
            const int h = owner.height();
            const int d = owner.depth();

            const int rw = (w + factor - 1) / factor;
            const int rh = (h + factor - 1) / factor;
            const int rd = (d + factor - 1) / factor;

            const fluvel_ip::VoxelSpacing& s = owner.spacing();

            fluvel_ip::VolumeOwner<Voxel> out(
                rw, rh, rd, Voxel{},
                fluvel_ip::VoxelSpacing{s.x * factor, s.y * factor, s.z * factor});

            const auto& in = owner;

            for (int rz = 0; rz < rd; ++rz)
            {
                const int z0 = rz * factor;
                const int z1 = std::min(z0 + factor, d);

                for (int ry = 0; ry < rh; ++ry)
                {
                    const int y0 = ry * factor;
                    const int y1 = std::min(y0 + factor, h);

                    for (int rx = 0; rx < rw; ++rx)
                    {
                        const int x0 = rx * factor;
                        const int x1 = std::min(x0 + factor, w);

                        double sum = 0.0;

                        for (int z = z0; z < z1; ++z)
                            for (int y = y0; y < y1; ++y)
                                for (int x = x0; x < x1; ++x)
                                    sum += static_cast<double>(in.at(x, y, z));

                        const double count = static_cast<double>(z1 - z0) * (y1 - y0) * (x1 - x0);
                        const double mean = sum / count;

                        if constexpr (std::is_floating_point_v<Voxel>)
                            out.at(rx, ry, rz) = static_cast<Voxel>(mean);
                        else
                            out.at(rx, ry, rz) = static_cast<Voxel>(std::lround(mean));
                    }
                }
            }

            return AnyVolume(std::move(out));
        });

    return std::make_shared<const AnyVolume>(std::move(reduced));
}

std::pair<double, double> AnyVolume::noiseRange() const noexcept
{
    // The range of the content; the whole range of the data if it is reduced to a point.
    return displayRange_.second > displayRange_.first ? displayRange_ : range_;
}

std::shared_ptr<const AnyVolume>
AnyVolume::withNoise(const fluvel_ip::VolumeNoiseParams& params) const
{
    return withNoise(params, noiseRange());
}

std::shared_ptr<const AnyVolume> AnyVolume::withNoise(const fluvel_ip::VolumeNoiseParams& params,
                                                      std::pair<double, double> contentRange) const
{
    if (isEmpty() || !params.isActive())
        return nullptr;

    const double low = contentRange.first;
    const double high = contentRange.second;
    const double range = high > low ? high - low : 1.0;

    auto noisy = visitCopy(
        [&](auto copy)
        {
            using Voxel = std::decay_t<decltype(copy.at(0, 0, 0))>;

            Voxel* data = copy.sliceData(0);

            const std::size_t count = static_cast<std::size_t>(copy.width()) *
                                      static_cast<std::size_t>(copy.height()) *
                                      static_cast<std::size_t>(copy.depth());

            if (params.gaussianEnabled)
                fluvel_ip::noise::addGaussian(data, count, params.gaussianSigma / 100.0 * range);

            if (params.saltEnabled)
                fluvel_ip::noise::addImpulsive(data, count, params.saltProbability, low, high);

            if (params.speckleEnabled)
                fluvel_ip::noise::addSpeckle(data, count, params.speckleStdDev);

            if (params.ricianEnabled)
                fluvel_ip::noise::addRician(data, count, params.ricianSigma / 100.0 * range);

            return AnyVolume(std::move(copy));
        });

    return std::make_shared<const AnyVolume>(std::move(noisy));
}

std::shared_ptr<const AnyVolume> AnyVolume::axialSlab(int first, int last) const
{
    if (isEmpty())
        return nullptr;

    first = std::max(first, 0);
    last = std::min(last, depth());

    if (first >= last)
        return nullptr;

    auto slab = visit(
        [&](const auto& owner)
        {
            using Voxel = std::decay_t<decltype(owner.at(0, 0, 0))>;

            fluvel_ip::VolumeOwner<Voxel> out(owner.width(), owner.height(), last - first, Voxel{},
                                              owner.spacing());

            const auto& in = owner;

            const std::size_t planeSize =
                static_cast<std::size_t>(owner.width()) * static_cast<std::size_t>(owner.height());

            for (int z = first; z < last; ++z)
            {
                // An owner is contiguous: a slice follows the previous one.
                const Voxel* from = in.data() + static_cast<std::size_t>(z) * planeSize;

                std::copy(from, from + planeSize, out.sliceData(z - first));
            }

            return AnyVolume(std::move(out));
        });

    return std::make_shared<const AnyVolume>(std::move(slab));
}

std::vector<std::uint16_t> AnyVolume::toNormalizedU16(double low, double high) const
{
    if (isEmpty() || !(high > low))
        return {};

    return visit(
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

std::shared_ptr<const AnyVolume> AnyVolume::filtered(const fluvel_ip::VolumeFilterParams& params,
                                                     std::pair<double, double> contentRange,
                                                     const std::atomic<bool>* cancel) const
{
    if (isEmpty() || !params.isActive())
        return nullptr;

    const auto cancelled = [cancel]
    {
        return cancel && cancel->load(std::memory_order_relaxed);
    };

    auto result = visitCopy(
        [&](auto copy) -> std::optional<AnyVolume>
        {
            if (params.medianEnabled)
                fluvel_ip::filter::median(copy, params.medianRadius, cancel);

            if (cancelled())
                return std::nullopt;

            if (params.anisoEnabled)
            {
                const double kappa =
                    params.anisoKappaPercent / 100.0 * (contentRange.second - contentRange.first);

                fluvel_ip::filter::anisotropicDiffusion(copy, params.anisoIterations, kappa,
                                                        cancel);
            }

            if (cancelled())
                return std::nullopt;

            if (params.gaussianEnabled)
                fluvel_ip::filter::gaussian(copy, params.gaussianSigma);

            return AnyVolume(std::move(copy));
        });

    if (!result.has_value() || cancelled())
        return nullptr;

    return std::make_shared<const AnyVolume>(std::move(*result));
}

std::shared_ptr<const AnyVolume> AnyVolume::reducedByMaximum(const std::atomic<bool>* cancel,
                                                             bool ignorePadding) const
{
    constexpr double kInfinity = std::numeric_limits<double>::infinity();

    const double low = ignorePadding ? displayRange_.first : -kInfinity;
    const double high = ignorePadding ? displayRange_.second : kInfinity;

    auto reduced = visit(
        [&](const auto& v)
        {
            return AnyVolume(fluvel_ip::reduceByMaximum(v, cancel, low, high));
        });

    if (cancel != nullptr && cancel->load(std::memory_order_relaxed))
        return nullptr;

    return std::make_shared<const AnyVolume>(std::move(reduced));
}

fluvel_ip::ImageOwner AnyVolume::projectionToGray8(const VolumeOrientation& orientation,
                                                   const fluvel_ip::VoxelProjection& projection,
                                                   fluvel_ip::VolumeAxis axis,
                                                   const fluvel_ip::VoxelWindow& window) const
{
    auto image = fluvel_ip::projectionToGray8(projection, window);

    toRadiological(image, axis, orientation);

    return image;
}

} // namespace fluvel
