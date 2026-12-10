// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_display_widget.hpp"

#include "color_adapters.hpp"
#include "color_selector_widget.hpp"
#include "orientation_fields.hpp"

#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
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

    // The orientation is set by looking at the views: each change applies at once.
    auto* orientationForm = new QFormLayout;
    orientationFields_ = new OrientationFields(orientationForm, this);

    orientationNote_ = new QLabel(this);
    orientationNote_->setWordWrap(true);
    orientationNote_->setEnabled(false); // Secondary text, shown dimmed.
    orientationForm->addRow(orientationNote_);

    orientationGroup_ = new QGroupBox(tr("Orientation of the volume"));
    orientationGroup_->setLayout(orientationForm);

    // How the volume is shown comes first (its orientation, then which volume), as the image in
    // the image and video windows, then the contours that are drawn over it. The widget is a part
    // of the display panel, which has its own margins.
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(orientationGroup_);
    layout->addWidget(backgroundGroup_);
    layout->addWidget(outerGroup);
    layout->addWidget(innerGroup);

    connect(orientationFields_, &OrientationFields::orientationChanged, this,
            [this]
            {
                if (!showingOrientation_)
                    emit orientationChosen(orientationFields_->orientation());
            });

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

void VolumeDisplayWidget::setOrientation(const VolumeOrientation& orientation)
{
    showingOrientation_ = true;
    orientationFields_->setOrientation(orientation);
    showingOrientation_ = false;
}

void VolumeDisplayWidget::setOrientationSource(
    const std::optional<VolumeOrientation>& fileOrientation, bool remembered)
{
    showingOrientation_ = true;
    orientationFields_->setFileOrientation(fileOrientation);
    showingOrientation_ = false;

    const bool givenByFile = fileOrientation.has_value();

    orientationNote_->setText(givenByFile ? tr("The file gives an orientation.")
                                          : tr("The file gives no orientation: the volume is "
                                               "shown as stored."));

    // What a change does, and whether it lasts.
    const QString lasting = remembered
                                ? tr("The choice is remembered for this volume and applied when "
                                     "it is opened again.")
                                : tr("The choice is kept until another volume is opened.");

    orientationGroup_->setToolTip(tr("Toward which side of the patient each axis of the volume "
                                     "goes. Only the display and the exported mask change: the "
                                     "segmentation is kept.") +
                                  QLatin1Char(' ') + lasting);
}

} // namespace fluvel
