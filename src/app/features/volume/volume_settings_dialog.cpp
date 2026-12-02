// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_settings_dialog.hpp"

#include "volume_algo_settings_widget.hpp"

#include <QAbstractButton>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace fluvel
{

VolumeSettingsDialog::VolumeSettingsDialog(const VolumeComputeConfig& config, QWidget* parent)
    : QDialog(parent)
    , committedConfig_(config)
    , editedConfig_(config)
{
    setWindowTitle(tr("Volume session settings"));

    const QSettings settings;

    if (settings.contains("ui_geometry/volume_settings_dialog"))
        restoreGeometry(settings.value("ui_geometry/volume_settings_dialog").toByteArray());
    else
        resize(350, 560);

    dialogButtons_ = new QDialogButtonBox(this);
    dialogButtons_->addButton(QDialogButtonBox::Ok);
    dialogButtons_->addButton(QDialogButtonBox::Cancel);
    dialogButtons_->addButton(QDialogButtonBox::RestoreDefaults);

#ifdef Q_OS_LINUX

    // AppImage may use inconsistent platform dialog icons.
    // Use text-only dialog buttons for a cleaner cross-platform UI.

    if (qEnvironmentVariableIsSet("APPIMAGE"))
    {
        const auto buttons = dialogButtons_->buttons();

        for (QAbstractButton* button : buttons)
            button->setIcon(QIcon());
    }

#endif

    setupDownscaleGroup();

    algoWidget_ = new VolumeAlgoSettingsWidget(editedConfig_, this);

    auto* algoLayout = new QVBoxLayout;
    algoLayout->addWidget(algoWidget_);

    auto* algoGb = new QGroupBox(tr("Algorithm"));
    algoGb->setLayout(algoLayout);

    auto* layout = new QVBoxLayout;
    layout->addWidget(downscaleGb_);
    layout->addWidget(algoGb);
    layout->addWidget(dialogButtons_);

    setLayout(layout);

    updateDownscaleUi();

    connect(dialogButtons_, &QDialogButtonBox::accepted, this, &VolumeSettingsDialog::accept);
    connect(dialogButtons_, &QDialogButtonBox::rejected, this, &VolumeSettingsDialog::reject);

    connect(dialogButtons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            &VolumeSettingsDialog::restoreToDefaults);
}

void VolumeSettingsDialog::setupDownscaleGroup()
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

    auto* fl = new QFormLayout;
    fl->addRow(tr("Factor: "), downscaleFactorCb_);

    downscaleGb_->setLayout(fl);
}

void VolumeSettingsDialog::updateDownscaleUi()
{
    const QSignalBlocker b1(downscaleGb_);
    const QSignalBlocker b2(downscaleFactorCb_);

    downscaleGb_->setChecked(editedConfig_.downscale.downscaleEnabled);

    const int index = downscaleFactorCb_->findData(editedConfig_.downscale.downscaleFactor);

    if (index >= 0)
        downscaleFactorCb_->setCurrentIndex(index);
}

void VolumeSettingsDialog::accept()
{
    editedConfig_.downscale.downscaleEnabled = downscaleGb_->isChecked();
    editedConfig_.downscale.downscaleFactor = downscaleFactorCb_->currentData().toInt();

    algoWidget_->accept();

    committedConfig_ = editedConfig_;
    emit volumeComputeSettingsAccepted(committedConfig_);

    QDialog::accept();
}

void VolumeSettingsDialog::reject()
{
    editedConfig_ = committedConfig_;
    updateDownscaleUi();
    algoWidget_->reject();

    QDialog::reject();
}

void VolumeSettingsDialog::restoreToDefaults()
{
    editedConfig_ = {}; // reset to the struct defaults
    updateDownscaleUi();
    algoWidget_->reject(); // resync the UI
}

void VolumeSettingsDialog::closeEvent(QCloseEvent* event)
{
    QSettings settings;

    settings.setValue("ui_geometry/volume_settings_dialog", saveGeometry());

    QDialog::closeEvent(event);
}

} // namespace fluvel
