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
#include <type_traits>
#include <variant>

namespace fluvel_ip
{

// The speed is computed on int: the largest term is kMaxWeight * 255^2.
static_assert(int64_t{RegionParams::kMaxWeight} * 255 * 255 <= std::numeric_limits<int>::max(),
              "the gray speed must fit in an int");

namespace
{

/// Intensity of a pixel of a 2D image.
inline int64_t intensityAt(const ImageView& image, const Offset<2>& p)
{
    return static_cast<int64_t>(image.at(p[0], p[1]));
}

/// Intensity of a voxel of a volume.
template <Voxel T>
inline int64_t intensityAt(const VolumeView<T>& volume, const Offset<3>& p)
{
    return static_cast<int64_t>(volume.at(p[0], p[1], p[2]));
}

/// Intensity at a position of any supported volume view.
inline int64_t intensityAt(const AnyView<3>& volume, const Offset<3>& p)
{
    return std::visit(
        [&p](const auto& v)
        {
            return intensityAt(v, p);
        },
        volume);
}

/// True for the views whose voxels are handled as real numbers: 32-bit integers and floats
/// (squared differences of 32-bit integers overflow 64 bits, and floats have no integer scale).
template <typename View>
struct IsRealView : std::false_type
{
};

template <Voxel T>
struct IsRealView<VolumeView<T>> : std::bool_constant<(sizeof(T) > 2)>
{
};

/// A float voxel can be NaN or infinite: it counts as 0 so that the sums stay finite.
inline double finiteOrZero(double value)
{
    return std::isfinite(value) ? value : 0.0;
}

/// Intensity of a voxel of a volume, as a real number.
template <Voxel T>
inline double realIntensityAt(const VolumeView<T>& volume, const Offset<3>& p)
{
    return finiteOrZero(static_cast<double>(volume.at(p[0], p[1], p[2])));
}

/// Intensity at a position of any supported volume view, as a real number.
inline double realIntensityAt(const AnyView<3>& volume, const Offset<3>& p)
{
    return std::visit(
        [&p](const auto& v)
        {
            return realIntensityAt(v, p);
        },
        volume);
}

/// Never called: the 2D images are 8-bit, so their sums are integers. Keeps the code generic.
inline double realIntensityAt(const ImageView& image, const Offset<2>& p)
{
    return static_cast<double>(image.at(p[0], p[1]));
}

/// Floating-point type of the means: float in 2D (8-bit sums), double for volumes (16-bit sums).
template <int N>
using MeanReal = std::conditional_t<N == 2, float, double>;

} // namespace

template <int N>
BasicRegionGraySpeedModel<N>::BasicRegionGraySpeedModel(
    const RegionParams& params) /* optional parameter with RegionParams() */
    : params_(params)
{
}

template <int N>
template <typename View>
void BasicRegionGraySpeedModel<N>::accumulate(const View& image, const DiscreteLevelSetN& phi)
{
    constexpr bool real = IsRealView<View>::value;

    const auto add = [&](const Offset<N>& p, bool outside)
    {
        if constexpr (real)
        {
            const double intensity = realIntensityAt(image, p);

            realSumTotal_ += intensity;

            if (outside)
            {
                realSumOutside_ += intensity;
                ++pixelCountOutside_;
            }
        }
        else
        {
            const int64_t intensity = intensityAt(image, p);

            sumTotal_ += intensity;

            if (outside)
            {
                sumOutside_ += intensity;
                ++pixelCountOutside_;
            }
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
void BasicRegionGraySpeedModel<N>::onImageChanged(const AnyView<N>& image,
                                                  const ContourDataN& contour)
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
    realSumTotal_ = 0.0;
    realSumOutside_ = 0.0;
    pixelCountOutside_ = 0;

    real_ = false;
    if constexpr (N == 3)
        real_ = std::visit(
            [](const auto& v)
            {
                return IsRealView<std::decay_t<decltype(v)>>::value;
            },
            image_);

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
double BasicRegionGraySpeedModel<N>::regionMean(bool inside) const
{
    using Real = MeanReal<N>;

    const int64_t count = inside ? pixelCountTotal_ - pixelCountOutside_ : pixelCountOutside_;

    if (real_)
    {
        const double sum = inside ? realSumTotal_ - realSumOutside_ : realSumOutside_;
        return sum / static_cast<double>(count);
    }

    // Integer sums: the mean is rounded to an integer, as it always was.
    const int64_t sum = inside ? sumTotal_ - sumOutside_ : sumOutside_;
    return static_cast<double>(std::lround(static_cast<Real>(sum) / count));
}

template <int N>
void BasicRegionGraySpeedModel<N>::onStepCycle1()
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
            if (meanOutside_ == meanInside_)
                this->status_ = SpeedModelStatus::InitFailed;

            initialMeansChecked_ = true;
        }
    }
}

template <int N>
void BasicRegionGraySpeedModel<N>::computeSpeed(ContourPointN& point, const DiscreteLevelSetN&)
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
    else if (real_)
    {
        // 32-bit integers and floats: only the sign of the speed matters, and it does not depend
        // on the scale of the values, which is unknown.
        const double pxl = realIntensityAt(image_, point.position());

        const double diffOut = pxl - meanOutside_;
        const double diffIn = pxl - meanInside_;

        const double speed = static_cast<double>(params_.lambdaOut) * diffOut * diffOut -
                             static_cast<double>(params_.lambdaIn) * diffIn * diffIn;

        point.setSpeed(speed > 0.0   ? SpeedValue::GoOutward
                       : speed < 0.0 ? SpeedValue::GoInward
                                     : SpeedValue::NoMove);
    }
    else
    {
        // 16-bit voxels: a squared difference reaches 2^32, so the speed is computed on 64 bits.
        const int64_t pxl = intensityAt(image_, point.position());

        const int64_t diffOut = pxl - static_cast<int64_t>(meanOutside_);
        const int64_t diffIn = pxl - static_cast<int64_t>(meanInside_);

        const int64_t speed = int64_t{params_.lambdaOut} * math::square(diffOut) -
                              int64_t{params_.lambdaIn} * math::square(diffIn);

        point.setSpeed(speed_value::getDiscreteSpeed(speed));
    }
}

template <int N>
void BasicRegionGraySpeedModel<N>::onSwitch(const ContourPointN& point, SwitchDirection direction)
{
    if (direction != SwitchDirection::In && direction != SwitchDirection::Out)
        return;

    const int sign = direction == SwitchDirection::In ? -1 : 1;

    if constexpr (N == 3)
    {
        if (real_)
        {
            realSumOutside_ += sign * realIntensityAt(image_, point.position());
            pixelCountOutside_ += sign;
            return;
        }
    }

    sumOutside_ += sign * intensityAt(image_, point.position());
    pixelCountOutside_ += sign;
}

template <int N>
void BasicRegionGraySpeedModel<N>::fillDiagnostics(ContourDiagnostics& d) const
{
    // The sums follow every switch of the contour, whereas the means used by the speed are only
    // refreshed at the start of cycle 1: the means shown are recomputed from the current sums
    // (the means of the speed are left untouched).
    double meanOut = meanOutside_;
    double meanIn = meanInside_;

    if (pixelCountOutside_ >= 1)
        meanOut = regionMean(false);

    if (pixelCountTotal_ - pixelCountOutside_ >= 1)
        meanIn = regionMean(true);

    // The diagnostics carry integers: real means are rounded for the display only.
    d.meanInside = ChannelVector(static_cast<int>(std::lround(meanIn)));
    d.meanOutside = ChannelVector(static_cast<int>(std::lround(meanOut)));
}

template class BasicRegionGraySpeedModel<2>;
template class BasicRegionGraySpeedModel<3>;

} // namespace fluvel_ip
