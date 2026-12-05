// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_algo_settings_widget.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSignalBlocker>
#include <QSpinBox>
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
    layout->addWidget(externalSpeedGroupbox);
    layout->addWidget(internalSpeedGroupbox_);
    layout->addStretch(1);

    // To initialize the UI from the configuration.
    reject();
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

    const int index = connectivityCb_->findData(QVariant::fromValue(config_.connectivity));
    if (index >= 0)
        connectivityCb_->setCurrentIndex(index);

    naSpin_->setValue(config_.contourParams.Na);
    nsSpin_->setValue(config_.contourParams.Ns);
    internalSpeedGroupbox_->setChecked(config_.contourParams.cycle2Enabled);
    diskRadiusSpin_->setValue(config_.contourParams.diskRadius);

    lambdaOutSpin_->setValue(config_.regionParams.lambdaOut);
    lambdaInSpin_->setValue(config_.regionParams.lambdaIn);
}

} // namespace fluvel
