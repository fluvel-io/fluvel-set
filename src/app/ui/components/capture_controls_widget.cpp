// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "capture_controls_widget.hpp"
#include "animated_push_button.hpp"
#include "snapshot_controller.hpp"
#include "icon_loader.hpp"

#include <QHBoxLayout>

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "ffmpeg_codec_utils.hpp"
#include "morph_button.hpp"
#include "recording_controller.hpp"

#include <QCheckBox>
#include <QSettings>
#include <QSignalBlocker>
#endif

namespace
{

// Indices into the shapes given to MorphButton::setShapes().
enum RecordingShape
{
    ShapeStopped = 0,
    ShapeRecording = 1,
    ShapeDraining = 2
};

} // namespace

namespace fluvel
{

CaptureControlsWidget::CaptureControlsWidget(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QHBoxLayout(this);

    layout->setContentsMargins(0, 0, 0, 0);

    snapshotButton_ = new AnimatedPushButton(this);
    snapshotButton_->setEnabled(false);

    snapshotButton_->setIcon(
        il::loadIcon(QIcon::ThemeIcon::CameraPhoto, ":icons/actions/camera-photo-symbolic.svg"));

    snapshotButton_->setToolTip(tr("Take snapshot"));

    layout->addWidget(snapshotButton_);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    if (hasRecordingSupport())
    {
        recordingButton_ = new MorphButton(this);
        recordingButton_->setCheckable(true);
        recordingButton_->setEnabled(false);

        const QColor redRecording = QColor::fromRgb(0xFF453A);

        // One shape per state: size ratio, corner radius ratio, color.
        // An empty color follows the button text color.
        recordingButton_->setShapes({
            {0.75, 0.50, {}},           // Stopped: disk
            {0.75, 0.15, redRecording}, // Recording: rounded square
            {0.45, 0.15, redRecording}  // Draining: small rounded square
        });

        layout->insertWidget(0, recordingButton_);

        // Shown only by windows that support it (see setAutoRecordAvailable()).
        autoRecordCheck_ = new QCheckBox(tr("Auto"), this);
        autoRecordCheck_->setToolTip(tr("Start recording automatically when a new stream starts."));
        autoRecordCheck_->setVisible(false);

        layout->insertWidget(0, autoRecordCheck_);
    }

#endif

    layout->addStretch();

    connect(snapshotButton_, &QPushButton::clicked, this,
            [this]
            {
                if (snapshotController_ != nullptr)
                    snapshotController_->requestSnapshot();
            });

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

    if (recordingButton_ != nullptr)
    {
        connect(recordingButton_, &QPushButton::clicked, this,
                &CaptureControlsWidget::onToggleRecording);
    }

    if (autoRecordCheck_ != nullptr)
    {
        connect(autoRecordCheck_, &QCheckBox::toggled, this,
                &CaptureControlsWidget::onAutoRecordToggled);
    }

#endif
}

void CaptureControlsWidget::setSnapshotController(SnapshotController* controller)
{
    if (snapshotController_ == controller)
        return;

    if (snapshotController_ != nullptr)
        disconnect(snapshotController_, nullptr, this, nullptr);

    snapshotController_ = controller;

    if (snapshotController_ != nullptr)
    {
        connect(snapshotController_, &SnapshotController::streamingChanged, this,
                &CaptureControlsWidget::onSnapshotStreamingChanged);
    }

    updateSnapshotButton();
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureControlsWidget::setRecordingController(RecordingController* controller)
{
    if (recordingController_ == controller)
        return;

    if (recordingController_ != nullptr)
        disconnect(recordingController_, nullptr, this, nullptr);

    recordingController_ = controller;

    if (recordingController_ == nullptr)
    {
        updateRecordingButton();
        return;
    }

    applyAutoRecord();

    connect(recordingController_, &RecordingController::streamingChanged, this,
            &CaptureControlsWidget::onRecordingStreamingChanged);

    connect(recordingController_, &RecordingController::recordingStateChanged, this,
            &CaptureControlsWidget::onRecordingStateChanged);

    onRecordingStateChanged(recordingController_->recordingState());
}

#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureControlsWidget::setAutoRecordAvailable(bool available, const QString& settingsKey,
                                                   const QString& toolTip)
{
    if (autoRecordCheck_ == nullptr)
        return;

    autoRecordSettingsKey_ = settingsKey;

    if (!toolTip.isEmpty())
        autoRecordCheck_->setToolTip(toolTip);

    autoRecordAvailable_ = available;
    autoRecordCheck_->setVisible(available);

    {
        const QSignalBlocker blocker(autoRecordCheck_);

        autoRecordCheck_->setChecked(available &&
                                     QSettings().value(autoRecordSettingsKey_, false).toBool());
    }

    applyAutoRecord();
}

void CaptureControlsWidget::onAutoRecordToggled(bool checked)
{
    if (!autoRecordSettingsKey_.isEmpty())
        QSettings().setValue(autoRecordSettingsKey_, checked);

    applyAutoRecord();
}

void CaptureControlsWidget::applyAutoRecord()
{
    if (recordingController_ != nullptr && autoRecordCheck_ != nullptr)
        recordingController_->setAutoRecord(autoRecordAvailable_ && autoRecordCheck_->isChecked());
}

void CaptureControlsWidget::onToggleRecording()
{
    if (recordingController_ == nullptr)
        return;

    if (recordingController_->isRecording())
        recordingController_->stopRecording();
    else
        recordingController_->startRecording();
}

#endif

void CaptureControlsWidget::onSnapshotStreamingChanged(bool)
{
    updateSnapshotButton();
}

void CaptureControlsWidget::updateSnapshotButton()
{
    snapshotButton_->setEnabled(snapshotController_ != nullptr &&
                                snapshotController_->isStreaming());
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

bool CaptureControlsWidget::hasRecordingSupport() const
{
    return !FFmpegCodecUtils::availableCodecs().isEmpty();
}

void CaptureControlsWidget::updateRecordingButton()
{
    if (recordingButton_ == nullptr)
        return;

    recordingButton_->setEnabled(recordingController_ != nullptr &&
                                 recordingController_->isStreaming());
}

void CaptureControlsWidget::onRecordingStreamingChanged(bool)
{
    updateRecordingButton();
}

#endif

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureControlsWidget::onRecordingStateChanged(RecorderState state)
{
    if (recordingButton_ == nullptr)
        return;

    switch (state)
    {
        case RecorderState::Stopped:
            recordingButton_->setChecked(false);
            recordingButton_->setShapeIndex(ShapeStopped);
            recordingButton_->setToolTip(tr("Start video recording."));
            break;

        case RecorderState::Recording:
            recordingButton_->setChecked(true);
            recordingButton_->setShapeIndex(ShapeRecording);
            recordingButton_->setToolTip(tr("Stop video recording."));
            break;

        case RecorderState::Draining:
            recordingButton_->setChecked(true);
            recordingButton_->setShapeIndex(ShapeDraining);
            recordingButton_->setToolTip(tr("Finalizing video recording..."));
            break;
    }

    updateRecordingButton();
}

#endif

} // namespace fluvel