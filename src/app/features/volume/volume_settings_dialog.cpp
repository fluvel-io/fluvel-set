// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_settings_dialog.hpp"

#include "animated_tab_widget.hpp"
#include "volume_algo_settings_widget.hpp"
#include "volume_init_settings_widget.hpp"
#include "volume_preprocess_widget.hpp"
#include "volume_preview_worker.hpp"

#include <QAbstractButton>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTabBar>
#include <QVBoxLayout>

namespace fluvel
{

VolumeSettingsDialog::VolumeSettingsDialog(const VolumeComputeConfig& config,
                                           std::shared_ptr<const AnyVolume> volume, int slice,
                                           const std::array<int, 3>& cursor,
                                           QWidget* parent)
    : QDialog(parent)
    , volume_(std::move(volume))
    , slice_(slice)
    , committedConfig_(config)
    , editedConfig_(config)
{
    setWindowTitle(tr("Volume session settings"));

    const QSettings settings;

    if (settings.contains("ui_geometry/volume_settings_dialog"))
        restoreGeometry(settings.value("ui_geometry/volume_settings_dialog").toByteArray());
    else
        resize(900, 560);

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
    initWidget_ = new VolumeInitSettingsWidget(editedConfig_, this);
    algoWidget_ = new VolumeAlgoSettingsWidget(editedConfig_, this);

    if (volume_ && !volume_->isEmpty())
        initWidget_->setVolumeContext({volume_->width(), volume_->height(), volume_->depth()},
                                      cursor);

    // The preprocessing may be taller than the dialog: its tab scrolls.
    auto* preprocessScroll = new QScrollArea;
    preprocessScroll->setWidgetResizable(true);
    preprocessScroll->setFrameShape(QFrame::NoFrame);
    preprocessScroll->setWidget(preprocessWidget_);

    // Same tabs as the image and video session dialogs.
    auto* tabs = new AnimatedTabWidget(this);

    tabs->setDocumentMode(true);
    tabs->setUsesScrollButtons(false);

    QTabBar* tabBar = tabs->tabBar();
    tabBar->setExpanding(false);
    tabBar->setUsesScrollButtons(false);
    tabBar->setElideMode(Qt::ElideNone);

    tabs->addTab(preprocessScroll, tr("Preprocess"));
    tabs->addTab(initWidget_, tr("Initialization"));
    tabs->addTab(algoWidget_, tr("Algorithm"));

    // Preview of the preprocessing: the same axial slice before and after.
    sourceLabel_ = new QLabel;
    processedLabel_ = new QLabel;

    for (QLabel* label : {sourceLabel_, processedLabel_})
    {
        label->setMinimumSize(120, 120);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        label->setAlignment(Qt::AlignCenter);
        label->setFrameShape(QFrame::StyledPanel);
    }

    auto* sourceCaption = new QLabel(tr("Source"));
    auto* processedCaption = new QLabel(tr("Preprocessed"));

    sourceCaption->setAlignment(Qt::AlignCenter);
    processedCaption->setAlignment(Qt::AlignCenter);

    previewInfoLabel_ = new QLabel;
    previewInfoLabel_->setAlignment(Qt::AlignCenter);

    auto* previewLayout = new QGridLayout;
    previewLayout->addWidget(sourceLabel_, 0, 0);
    previewLayout->addWidget(processedLabel_, 0, 1);
    previewLayout->addWidget(sourceCaption, 1, 0);
    previewLayout->addWidget(processedCaption, 1, 1);
    previewLayout->addWidget(previewInfoLabel_, 2, 0, 1, 2);
    previewLayout->setRowStretch(0, 1);

    previewGroup_ = new QGroupBox(tr("Preview"));
    previewGroup_->setToolTip(tr("An axial slice of the volume, before and after the "
                                 "preprocessing. The noises are drawn again at each change."));
    previewGroup_->setLayout(previewLayout);
    previewGroup_->setFlat(true);
    previewGroup_->setVisible(volume_ != nullptr);

    // Screens are wide: the preview is on the right of the tabs, as in the image session.
    auto* contentLayout = new QHBoxLayout;
    contentLayout->addWidget(tabs);
    contentLayout->addWidget(previewGroup_, 1); // the preview takes the remaining space

    auto* layout = new QVBoxLayout;
    layout->addLayout(contentLayout);
    layout->addWidget(dialogButtons_);

    setLayout(layout);

    if (volume_)
    {
        previewWorker_ = std::make_unique<VolumePreviewWorker>();

        connect(previewWorker_.get(), &VolumePreviewWorker::previewReady, this,
                &VolumeSettingsDialog::onPreviewReady);

        // A change of setting is followed by one computation, not one per step of a spin box.
        previewTimer_.setSingleShot(true);
        previewTimer_.setInterval(150);

        connect(&previewTimer_, &QTimer::timeout, this, &VolumeSettingsDialog::requestPreview);
        connect(preprocessWidget_, &VolumePreprocessWidget::configChanged, &previewTimer_,
                qOverload<>(&QTimer::start));

        // First preview, once the dialog is shown.
        previewTimer_.start(0);
    }

    connect(dialogButtons_, &QDialogButtonBox::accepted, this, &VolumeSettingsDialog::accept);
    connect(dialogButtons_, &QDialogButtonBox::rejected, this, &VolumeSettingsDialog::reject);

    connect(dialogButtons_->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this,
            &VolumeSettingsDialog::restoreToDefaults);
}

VolumeSettingsDialog::~VolumeSettingsDialog() = default;

void VolumeSettingsDialog::requestPreview()
{
    if (!volume_ || !previewWorker_)
        return;

    // The preview shows the settings being edited, which are not applied yet.
    preprocessWidget_->accept();

    previewInfoLabel_->setText(tr("Computing..."));

    previewWorker_->submit(++previewId_, volume_, slice_, editedConfig_);
}

void VolumeSettingsDialog::onPreviewReady(quint64 id, const QImage& source, const QImage& processed,
                                          double elapsedSec)
{
    // A newer request has been made since.
    if (id != previewId_)
        return;

    sourceImage_ = source;
    processedImage_ = processed;

    updatePreviewImages();

    previewInfoLabel_->setText(
        tr("Slice %1 – %2 ms").arg(slice_ + 1).arg(qRound(elapsedSec * 1000.0)));
}

void VolumeSettingsDialog::updatePreviewImages()
{
    // A reduced image is enlarged without smoothing, to see its voxels.
    const bool blocks = editedConfig_.downscale.downscaleEnabled;

    const auto show = [](QLabel* label, const QImage& image, Qt::TransformationMode mode)
    {
        if (image.isNull())
        {
            label->clear();
            return;
        }

        label->setPixmap(QPixmap::fromImage(
            image.scaled(label->size() - QSize(4, 4), Qt::KeepAspectRatio, mode)));
    };

    show(sourceLabel_, sourceImage_, Qt::SmoothTransformation);
    show(processedLabel_, processedImage_,
         blocks ? Qt::FastTransformation : Qt::SmoothTransformation);
}

void VolumeSettingsDialog::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);

    updatePreviewImages();
}

void VolumeSettingsDialog::accept()
{
    preprocessWidget_->accept();
    initWidget_->accept();
    algoWidget_->accept();

    committedConfig_ = editedConfig_;
    emit volumeComputeSettingsAccepted(committedConfig_);

    QDialog::accept();
}

void VolumeSettingsDialog::reject()
{
    editedConfig_ = committedConfig_;
    preprocessWidget_->reject();
    initWidget_->reject();
    algoWidget_->reject();

    QDialog::reject();
}

void VolumeSettingsDialog::restoreToDefaults()
{
    editedConfig_ = {}; // reset to the struct defaults
    preprocessWidget_->reject();
    initWidget_->reject();
    algoWidget_->reject(); // resync the UI

    if (volume_)
        previewTimer_.start();
}

void VolumeSettingsDialog::closeEvent(QCloseEvent* event)
{
    QSettings settings;

    settings.setValue("ui_geometry/volume_settings_dialog", saveGeometry());

    QDialog::closeEvent(event);
}

} // namespace fluvel
