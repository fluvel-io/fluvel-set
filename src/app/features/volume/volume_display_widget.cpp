// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_display_widget.hpp"

#include "color_adapters.hpp"
#include "color_selector_widget.hpp"
#include "orientation_fields.hpp"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <cmath>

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
    auto* geometryForm = new QFormLayout;
    orientationFields_ = new OrientationFields(geometryForm, this);

    // The spacing along x, y and z, applied when a field is left (it prepares the segmentation
    // again, which a change at each digit would do too often).
    auto* spacingLayout = new QHBoxLayout;
    spacingLayout->setContentsMargins(0, 0, 0, 0);

    const QString spacingTip = tr("Distance between the centers of two voxels along x, y and z, "
                                  "in millimeters. A change prepares the segmentation again.");

    for (auto& spin : spacingSpins_)
    {
        spin = new QDoubleSpinBox(this);
        spin->setRange(0.001, 1000.0);
        spin->setDecimals(3);
        spin->setSingleStep(0.1);
        spin->setValue(1.0);
        spin->setToolTip(spacingTip);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons); // The panel stays narrow.
        spacingLayout->addWidget(spin);
    }

    geometryForm->addRow(tr("Spacing (mm):"), spacingLayout);

    fileSpacingButton_ = new QPushButton(this);
    fileSpacingButton_->setToolTip(tr("Use the spacing that the file gives."));
    fileSpacingButton_->hide(); // until a file gives a spacing
    geometryForm->addRow(QString(), fileSpacingButton_);

    geometryNote_ = new QLabel(this);
    geometryNote_->setWordWrap(true);
    geometryNote_->setEnabled(false); // Secondary text, shown dimmed.
    geometryForm->addRow(geometryNote_);

    geometryGroup_ = new QGroupBox(tr("Volume geometry"));
    geometryGroup_->setLayout(geometryForm);

    // How the volume is shown comes first (its orientation, then which volume), as the image in
    // the image and video windows, then the contours that are drawn over it. The widget is a part
    // of the display panel, which has its own margins.
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(geometryGroup_);
    layout->addWidget(backgroundGroup_);
    layout->addWidget(outerGroup);
    layout->addWidget(innerGroup);

    connect(orientationFields_, &OrientationFields::orientationChanged, this,
            [this]
            {
                updateGeometryNote();

                if (!showingOrientation_)
                    emit orientationChosen(orientationFields_->orientation());
            });

    for (QDoubleSpinBox* spin : spacingSpins_)
    {
        connect(spin, &QDoubleSpinBox::editingFinished, this, &VolumeDisplayWidget::applySpacing);
        connect(spin, &QDoubleSpinBox::valueChanged, this,
                &VolumeDisplayWidget::updateFileSpacingButton);
    }

    connect(fileSpacingButton_, &QPushButton::clicked, this,
            [this]
            {
                if (fileSpacing_.has_value())
                {
                    setSpacingFields(*fileSpacing_);
                    applySpacing();
                }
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

void VolumeDisplayWidget::setSpacing(const fluvel_ip::VoxelSpacing& spacing)
{
    spacing_ = spacing;
    setSpacingFields(spacing);
    updateGeometryNote();
}

void VolumeDisplayWidget::setSpacingFields(const fluvel_ip::VoxelSpacing& spacing)
{
    const std::array<double, 3> values{spacing.x, spacing.y, spacing.z};

    for (std::size_t i = 0; i < spacingSpins_.size(); ++i)
    {
        const QSignalBlocker block(spacingSpins_[i]);
        spacingSpins_[i]->setValue(values[i]);
    }

    updateFileSpacingButton();
}

fluvel_ip::VoxelSpacing VolumeDisplayWidget::shownSpacing() const
{
    return {spacingSpins_[0]->value(), spacingSpins_[1]->value(), spacingSpins_[2]->value()};
}

void VolumeDisplayWidget::applySpacing()
{
    const fluvel_ip::VoxelSpacing spacing = shownSpacing();

    // A field left unchanged: the segmentation is not prepared again for nothing. The fields
    // round the spacing, so it is compared as they show it.
    const auto rounded = [this](double value)
    {
        return QString::number(value, 'f', spacingSpins_[0]->decimals()).toDouble();
    };

    const fluvel_ip::VoxelSpacing current{rounded(spacing_.x), rounded(spacing_.y),
                                          rounded(spacing_.z)};

    if (spacing == current)
        return;

    spacing_ = spacing;
    updateGeometryNote();
    emit spacingChosen(spacing);
}

void VolumeDisplayWidget::updateFileSpacingButton()
{
    if (!fileSpacing_.has_value())
    {
        fileSpacingButton_->hide();
        return;
    }

    const QLocale locale;
    const auto text = [&locale](double value)
    {
        return locale.toString(value, 'g', 4);
    };

    fileSpacingButton_->setText(
        tr("From the file (%1 × %2 × %3)")
            .arg(text(fileSpacing_->x), text(fileSpacing_->y), text(fileSpacing_->z)));

    // Nothing to bring back when the fields already show the spacing of the file.
    const auto& f = *fileSpacing_;
    const auto shown = shownSpacing();
    const auto same = [](double a, double b)
    {
        return std::abs(a - b) < 0.0005;
    };

    fileSpacingButton_->setEnabled(
        !(same(f.x, shown.x) && same(f.y, shown.y) && same(f.z, shown.z)));
    fileSpacingButton_->show();
}

void VolumeDisplayWidget::updateGeometryNote()
{
    // What the file gives. The value used in its place is told only while it is the one in force:
    // once the user chose another, it would be wrong.
    QString orientationSource = tr("The file gives an orientation.");

    if (!fileOrientation_.has_value())
    {
        orientationSource = orientationFields_->orientation() == VolumeOrientation{}
                                ? tr("The file gives no orientation: the volume is shown as "
                                     "stored.")
                                : tr("The file gives no orientation.");
    }

    QString spacingSource = tr("The file gives a spacing.");

    if (!fileSpacing_.has_value())
    {
        spacingSource = spacing_ == fluvel_ip::VoxelSpacing{}
                            ? tr("The file gives no spacing: 1 mm along each axis.")
                            : tr("The file gives no spacing.");
    }

    geometryNote_->setText(orientationSource + QLatin1Char(' ') + spacingSource);
}

void VolumeDisplayWidget::setGeometrySource(
    const std::optional<VolumeOrientation>& fileOrientation,
    const std::optional<fluvel_ip::VoxelSpacing>& fileSpacing, bool remembered)
{
    showingOrientation_ = true;
    orientationFields_->setFileOrientation(fileOrientation);
    showingOrientation_ = false;

    fileOrientation_ = fileOrientation;
    fileSpacing_ = fileSpacing;
    updateFileSpacingButton();
    updateGeometryNote();

    // What a change does, and whether it lasts.
    const QString lasting = remembered
                                ? tr("The choice is remembered for this volume and applied when "
                                     "it is opened again.")
                                : tr("The choice is kept until another volume is opened.");

    geometryGroup_->setToolTip(tr("Where the volume lies relative to the patient. A new "
                                  "orientation only changes the display and the exported mask; a "
                                  "new spacing also prepares the segmentation again.") +
                               QLatin1Char(' ') + lasting);
}

} // namespace fluvel
