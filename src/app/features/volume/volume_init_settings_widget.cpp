// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_init_settings_widget.hpp"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

namespace fluvel
{

VolumeInitSettingsWidget::VolumeInitSettingsWidget(VolumeComputeConfig& config, QWidget* parent)
    : QWidget(parent)
    , config_(config)
{
    // Where the segmentation starts from: an ellipsoid that the user places and sizes.
    startGroupbox_ = new QGroupBox(tr("Custom start"));
    startGroupbox_->setCheckable(true);
    startGroupbox_->setChecked(false);
    startGroupbox_->setToolTip(tr("Start the segmentation from an ellipsoid that you place, "
                                  "instead of the default one that fills the volume."));

    auto* centerLayout = new QHBoxLayout;

    const QStringList axisNames{QStringLiteral("X: "), QStringLiteral("Y: "),
                                QStringLiteral("Z: ")};

    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
    {
        auto* spin = new QSpinBox;
        spin->setRange(0, 0);
        spin->setPrefix(axisNames[static_cast<qsizetype>(axis)]);
        spin->setToolTip(
            tr("Center of the ellipsoid along this axis, in voxels of the loaded volume."));

        centerSpins_[axis] = spin;
        centerLayout->addWidget(spin);
    }

    auto* useCursorButton = new QPushButton(tr("Use the current point"));
    useCursorButton->setToolTip(tr("Take the point that the three slice views show as the center."));

    auto* middleButton = new QPushButton(tr("Middle of the volume"));
    middleButton->setToolTip(tr("Put the center in the middle of the volume."));

    auto* centerButtons = new QHBoxLayout;
    centerButtons->addWidget(useCursorButton);
    centerButtons->addWidget(middleButton);
    centerButtons->addStretch(1);

    startSizeSpin_ = new QSpinBox;
    startSizeSpin_->setRange(VolumeStartParams::kMinSizePercent, VolumeStartParams::kMaxSizePercent);
    startSizeSpin_->setSuffix(QStringLiteral(" %"));
    startSizeSpin_->setToolTip(tr("Size of the ellipsoid along each axis, as a percentage of the "
                                  "size of the volume (80 % is the default ellipsoid)."));

    auto* startLayout = new QFormLayout;
    startLayout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    startLayout->addRow(tr("Center: "), centerLayout);
    startLayout->addRow(QString(), centerButtons);
    startLayout->addRow(tr("Size: "), startSizeSpin_);

    startGroupbox_->setLayout(startLayout);

    connect(useCursorButton, &QPushButton::clicked, this,
            [this]
            {
                for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
                    centerSpins_[axis]->setValue(cursor_[axis]);
            });

    connect(middleButton, &QPushButton::clicked, this, &VolumeInitSettingsWidget::centerOnVolume);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(startGroupbox_);
    layout->addStretch(1);

    // To initialize the UI from the configuration.
    reject();
}

void VolumeInitSettingsWidget::setVolumeContext(const std::array<int, 3>& extents,
                                                const std::array<int, 3>& cursor)
{
    volumeExtents_ = extents;
    cursor_ = cursor;

    // The center is a voxel of the volume (the whole range when the volume is not known).
    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
        centerSpins_[axis]->setRange(0, extents[axis] > 0 ? extents[axis] - 1 : 99999);

    // The value of the configuration, now that the range is known.
    reject();
}

void VolumeInitSettingsWidget::centerOnVolume()
{
    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
        centerSpins_[axis]->setValue(volumeExtents_[axis] > 0 ? (volumeExtents_[axis] - 1) / 2 : 0);
}

void VolumeInitSettingsWidget::accept()
{
    config_.start.custom = startGroupbox_->isChecked();
    config_.start.sizePercent = startSizeSpin_->value();

    // The middle of the volume is kept as "the middle" (negative), so that it stays the middle of
    // another volume. Without a volume, the center is not touched.
    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
    {
        if (volumeExtents_[axis] <= 0)
            continue;

        const int value = centerSpins_[axis]->value();

        config_.start.center[axis] = value == (volumeExtents_[axis] - 1) / 2 ? -1 : value;
    }
}

void VolumeInitSettingsWidget::reject()
{
    const QSignalBlocker b1(startGroupbox_);
    const QSignalBlocker b2(startSizeSpin_);

    startGroupbox_->setChecked(config_.start.custom);
    startSizeSpin_->setValue(config_.start.sizePercent);

    // A negative center is the middle of the volume.
    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
    {
        const QSignalBlocker blocker(centerSpins_[axis]);

        const int middle = volumeExtents_[axis] > 0 ? (volumeExtents_[axis] - 1) / 2 : 0;

        centerSpins_[axis]->setValue(config_.start.center[axis] < 0 ? middle
                                                                    : config_.start.center[axis]);
    }
}

} // namespace fluvel
