// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_settings_dialog.hpp"

#include "volume_algo_settings_widget.hpp"
#include "volume_preprocess_widget.hpp"

#include <QAbstractButton>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTabWidget>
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
        resize(380, 520);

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

    preprocessWidget_ = new VolumePreprocessWidget(editedConfig_, this);
    algoWidget_ = new VolumeAlgoSettingsWidget(editedConfig_, this);

    // The preprocessing may be taller than the dialog: its tab scrolls.
    auto* preprocessScroll = new QScrollArea;
    preprocessScroll->setWidgetResizable(true);
    preprocessScroll->setFrameShape(QFrame::NoFrame);
    preprocessScroll->setWidget(preprocessWidget_);

    auto* tabs = new QTabWidget;
    tabs->addTab(preprocessScroll, tr("Preprocess"));
    tabs->addTab(algoWidget_, tr("Algorithm"));

    auto* layout = new QVBoxLayout;
    layout->addWidget(tabs);
    layout->addWidget(dialogButtons_);

    setLayout(layout);

    connect(dialogButtons_, &QDialogButtonBox::accepted, this, &VolumeSettingsDialog::accept);
    connect(dialogButtons_, &QDialogButtonBox::rejected, this, &VolumeSettingsDialog::reject);

    connect(dialogButtons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            &VolumeSettingsDialog::restoreToDefaults);
}

void VolumeSettingsDialog::accept()
{
    preprocessWidget_->accept();
    algoWidget_->accept();

    committedConfig_ = editedConfig_;
    emit volumeComputeSettingsAccepted(committedConfig_);

    QDialog::accept();
}

void VolumeSettingsDialog::reject()
{
    editedConfig_ = committedConfig_;
    preprocessWidget_->reject();
    algoWidget_->reject();

    QDialog::reject();
}

void VolumeSettingsDialog::restoreToDefaults()
{
    editedConfig_ = {}; // reset to the struct defaults
    preprocessWidget_->reject();
    algoWidget_->reject(); // resync the UI
}

void VolumeSettingsDialog::closeEvent(QCloseEvent* event)
{
    QSettings settings;

    settings.setValue("ui_geometry/volume_settings_dialog", saveGeometry());

    QDialog::closeEvent(event);
}

} // namespace fluvel
