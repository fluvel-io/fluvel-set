// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "video_settings_dialog.hpp"
#include "algo_settings_widget.hpp"
#include "animated_tab_widget.hpp"
#include "dialog_utils.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace fluvel
{

VideoSettingsDialog::VideoSettingsDialog(const VideoComputeConfig& config, QWidget* parent)
    : QDialog(parent)
    , committedConfig_(config)
    , editedConfig_(config)
{
    setWindowTitle(tr("Video session settings"));

    dialog_utils::restoreGeometry(this, "ui_geometry/video_settings_dialog", QSize(350, 650));

    dialogButtons_ = dialog_utils::createSettingsButtons(this, [this] { restoreToDefaults(); });

    tabs_ = dialog_utils::createSettingsTabs(this);

    setupDownscaleGroup();

    spatialCb_ = new QCheckBox(tr("Spatial Smoothing (3×3)"));
    temporalCb_ = new QCheckBox(tr("Motion-Adaptive Smoothing"));

    auto* preprocessLayout = new QVBoxLayout(this);
    preprocessLayout->addWidget(downscaleGb_);
    preprocessLayout->addWidget(spatialCb_);
    preprocessLayout->addWidget(temporalCb_);
    preprocessLayout->addStretch(1);

    auto* preprocessGb = new QGroupBox;
    preprocessGb->setLayout(preprocessLayout);

    algoWidget_ = new AlgoSettingsWidget(editedConfig_.contourConfig, this);

    auto* algoLayout = new QVBoxLayout;
    algoLayout->addWidget(algoWidget_);

    auto* algoGb = new QGroupBox;
    algoGb->setLayout(algoLayout);

    tabs_->addTab(preprocessGb, tr("Preprocess"));
    tabs_->addTab(algoGb, tr("Algorithm"));

    auto* layout = new QVBoxLayout;
    layout->addWidget(tabs_);
    layout->addWidget(dialogButtons_);

    setLayout(layout);

    updateUIFromConfig();

}

void VideoSettingsDialog::setupDownscaleGroup()
{
    downscaleGb_ = new QGroupBox(tr("Downscale"));
    downscaleGb_->setCheckable(true);

    downscaleFactorCb_ = new QComboBox;
    downscaleFactorCb_->addItem("2", 2);
    downscaleFactorCb_->addItem("4", 4);
    downscaleFactorCb_->addItem("8", 8);
    downscaleFactorCb_->addItem("16", 16);

    auto* fl = new QFormLayout;
    fl->addRow(tr("Factor: "), downscaleFactorCb_);

    downscaleGb_->setLayout(fl);
}

void VideoSettingsDialog::accept()
{
    editedConfig_.downscale.downscaleEnabled = downscaleGb_->isChecked();
    editedConfig_.downscale.downscaleFactor = downscaleFactorCb_->currentData().toInt();
    editedConfig_.spatialFilteringEnabled = spatialCb_->isChecked();
    editedConfig_.temporalFilteringEnabled = temporalCb_->isChecked();

    algoWidget_->accept();

    committedConfig_ = editedConfig_;
    emit videoComputeSettingsAccepted(committedConfig_);

    QDialog::accept();
}

void VideoSettingsDialog::updateUIFromConfig()
{
    QSignalBlocker blocker(this);

    downscaleGb_->setChecked(editedConfig_.downscale.downscaleEnabled);

    int index = downscaleFactorCb_->findData(editedConfig_.downscale.downscaleFactor);
    if (index >= 0)
        downscaleFactorCb_->setCurrentIndex(index);

    spatialCb_->setChecked(editedConfig_.spatialFilteringEnabled);
    temporalCb_->setChecked(editedConfig_.temporalFilteringEnabled);

    algoWidget_->reject();
}

void VideoSettingsDialog::reject()
{
    editedConfig_ = committedConfig_;
    updateUIFromConfig();

    QDialog::reject();
}

void VideoSettingsDialog::restoreToDefaults()
{
    editedConfig_ = {};   // reset to the struct defaults
    updateUIFromConfig(); // resync UI
}

void VideoSettingsDialog::closeEvent(QCloseEvent* event)
{
    dialog_utils::saveGeometry(this, "ui_geometry/video_settings_dialog");

    QDialog::closeEvent(event);
}

} // namespace fluvel
