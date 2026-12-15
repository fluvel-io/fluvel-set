// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_display_model.hpp"

#include "application_settings.hpp"
#include "color_adapters.hpp"

#include <algorithm>

namespace fluvel
{

namespace
{

const DisplayConfig& display()
{
    return ApplicationSettings::instance().videoSettings().display;
}

int clampAdjustment(int value)
{
    return std::clamp(value, -ViewConfig::kAdjustmentLimit, ViewConfig::kAdjustmentLimit);
}

} // namespace

VideoDisplayModel::VideoDisplayModel(QObject* parent)
    : QObject(parent)
{
    auto& app = ApplicationSettings::instance();

    connect(&app, &ApplicationSettings::videoDisplaySettingsChanged, this,
            &VideoDisplayModel::changed);

    // The preprocessing is a session setting.
    connect(&app, &ApplicationSettings::videoSettingsChanged, this,
            &VideoDisplayModel::preprocessingChanged);
}

template <typename Edit>
void VideoDisplayModel::editDisplay(Edit edit)
{
    DisplayConfig config = display();
    edit(config);
    ApplicationSettings::instance().setVideoDisplayConfig(config);
}

bool VideoDisplayModel::hasPreprocessing() const
{
    const VideoComputeConfig& compute = ApplicationSettings::instance().videoSettings().compute;

    return compute.downscale.downscaleEnabled || compute.spatialFilteringEnabled ||
           compute.temporalFilteringEnabled;
}

bool VideoDisplayModel::preprocessed() const
{
    return display().background == BackgroundImage::Preprocessed;
}

void VideoDisplayModel::setPreprocessed(bool preprocessed)
{
    if (preprocessed == this->preprocessed())
        return;

    const auto background = preprocessed ? BackgroundImage::Preprocessed : BackgroundImage::Source;
    editDisplay(
        [background](DisplayConfig& c)
        {
            c.background = background;
        });
}

// ------------------------------------------------------------
// Contour
// ------------------------------------------------------------

bool VideoDisplayModel::outerVisible() const
{
    return display().contour.outerVisible;
}

void VideoDisplayModel::setOuterVisible(bool visible)
{
    if (visible != outerVisible())
        editDisplay(
            [visible](DisplayConfig& c)
            {
                c.contour.outerVisible = visible;
            });
}

QColor VideoDisplayModel::outerColor() const
{
    return toQColor(display().contour.outerColor);
}

void VideoDisplayModel::setOuterColor(const QColor& color)
{
    if (color.isValid() && color != outerColor())
        editDisplay(
            [color](DisplayConfig& c)
            {
                c.contour.outerColor = toRgbUc(color);
            });
}

bool VideoDisplayModel::innerVisible() const
{
    return display().contour.innerVisible;
}

void VideoDisplayModel::setInnerVisible(bool visible)
{
    if (visible != innerVisible())
        editDisplay(
            [visible](DisplayConfig& c)
            {
                c.contour.innerVisible = visible;
            });
}

QColor VideoDisplayModel::innerColor() const
{
    return toQColor(display().contour.innerColor);
}

void VideoDisplayModel::setInnerColor(const QColor& color)
{
    if (color.isValid() && color != innerColor())
        editDisplay(
            [color](DisplayConfig& c)
            {
                c.contour.innerColor = toRgbUc(color);
            });
}

int VideoDisplayModel::contourThickness() const
{
    return display().contour.thickness;
}

void VideoDisplayModel::setContourThickness(int thickness)
{
    thickness = std::clamp(thickness, 1, contourThicknessLimit());

    if (thickness != contourThickness())
        editDisplay(
            [thickness](DisplayConfig& c)
            {
                c.contour.thickness = thickness;
            });
}

int VideoDisplayModel::contourThicknessLimit() const
{
    return ContourStyleConfig::kMaxThickness;
}

// ------------------------------------------------------------
// View
// ------------------------------------------------------------

bool VideoDisplayModel::mirrored() const
{
    return display().view.mirrorMode;
}

void VideoDisplayModel::setMirrored(bool mirrored)
{
    if (mirrored != this->mirrored())
        editDisplay(
            [mirrored](DisplayConfig& c)
            {
                c.view.mirrorMode = mirrored;
            });
}

bool VideoDisplayModel::mirrorAuto() const
{
    return display().view.mirrorAuto;
}

void VideoDisplayModel::setMirrorAuto(bool automatic)
{
    if (automatic != mirrorAuto())
        editDisplay(
            [automatic](DisplayConfig& c)
            {
                c.view.mirrorAuto = automatic;
            });
}

bool VideoDisplayModel::mirrorAutoAvailable() const
{
    return ViewConfig::kMirrorAutoAvailable;
}

bool VideoDisplayModel::smoothDisplay() const
{
    return display().view.smoothDisplay;
}

void VideoDisplayModel::setSmoothDisplay(bool enabled)
{
    if (enabled != smoothDisplay())
        editDisplay(
            [enabled](DisplayConfig& c)
            {
                c.view.smoothDisplay = enabled;
            });
}

int VideoDisplayModel::brightness() const
{
    return display().view.brightness;
}

void VideoDisplayModel::setBrightness(int brightness)
{
    brightness = clampAdjustment(brightness);

    if (brightness != this->brightness())
        editDisplay(
            [brightness](DisplayConfig& c)
            {
                c.view.brightness = brightness;
            });
}

int VideoDisplayModel::contrast() const
{
    return display().view.contrast;
}

void VideoDisplayModel::setContrast(int contrast)
{
    contrast = clampAdjustment(contrast);

    if (contrast != this->contrast())
        editDisplay(
            [contrast](DisplayConfig& c)
            {
                c.view.contrast = contrast;
            });
}

bool VideoDisplayModel::autoContrast() const
{
    return display().view.autoContrast;
}

void VideoDisplayModel::setAutoContrast(bool enabled)
{
    if (enabled != autoContrast())
        editDisplay(
            [enabled](DisplayConfig& c)
            {
                c.view.autoContrast = enabled;
            });
}

bool VideoDisplayModel::overlay() const
{
    return display().view.algorithmOverlayEnabled;
}

void VideoDisplayModel::setOverlay(bool enabled)
{
    if (enabled != overlay())
        editDisplay(
            [enabled](DisplayConfig& c)
            {
                c.view.algorithmOverlayEnabled = enabled;
            });
}

int VideoDisplayModel::adjustmentLimit()
{
    return ViewConfig::kAdjustmentLimit;
}

void VideoDisplayModel::resetAdjustments()
{
    editDisplay(
        [](DisplayConfig& c)
        {
            c.view.brightness = 0;
            c.view.contrast = 0;
            c.view.autoContrast = false;
        });
}

} // namespace fluvel
