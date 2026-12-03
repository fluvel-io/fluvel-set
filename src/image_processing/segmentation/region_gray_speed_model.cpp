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
    if constexpr (N == 2)
    {
        for (int y = 0; y < phi.height(); ++y)
        {
            for (int x = 0; x < phi.width(); ++x)
            {
                const int64_t intensity = intensityAt(image, Offset<2>{x, y});

                sumTotal_ += intensity;

                if (phi_value::isOutside(phi.at(x, y)))
                {
                    sumOutside_ += intensity;
                    ++pixelCountOutside_;
                }
            }
        }
    }
    else
    {
        for (int z = 0; z < phi.depth(); ++z)
        {
            for (int y = 0; y < phi.height(); ++y)
            {
                for (int x = 0; x < phi.width(); ++x)
                {
                    const int64_t intensity = intensityAt(image, Offset<3>{x, y, z});

                    sumTotal_ += intensity;

                    if (phi_value::isOutside(phi.at(x, y, z)))
                    {
                        sumOutside_ += intensity;
                        ++pixelCountOutside_;
                    }
                }
            }
        }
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
void BasicRegionGraySpeedModel<N>::onStepCycle1()
{
    if (this->status_ != SpeedModelStatus::Ok)
        return;

    using Real = MeanReal<N>;

    if (pixelCountOutside_ >= 1)
        meanOutside_ = std::lround(static_cast<Real>(sumOutside_) / pixelCountOutside_);
    else
        this->status_ = SpeedModelStatus::RuntimeFailure;

    const int64_t sumInside = sumTotal_ - sumOutside_;
    const int64_t pixelCountInside = pixelCountTotal_ - pixelCountOutside_;

    if (pixelCountInside >= 1)
        meanInside_ = std::lround(static_cast<Real>(sumInside) / pixelCountInside);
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

        const int diffOut = pxl - meanOutside_;
        const int diffIn = pxl - meanInside_;

        // The weights are at most RegionParams::kMaxWeight and a difference is at
        // most 255: the speed fits in an int (checked at the top of this file).
        const int speed =
            params_.lambdaOut * (math::square(diffOut)) - params_.lambdaIn * (math::square(diffIn));

        point.setSpeed(speed_value::getDiscreteSpeed(speed));
    }
    else
    {
        // 16-bit voxels: a squared difference reaches 2^32, so the speed is computed on 64 bits.
        const int64_t pxl = intensityAt(image_, point.position());

        const int64_t diffOut = pxl - meanOutside_;
        const int64_t diffIn = pxl - meanInside_;

        const int64_t speed = int64_t{params_.lambdaOut} * math::square(diffOut) -
                              int64_t{params_.lambdaIn} * math::square(diffIn);

        point.setSpeed(speed_value::getDiscreteSpeed(speed));
    }
}

template <int N>
void BasicRegionGraySpeedModel<N>::onSwitch(const ContourPointN& point, SwitchDirection direction)
{
    const int64_t intensity = intensityAt(image_, point.position());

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
void BasicRegionGraySpeedModel<N>::fillDiagnostics(ContourDiagnostics& d) const
{
    // The sums follow every switch of the contour, whereas the means used by the speed are only
    // refreshed at the start of cycle 1: the means shown are recomputed from the current sums
    // (the means of the speed are left untouched).
    using Real = MeanReal<N>;

    int meanOut = meanOutside_;
    int meanIn = meanInside_;

    if (pixelCountOutside_ >= 1)
        meanOut = std::lround(static_cast<Real>(sumOutside_) / pixelCountOutside_);

    const int64_t pixelCountInside = pixelCountTotal_ - pixelCountOutside_;

    if (pixelCountInside >= 1)
        meanIn = std::lround(static_cast<Real>(sumTotal_ - sumOutside_) / pixelCountInside);

    d.meanInside = ChannelVector(meanIn);
    d.meanOutside = ChannelVector(meanOut);
}

template class BasicRegionGraySpeedModel<2>;
template class BasicRegionGraySpeedModel<3>;

} // namespace fluvel_ip
