// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_algo_settings_widget.hpp"

#include <QComboBox>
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

namespace
{

constexpr int kMaxIterations{999};

QSpinBox* makeSpin(int maximum, const QString& toolTip, const QString& suffix = {})
{
    auto* spin = new QSpinBox;

    spin->setSingleStep(1);
    spin->setMinimum(1);
    spin->setMaximum(maximum);
    spin->setSuffix(suffix);
    spin->setToolTip(toolTip);

    return spin;
}

} // namespace

VolumeAlgoSettingsWidget::VolumeAlgoSettingsWidget(VolumeComputeConfig& config, QWidget* parent)
    : QWidget(parent)
    , config_(config)
{
    connectivityCb_ = new QComboBox;

    connectivityCb_->addItem(tr("6-connected (faces)"),
                             QVariant::fromValue(fluvel_ip::Connectivity::Six));
    connectivityCb_->addItem(tr("18-connected (faces and edges)"),
                             QVariant::fromValue(fluvel_ip::Connectivity::Eighteen));
    connectivityCb_->addItem(tr("26-connected (faces, edges and corners)"),
                             QVariant::fromValue(fluvel_ip::Connectivity::TwentySix));

    connectivityCb_->setToolTip(tr("Defines the neighborhood of a voxel used for the surface "
                                   "connectivity (6, 18 or 26 neighbors)."));

    auto* connectLayout = new QFormLayout;
    connectLayout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    connectLayout->addRow(tr("Connectivity: "), connectivityCb_);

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

    connect(middleButton, &QPushButton::clicked, this, &VolumeAlgoSettingsWidget::centerOnVolume);

    auto* externalSpeedGroupbox = new QGroupBox(tr("Cycle 1 – Data-driven evolution"));

    naSpin_ =
        makeSpin(kMaxIterations, tr("Number of iterations of the data-driven evolution (Cycle 1)."),
                 tr(" iterations"));

    lambdaOutSpin_ = makeSpin(fluvel_ip::RegionParams::kMaxWeight,
                              tr("Weight of the outside homogeneity criterion."));

    lambdaInSpin_ = makeSpin(fluvel_ip::RegionParams::kMaxWeight,
                             tr("Weight of the inside homogeneity criterion."));

    auto* externalLayout = new QFormLayout;
    externalLayout->addRow(tr("Na: "), naSpin_);
    externalLayout->addRow(tr("λout: "), lambdaOutSpin_);
    externalLayout->addRow(tr("λin: "), lambdaInSpin_);

    externalSpeedGroupbox->setLayout(externalLayout);

    internalSpeedGroupbox_ = new QGroupBox(tr("Cycle 2 - Internal smoothing"));
    internalSpeedGroupbox_->setCheckable(true);
    internalSpeedGroupbox_->setChecked(true);

    nsSpin_ = makeSpin(kMaxIterations, tr("Number of internal smoothing iterations (Cycle 2)."),
                       tr(" iterations"));

    diskRadiusSpin_ =
        makeSpin(kMaxIterations, tr("Radius of the neighborhood used for the majority vote during "
                                    "internal smoothing."));

    auto* internalLayout = new QFormLayout;
    internalLayout->addRow(tr("Ns: "), nsSpin_);
    internalLayout->addRow(tr("Radius: "), diskRadiusSpin_);

    internalSpeedGroupbox_->setLayout(internalLayout);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(connectLayout);
    layout->addWidget(startGroupbox_);
    layout->addWidget(externalSpeedGroupbox);
    layout->addWidget(internalSpeedGroupbox_);
    layout->addStretch(1);

    // To initialize the UI from the configuration.
    reject();
}

void VolumeAlgoSettingsWidget::setVolumeContext(const std::array<int, 3>& extents,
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

void VolumeAlgoSettingsWidget::centerOnVolume()
{
    for (std::size_t axis = 0; axis < centerSpins_.size(); ++axis)
        centerSpins_[axis]->setValue(volumeExtents_[axis] > 0 ? (volumeExtents_[axis] - 1) / 2 : 0);
}

void VolumeAlgoSettingsWidget::accept()
{
    config_.connectivity = connectivityCb_->currentData().value<fluvel_ip::Connectivity>();

    config_.contourParams.Na = naSpin_->value();
    config_.contourParams.Ns = nsSpin_->value();
    config_.contourParams.cycle2Enabled = internalSpeedGroupbox_->isChecked();
    config_.contourParams.diskRadius = diskRadiusSpin_->value();

    config_.regionParams.lambdaOut = lambdaOutSpin_->value();
    config_.regionParams.lambdaIn = lambdaInSpin_->value();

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

void VolumeAlgoSettingsWidget::reject()
{
    const QSignalBlocker b1(connectivityCb_);
    const QSignalBlocker b2(naSpin_);
    const QSignalBlocker b3(nsSpin_);
    const QSignalBlocker b4(internalSpeedGroupbox_);
    const QSignalBlocker b5(diskRadiusSpin_);
    const QSignalBlocker b6(lambdaOutSpin_);
    const QSignalBlocker b7(lambdaInSpin_);
    const QSignalBlocker b8(startGroupbox_);
    const QSignalBlocker b9(startSizeSpin_);

    const int index = connectivityCb_->findData(QVariant::fromValue(config_.connectivity));
    if (index >= 0)
        connectivityCb_->setCurrentIndex(index);

    naSpin_->setValue(config_.contourParams.Na);
    nsSpin_->setValue(config_.contourParams.Ns);
    internalSpeedGroupbox_->setChecked(config_.contourParams.cycle2Enabled);
    diskRadiusSpin_->setValue(config_.contourParams.diskRadius);

    lambdaOutSpin_->setValue(config_.regionParams.lambdaOut);
    lambdaInSpin_->setValue(config_.regionParams.lambdaIn);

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
