// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_settings_model.hpp"

#include "application_settings.hpp"

#include <QStringList>

#include <algorithm>
#include <array>

namespace fluvel
{

namespace
{

// Ranges offered by the settings page.
constexpr int kMinIterations = 1;
constexpr int kMaxIterations = 200;
constexpr int kMinDiskRadius = 1;
constexpr int kMaxDiskRadius = 10;

constexpr std::array kColorSpaces{fluvel_ip::ColorSpaceOption::RGB,
                                  fluvel_ip::ColorSpaceOption::YUV,
                                  fluvel_ip::ColorSpaceOption::Lab,
                                  fluvel_ip::ColorSpaceOption::Luv};

const VideoComputeConfig& compute()
{
    return ApplicationSettings::instance().videoSettings().compute;
}

int clampWeight(int weight)
{
    return std::clamp(weight, 1, fluvel_ip::RegionParams::kMaxWeight);
}

} // namespace

VideoSettingsModel::VideoSettingsModel(QObject* parent)
    : QObject(parent)
{
    connect(&ApplicationSettings::instance(), &ApplicationSettings::videoSettingsChanged, this,
            &VideoSettingsModel::changed);
}

template <typename Edit>
void VideoSettingsModel::editCompute(Edit edit)
{
    VideoComputeConfig config = compute();
    edit(config);
    ApplicationSettings::instance().setVideoComputeSettings(config);
}

// ------------------------------------------------------------
// Preprocessing
// ------------------------------------------------------------

bool VideoSettingsModel::downscale() const
{
    return compute().downscale.downscaleEnabled;
}

void VideoSettingsModel::setDownscale(bool enabled)
{
    if (enabled != downscale())
        editCompute(
            [enabled](VideoComputeConfig& c)
            {
                c.downscale.downscaleEnabled = enabled;
            });
}

int VideoSettingsModel::downscaleFactor() const
{
    return compute().downscale.downscaleFactor;
}

void VideoSettingsModel::setDownscaleFactor(int factor)
{
    if (factor != downscaleFactor())
        editCompute(
            [factor](VideoComputeConfig& c)
            {
                c.downscale.downscaleFactor = factor;
            });
}

bool VideoSettingsModel::spatialSmoothing() const
{
    return compute().spatialFilteringEnabled;
}

void VideoSettingsModel::setSpatialSmoothing(bool enabled)
{
    if (enabled != spatialSmoothing())
        editCompute(
            [enabled](VideoComputeConfig& c)
            {
                c.spatialFilteringEnabled = enabled;
            });
}

bool VideoSettingsModel::temporalSmoothing() const
{
    return compute().temporalFilteringEnabled;
}

void VideoSettingsModel::setTemporalSmoothing(bool enabled)
{
    if (enabled != temporalSmoothing())
        editCompute(
            [enabled](VideoComputeConfig& c)
            {
                c.temporalFilteringEnabled = enabled;
            });
}

// ------------------------------------------------------------
// Algorithm
// ------------------------------------------------------------

int VideoSettingsModel::connectivity() const
{
    return compute().contourConfig.connectivity == fluvel_ip::Connectivity::Eight ? 8 : 4;
}

void VideoSettingsModel::setConnectivity(int neighbors)
{
    if (neighbors == connectivity())
        return;

    const auto value =
        neighbors == 8 ? fluvel_ip::Connectivity::Eight : fluvel_ip::Connectivity::Four;
    editCompute(
        [value](VideoComputeConfig& c)
        {
            c.contourConfig.connectivity = value;
        });
}

int VideoSettingsModel::na() const
{
    return compute().contourConfig.contourParams.Na;
}

void VideoSettingsModel::setNa(int na)
{
    na = std::clamp(na, kMinIterations, kMaxIterations);

    if (na != this->na())
        editCompute(
            [na](VideoComputeConfig& c)
            {
                c.contourConfig.contourParams.Na = na;
            });
}

int VideoSettingsModel::lambdaOut() const
{
    return compute().contourConfig.regionParams.lambdaOut;
}

void VideoSettingsModel::setLambdaOut(int weight)
{
    weight = clampWeight(weight);

    if (weight != lambdaOut())
        editCompute(
            [weight](VideoComputeConfig& c)
            {
                c.contourConfig.regionParams.lambdaOut = weight;
            });
}

int VideoSettingsModel::lambdaIn() const
{
    return compute().contourConfig.regionParams.lambdaIn;
}

void VideoSettingsModel::setLambdaIn(int weight)
{
    weight = clampWeight(weight);

    if (weight != lambdaIn())
        editCompute(
            [weight](VideoComputeConfig& c)
            {
                c.contourConfig.regionParams.lambdaIn = weight;
            });
}

int VideoSettingsModel::colorSpace() const
{
    const auto it = std::ranges::find(kColorSpaces, compute().contourConfig.regionParams.colorSpace);

    return it == kColorSpaces.end() ? -1 : static_cast<int>(it - kColorSpaces.begin());
}

void VideoSettingsModel::setColorSpace(int index)
{
    if (index < 0 || index >= static_cast<int>(kColorSpaces.size()) || index == colorSpace())
        return;

    const fluvel_ip::ColorSpaceOption space = kColorSpaces[index];
    editCompute(
        [space](VideoComputeConfig& c)
        {
            c.contourConfig.regionParams.colorSpace = space;
        });
}

QStringList VideoSettingsModel::colorSpaceNames() const
{
    return {QStringLiteral("RGB"), QStringLiteral("YUV"), QStringLiteral("CIE Lab"),
            QStringLiteral("CIE Luv")};
}

int VideoSettingsModel::weight1() const
{
    return compute().contourConfig.regionParams.weights.c1;
}

void VideoSettingsModel::setWeight1(int weight)
{
    weight = clampWeight(weight);

    if (weight != weight1())
        editCompute(
            [weight](VideoComputeConfig& c)
            {
                c.contourConfig.regionParams.weights.c1 = weight;
            });
}

int VideoSettingsModel::weight2() const
{
    return compute().contourConfig.regionParams.weights.c2;
}

void VideoSettingsModel::setWeight2(int weight)
{
    weight = clampWeight(weight);

    if (weight != weight2())
        editCompute(
            [weight](VideoComputeConfig& c)
            {
                c.contourConfig.regionParams.weights.c2 = weight;
            });
}

int VideoSettingsModel::weight3() const
{
    return compute().contourConfig.regionParams.weights.c3;
}

void VideoSettingsModel::setWeight3(int weight)
{
    weight = clampWeight(weight);

    if (weight != weight3())
        editCompute(
            [weight](VideoComputeConfig& c)
            {
                c.contourConfig.regionParams.weights.c3 = weight;
            });
}

bool VideoSettingsModel::smoothing() const
{
    return compute().contourConfig.contourParams.cycle2Enabled;
}

void VideoSettingsModel::setSmoothing(bool enabled)
{
    if (enabled != smoothing())
        editCompute(
            [enabled](VideoComputeConfig& c)
            {
                c.contourConfig.contourParams.cycle2Enabled = enabled;
            });
}

int VideoSettingsModel::ns() const
{
    return compute().contourConfig.contourParams.Ns;
}

void VideoSettingsModel::setNs(int ns)
{
    ns = std::clamp(ns, kMinIterations, kMaxIterations);

    if (ns != this->ns())
        editCompute(
            [ns](VideoComputeConfig& c)
            {
                c.contourConfig.contourParams.Ns = ns;
            });
}

int VideoSettingsModel::diskRadius() const
{
    return compute().contourConfig.contourParams.diskRadius;
}

void VideoSettingsModel::setDiskRadius(int radius)
{
    radius = std::clamp(radius, kMinDiskRadius, kMaxDiskRadius);

    if (radius != diskRadius())
        editCompute(
            [radius](VideoComputeConfig& c)
            {
                c.contourConfig.contourParams.diskRadius = radius;
            });
}

int VideoSettingsModel::maxWeight()
{
    return fluvel_ip::RegionParams::kMaxWeight;
}

void VideoSettingsModel::restoreDefaults()
{
    ApplicationSettings::instance().setVideoComputeSettings(VideoComputeConfig{});
}

} // namespace fluvel
