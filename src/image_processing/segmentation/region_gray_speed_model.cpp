// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "region_gray_speed_model.hpp"

#include "contour_data.hpp"
#include "contour_diagnostics.hpp"
#include "contour_types.hpp"
#include "fluvel_math.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <variant>

namespace fluvel_ip
{

// The speed is computed on int: the largest term is kMaxWeight * 255^2.
static_assert(int64_t{RegionParams::kMaxWeight} * 255 * 255 <= std::numeric_limits<int>::max(),
              "the gray speed must fit in an int");

namespace
{

/// Intensity of a pixel of a 2D image: an integer (8-bit pixels).
inline int64_t intensityAt(const ImageView& image, const Offset<2>& p)
{
    return static_cast<int64_t>(image.at(p[0], p[1]));
}

/// A float voxel can be NaN or infinite: it counts as 0 so that the sums stay finite.
inline double finiteOrZero(double value)
{
    return std::isfinite(value) ? value : 0.0;
}

/// Intensity of a voxel of a volume: a real number, whatever the type of the voxels.
template <Voxel T>
inline double intensityAt(const VolumeView<T>& volume, const Offset<3>& p)
{
    return finiteOrZero(static_cast<double>(volume.at(p[0], p[1], p[2])));
}

/// Intensity at a position of any supported volume view.
inline double intensityAt(const AnyView<3>& volume, const Offset<3>& p)
{
    return std::visit(
        [&p](const auto& v)
        {
            return intensityAt(v, p);
        },
        volume);
}

} // namespace

template <int N>
RegionGraySpeedModelND<N>::RegionGraySpeedModelND(
    const RegionParams& params) /* optional parameter with RegionParams() */
    : params_(params)
{
}

template <int N>
template <typename View>
void RegionGraySpeedModelND<N>::accumulate(const View& image, const DiscreteLevelSetN& phi)
{
    const auto add = [&](const Offset<N>& p, bool outside)
    {
        const Sum intensity = intensityAt(image, p);

        sumTotal_ += intensity;

        if (outside)
        {
            sumOutside_ += intensity;
            ++pixelCountOutside_;
        }
    };

    if constexpr (N == 2)
    {
        for (int y = 0; y < phi.height(); ++y)
            for (int x = 0; x < phi.width(); ++x)
                add(Offset<2>{x, y}, phi_value::isOutside(phi.at(x, y)));
    }
    else
    {
        for (int z = 0; z < phi.depth(); ++z)
            for (int y = 0; y < phi.height(); ++y)
                for (int x = 0; x < phi.width(); ++x)
                    add(Offset<3>{x, y, z}, phi_value::isOutside(phi.at(x, y, z)));
    }
}

template <int N>
void RegionGraySpeedModelND<N>::onImageChanged(const AnyView<N>& image, const ContourDataN& contour)
{
    if constexpr (N == 2)
        assert(image.format() == ImageFormat::Gray8);

    initialMeansChecked_ = false;
    this->status_ = SpeedModelStatus::Ok;

    image_ = image;

    const Offset<N> extents = viewExtents(image_);
    pixelCountTotal_ = 1;
    for (int axis = 0; axis < N; ++axis)
        pixelCountTotal_ *= extents[axis];

    sumTotal_ = 0;
    sumOutside_ = 0;
    pixelCountOutside_ = 0;

    if constexpr (N == 2)
        accumulate(image_, contour.phi());
    else
        std::visit(
            [&](const auto& v)
            {
                accumulate(v, contour.phi());
            },
            image_);
}

template <int N>
typename RegionGraySpeedModelND<N>::Mean RegionGraySpeedModelND<N>::regionMean(bool inside) const
{
    const int64_t count = inside ? pixelCountTotal_ - pixelCountOutside_ : pixelCountOutside_;
    const Sum sum = inside ? sumTotal_ - sumOutside_ : sumOutside_;

    if constexpr (N == 2)
        return static_cast<Mean>(std::lround(static_cast<float>(sum) / count));
    else
        return sum / static_cast<double>(count);
}

template <int N>
void RegionGraySpeedModelND<N>::onStepCycle1()
{
    if (this->status_ != SpeedModelStatus::Ok)
        return;

    if (pixelCountOutside_ >= 1)
        meanOutside_ = regionMean(false);
    else
        this->status_ = SpeedModelStatus::RuntimeFailure;

    if (pixelCountTotal_ - pixelCountOutside_ >= 1)
        meanInside_ = regionMean(true);
    else
        this->status_ = SpeedModelStatus::RuntimeFailure;

    if (!initialMeansChecked_)
    {
        if (this->status_ == SpeedModelStatus::Ok)
        {
            // Two means that are exactly equal cannot be told apart: the model cannot start.
            // NOLINTNEXTLINE(clang-diagnostic-float-equal)
            if (meanOutside_ == meanInside_)
                this->status_ = SpeedModelStatus::InitFailed;

            initialMeansChecked_ = true;
        }
    }
}

template <int N>
void RegionGraySpeedModelND<N>::computeSpeed(ContourPointN& point, const DiscreteLevelSetN&)
{
    if constexpr (N == 2)
    {
        const int pxl = static_cast<int>(intensityAt(image_, point.position()));

        const int diffOut = pxl - static_cast<int>(meanOutside_);
        const int diffIn = pxl - static_cast<int>(meanInside_);

        // The weights are at most RegionParams::kMaxWeight and a difference is at
        // most 255: the speed fits in an int (checked at the top of this file).
        const int speed =
            params_.lambdaOut * (math::square(diffOut)) - params_.lambdaIn * (math::square(diffIn));

        point.setSpeed(speed_value::getDiscreteSpeed(speed));
    }
    else
    {
        // The voxels are real numbers, so a squared difference cannot overflow, whatever the type
        // of the voxels (a 32-bit integer has squares of 2^64). Only the sign of the speed
        // matters: it does not depend on the scale of the values, which is unknown.
        const double pxl = intensityAt(image_, point.position());

        const double diffOut = pxl - meanOutside_;
        const double diffIn = pxl - meanInside_;

        const double speed = static_cast<double>(params_.lambdaOut) * diffOut * diffOut -
                             static_cast<double>(params_.lambdaIn) * diffIn * diffIn;

        point.setSpeed(speed > 0.0   ? SpeedValue::GoOutward
                       : speed < 0.0 ? SpeedValue::GoInward
                                     : SpeedValue::NoMove);
    }
}

template <int N>
void RegionGraySpeedModelND<N>::onSwitch(const ContourPointN& point, SwitchDirection direction)
{
    const Sum intensity = intensityAt(image_, point.position());

    if (direction == SwitchDirection::In)
    {
        sumOutside_ -= intensity;
        --pixelCountOutside_;
    }
    else if (direction == SwitchDirection::Out)
    {
        sumOutside_ += intensity;
        ++pixelCountOutside_;
    }
}

template <int N>
void RegionGraySpeedModelND<N>::fillDiagnostics(ContourDiagnostics& d) const
{
    // The sums follow every switch of the contour, whereas the means used by the speed are only
    // refreshed at the start of cycle 1: the means shown are recomputed from the current sums
    // (the means of the speed are left untouched).
    Mean meanOut = meanOutside_;
    Mean meanIn = meanInside_;

    if (pixelCountOutside_ >= 1)
        meanOut = regionMean(false);

    if (pixelCountTotal_ - pixelCountOutside_ >= 1)
        meanIn = regionMean(true);

    // The diagnostics carry integers: the real means of a volume are rounded for the display only.
    d.meanInside = ChannelVector(static_cast<int>(std::lround(meanIn)));
    d.meanOutside = ChannelVector(static_cast<int>(std::lround(meanOut)));
}

template class RegionGraySpeedModelND<2>;
template class RegionGraySpeedModelND<3>;

} // namespace fluvel_ip
