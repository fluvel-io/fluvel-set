// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_display_widget.hpp"

#include "color_adapters.hpp"
#include "color_selector_widget.hpp"

#include <QGroupBox>
#include <QRadioButton>
#include <QVBoxLayout>

namespace fluvel
{

namespace
{

/// A group box with a check box (the boundary is shown) around a color selector.
QGroupBox* makeBoundaryGroup(const QString& title, const QString& toolTip, bool visible,
                             ColorSelectorWidget* selector)
{
    auto* layout = new QVBoxLayout;
    layout->addWidget(selector);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* group = new QGroupBox(title);
    group->setLayout(layout);
    group->setCheckable(true);
    group->setChecked(visible);
    group->setFlat(true);
    group->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    group->setToolTip(toolTip);

    return group;
}

} // namespace

VolumeDisplayWidget::VolumeDisplayWidget(const DisplayConfig& config, QWidget* parent)
    : QWidget(parent)
    , config_(config)
{
    auto* outerSelector = new ColorSelectorWidget(this, toQColor(config_.contour.outerColor));
    auto* innerSelector = new ColorSelectorWidget(this, toQColor(config_.contour.innerColor));

    // The region has a surface; a slice shows its intersection, which is the contour of the 2D
    // sessions.
    auto* outerGroup = makeBoundaryGroup(
        tr("Outer surface"),
        tr("Surface just outside the segmented region. Its intersection with a slice is the "
           "contour drawn there. Also the color of the surface in the projection."),
        config_.contour.outerVisible, outerSelector);

    auto* innerGroup = makeBoundaryGroup(
        tr("Inner surface"),
        tr("Surface just inside the segmented region. Its intersection with a slice is the "
           "contour drawn there."),
        config_.contour.innerVisible, innerSelector);

    auto* sourceRadio = new QRadioButton(tr("Original"));
    auto* preprocessedRadio = new QRadioButton(tr("Preprocessed"));

    sourceRadio->setToolTip(tr("Show the volume as it was loaded."));
    preprocessedRadio->setToolTip(
        tr("Show the volume that the algorithm works on (the downscaled volume)."));

    sourceRadio->setChecked(config_.background == BackgroundImage::Source);
    preprocessedRadio->setChecked(config_.background == BackgroundImage::Preprocessed);

    auto* backgroundLayout = new QVBoxLayout;
    backgroundLayout->addWidget(sourceRadio);
    backgroundLayout->addWidget(preprocessedRadio);

    backgroundGroup_ = new QGroupBox(tr("Volume shown"));
    backgroundGroup_->setLayout(backgroundLayout);
    backgroundGroup_->setEnabled(false); // until the window tells that the volume is downscaled

    // The volume comes first, as the image in the image and video windows, then the contours that
    // are drawn over it. The widget is a part of the display panel, which has its own margins.
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(backgroundGroup_);
    layout->addWidget(outerGroup);
    layout->addWidget(innerGroup);

    connect(sourceRadio, &QRadioButton::toggled, this,
            [this](bool checked)
            {
                if (!checked)
                    return;

                config_.background = BackgroundImage::Source;
                emit displayConfigChanged(config_);
            });

    connect(preprocessedRadio, &QRadioButton::toggled, this,
            [this](bool checked)
            {
                if (!checked)
                    return;

                config_.background = BackgroundImage::Preprocessed;
                emit displayConfigChanged(config_);
            });

    connect(outerGroup, &QGroupBox::toggled, this,
            [this](bool checked)
            {
                config_.contour.outerVisible = checked;
                emit displayConfigChanged(config_);
            });

    connect(outerSelector, &ColorSelectorWidget::colorSelected, this,
            [this](const QColor& color)
            {
                config_.contour.outerColor = toRgbUc(color);
                emit displayConfigChanged(config_);
            });

    connect(innerGroup, &QGroupBox::toggled, this,
            [this](bool checked)
            {
                config_.contour.innerVisible = checked;
                emit displayConfigChanged(config_);
            });

    connect(innerSelector, &ColorSelectorWidget::colorSelected, this,
            [this](const QColor& color)
            {
                config_.contour.innerColor = toRgbUc(color);
                emit displayConfigChanged(config_);
            });
}

void VolumeDisplayWidget::setPreprocessingAvailable(bool available)
{
    backgroundGroup_->setEnabled(available);
}

} // namespace fluvel
