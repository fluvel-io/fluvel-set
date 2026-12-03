// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_preprocess_widget.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace fluvel
{

VolumePreprocessWidget::VolumePreprocessWidget(VolumeComputeConfig& config, QWidget* parent)
    : QWidget(parent)
    , config_(config)
{
    downscaleGb_ = new QGroupBox(tr("Downscale"));
    downscaleGb_->setCheckable(true);
    downscaleGb_->setToolTip(tr("Segment a smaller volume (each voxel is the mean of a block of "
                                "voxels) to reduce the computation time."));

    downscaleFactorCb_ = new QComboBox;
    downscaleFactorCb_->addItem("2", 2);
    downscaleFactorCb_->addItem("4", 4);
    downscaleFactorCb_->addItem("8", 8);
    downscaleFactorCb_->addItem("16", 16);

    auto* downscaleLayout = new QFormLayout;
    downscaleLayout->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    downscaleLayout->addRow(tr("Factor: "), downscaleFactorCb_);
    downscaleGb_->setLayout(downscaleLayout);

    gaussianGb_ =
        createValueGroup(tr("Gaussian noise"), tr("Adds a Gaussian noise to each voxel."),
                         tr("Sigma: "), gaussianSigmaSpin_, 0.1, 50.0, 0.5, 1, tr(" % of range"));

    saltGb_ = createValueGroup(
        tr("Salt-and-pepper noise"),
        tr("Replaces some voxels by the lowest or the highest intensity of the volume."),
        tr("Probability: "), saltProbabilitySpin_, 0.001, 1.0, 0.005, 3, QString());

    speckleGb_ = createValueGroup(
        tr("Speckle noise"), tr("Multiplies each voxel by a random factor around 1."),
        tr("Std. deviation: "), speckleStdSpin_, 0.01, 1.0, 0.01, 2, QString());

    ricianGb_ = createValueGroup(
        tr("Rician noise"),
        tr("Noise of a magnitude MRI: modulus of the signal with a Gaussian noise on both its "
           "real and imaginary parts."),
        tr("Sigma: "), ricianSigmaSpin_, 0.1, 50.0, 0.5, 1, tr(" % of range"));

    medianGb_ = new QGroupBox(tr("Median filter"));
    medianGb_->setCheckable(true);
    medianGb_->setToolTip(tr("Replaces each voxel by the median of the cube around it: removes "
                             "the impulsive noise and keeps the edges. Applied first of the "
                             "filters."));

    medianRadiusSpin_ = new QSpinBox;
    medianRadiusSpin_->setRange(1, fluvel_ip::filter::kMaxMedianRadius);
    medianRadiusSpin_->setToolTip(
        tr("Half-width of the cube, in voxels: 1 is 3x3x3 voxels, 2 is 5x5x5... The larger it is, "
           "the longer the computation."));

    auto* medianLayout = new QFormLayout;
    medianLayout->addRow(tr("Radius: "), medianRadiusSpin_);
    medianGb_->setLayout(medianLayout);

    anisoGb_ = new QGroupBox(tr("Anisotropic diffusion"));
    anisoGb_->setCheckable(true);
    anisoGb_->setToolTip(tr("Perona-Malik diffusion: smooths the homogeneous regions and keeps "
                            "the edges. Applied before the Gaussian filter."));

    anisoIterationsSpin_ = new QSpinBox;
    anisoIterationsSpin_->setRange(1, 50);
    anisoIterationsSpin_->setToolTip(tr("Number of iterations."));

    anisoKappaSpin_ = new QDoubleSpinBox;
    anisoKappaSpin_->setRange(0.1, 50.0);
    anisoKappaSpin_->setSingleStep(0.5);
    anisoKappaSpin_->setDecimals(1);
    anisoKappaSpin_->setSuffix(tr(" % of range"));
    anisoKappaSpin_->setToolTip(tr("Conduction coefficient: the differences between neighbors "
                                   "much larger than it are kept as edges."));

    auto* anisoLayout = new QFormLayout;
    anisoLayout->addRow(tr("Iterations: "), anisoIterationsSpin_);
    anisoLayout->addRow(tr("Kappa: "), anisoKappaSpin_);
    anisoGb_->setLayout(anisoLayout);

    gaussianFilterGb_ = createValueGroup(
        tr("Gaussian filter"),
        tr("Smooths the volume. The size is in the unit of the voxel spacing (millimeters for a "
           "medical image): the smoothing is the same in millimeters along each axis."),
        tr("Sigma: "), gaussianFilterSigmaSpin_, 0.1, 20.0, 0.1, 1, QString());

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(downscaleGb_);
    layout->addWidget(gaussianGb_);
    layout->addWidget(saltGb_);
    layout->addWidget(speckleGb_);
    layout->addWidget(ricianGb_);
    layout->addWidget(medianGb_);
    layout->addWidget(anisoGb_);
    layout->addWidget(gaussianFilterGb_);
    layout->addStretch(1);

    // To initialize the UI from the configuration.
    reject();

    // Any change made by the user (the changes made by reject() do not signal).
    for (QGroupBox* group : {downscaleGb_, gaussianGb_, saltGb_, speckleGb_, ricianGb_, medianGb_,
                             anisoGb_, gaussianFilterGb_})
        connect(group, &QGroupBox::toggled, this, &VolumePreprocessWidget::configChanged);

    for (QDoubleSpinBox* spin : {gaussianSigmaSpin_, saltProbabilitySpin_, speckleStdSpin_,
                                 ricianSigmaSpin_, anisoKappaSpin_, gaussianFilterSigmaSpin_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, &VolumePreprocessWidget::configChanged);

    for (QSpinBox* spin : {medianRadiusSpin_, anisoIterationsSpin_})
        connect(spin, &QSpinBox::valueChanged, this, &VolumePreprocessWidget::configChanged);

    connect(downscaleFactorCb_, &QComboBox::currentIndexChanged, this,
            &VolumePreprocessWidget::configChanged);
}

QGroupBox* VolumePreprocessWidget::createValueGroup(const QString& title, const QString& toolTip,
                                                    const QString& label, QDoubleSpinBox*& spin,
                                                    double minimum, double maximum, double step,
                                                    int decimals, const QString& suffix)
{
    auto* group = new QGroupBox(title);
    group->setCheckable(true);
    group->setToolTip(toolTip);

    spin = new QDoubleSpinBox;
    spin->setRange(minimum, maximum);
    spin->setSingleStep(step);
    spin->setDecimals(decimals);
    spin->setSuffix(suffix);

    auto* form = new QFormLayout;
    form->addRow(label, spin);
    group->setLayout(form);

    return group;
}

void VolumePreprocessWidget::accept()
{
    config_.downscale.downscaleEnabled = downscaleGb_->isChecked();
    config_.downscale.downscaleFactor = downscaleFactorCb_->currentData().toInt();

    auto& noise = config_.noise;

    noise.gaussianEnabled = gaussianGb_->isChecked();
    noise.gaussianSigma = static_cast<float>(gaussianSigmaSpin_->value());

    noise.saltEnabled = saltGb_->isChecked();
    noise.saltProbability = static_cast<float>(saltProbabilitySpin_->value());

    noise.speckleEnabled = speckleGb_->isChecked();
    noise.speckleStdDev = static_cast<float>(speckleStdSpin_->value());

    noise.ricianEnabled = ricianGb_->isChecked();
    noise.ricianSigma = static_cast<float>(ricianSigmaSpin_->value());

    config_.filter.medianEnabled = medianGb_->isChecked();
    config_.filter.medianRadius = medianRadiusSpin_->value();

    config_.filter.anisoEnabled = anisoGb_->isChecked();
    config_.filter.anisoIterations = anisoIterationsSpin_->value();
    config_.filter.anisoKappaPercent = static_cast<float>(anisoKappaSpin_->value());

    config_.filter.gaussianEnabled = gaussianFilterGb_->isChecked();
    config_.filter.gaussianSigma = static_cast<float>(gaussianFilterSigmaSpin_->value());
}

void VolumePreprocessWidget::reject()
{
    const QSignalBlocker b1(downscaleGb_);
    const QSignalBlocker b2(downscaleFactorCb_);
    const QSignalBlocker b3(gaussianGb_);
    const QSignalBlocker b4(gaussianSigmaSpin_);
    const QSignalBlocker b5(saltGb_);
    const QSignalBlocker b6(saltProbabilitySpin_);
    const QSignalBlocker b7(speckleGb_);
    const QSignalBlocker b8(speckleStdSpin_);
    const QSignalBlocker b9(ricianGb_);
    const QSignalBlocker b10(ricianSigmaSpin_);
    const QSignalBlocker b11(gaussianFilterGb_);
    const QSignalBlocker b12(gaussianFilterSigmaSpin_);
    const QSignalBlocker b13(anisoGb_);
    const QSignalBlocker b14(anisoIterationsSpin_);
    const QSignalBlocker b15(anisoKappaSpin_);
    const QSignalBlocker b16(medianGb_);
    const QSignalBlocker b17(medianRadiusSpin_);

    downscaleGb_->setChecked(config_.downscale.downscaleEnabled);

    const int index = downscaleFactorCb_->findData(config_.downscale.downscaleFactor);

    if (index >= 0)
        downscaleFactorCb_->setCurrentIndex(index);

    const auto& noise = config_.noise;

    gaussianGb_->setChecked(noise.gaussianEnabled);
    gaussianSigmaSpin_->setValue(noise.gaussianSigma);

    saltGb_->setChecked(noise.saltEnabled);
    saltProbabilitySpin_->setValue(noise.saltProbability);

    speckleGb_->setChecked(noise.speckleEnabled);
    speckleStdSpin_->setValue(noise.speckleStdDev);

    ricianGb_->setChecked(noise.ricianEnabled);
    ricianSigmaSpin_->setValue(noise.ricianSigma);

    medianGb_->setChecked(config_.filter.medianEnabled);
    medianRadiusSpin_->setValue(config_.filter.medianRadius);

    anisoGb_->setChecked(config_.filter.anisoEnabled);
    anisoIterationsSpin_->setValue(config_.filter.anisoIterations);
    anisoKappaSpin_->setValue(config_.filter.anisoKappaPercent);

    gaussianFilterGb_->setChecked(config_.filter.gaussianEnabled);
    gaussianFilterSigmaSpin_->setValue(config_.filter.gaussianSigma);
}

} // namespace fluvel
