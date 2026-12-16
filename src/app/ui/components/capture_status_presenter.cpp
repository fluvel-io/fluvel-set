// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "capture_status_presenter.hpp"

#include "snapshot_controller.hpp"

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
#include "capture_stats_utils.hpp"
#include "recording_controller.hpp"
#endif

#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QStatusBar>

#include <cassert>

namespace fluvel
{

namespace
{
constexpr int kStatusMessageTimeoutMs{5000};
}

CaptureStatusPresenter::CaptureStatusPresenter(QMainWindow* window, SnapshotController* controller)
    : QObject(window), window_(window), snapshotController_(controller)
{
    assert(window_ && snapshotController_);
    assert(window_->statusBar());

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    recordingStatsLabel_ = new QLabel(window_);
    recordingStatsLabel_->hide();
    window_->statusBar()->addPermanentWidget(recordingStatsLabel_);
#endif

    connect(snapshotController_, &SnapshotController::snapshotSaved, this,
            &CaptureStatusPresenter::onSnapshotSaved);

    connect(snapshotController_, &SnapshotController::snapshotError, this,
            &CaptureStatusPresenter::onSnapshotError);
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureStatusPresenter::setRecordingController(RecordingController* controller)
{
    assert(controller);

    recordingController_ = controller;

    connect(recordingController_, &RecordingController::recordingStatsChanged, this,
            &CaptureStatusPresenter::onRecordingStatsChanged);

    connect(recordingController_, &RecordingController::recordingWarning, this,
            &CaptureStatusPresenter::onRecordingWarning);

    connect(recordingController_, &RecordingController::recordingError, this,
            &CaptureStatusPresenter::onRecordingError);

    connect(recordingController_, &RecordingController::recordingStarted, this,
            &CaptureStatusPresenter::onRecordingStarted);

    connect(recordingController_, &RecordingController::recordingConversionStarted, this,
            &CaptureStatusPresenter::onRecordingConversionStarted);

    connect(recordingController_, &RecordingController::recordingFinalized, this,
            &CaptureStatusPresenter::onRecordingFinalized);
}

#endif

void CaptureStatusPresenter::onSnapshotSaved(const QString& filename)
{
    window_->statusBar()->showMessage(tr("Snapshot saved: %1").arg(filename),
                                      kStatusMessageTimeoutMs);
}

void CaptureStatusPresenter::onSnapshotError(const QString& message)
{
    window_->statusBar()->showMessage(message, kStatusMessageTimeoutMs);
}

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT

void CaptureStatusPresenter::clearStatsLabel()
{
    recordingStatsLabel_->clear();
    recordingStatsLabel_->hide();
}

void CaptureStatusPresenter::onRecordingStarted(const QString& outputPath)
{
    window_->statusBar()->showMessage(tr("Recording to: %1").arg(outputPath),
                                      kStatusMessageTimeoutMs);
}

void CaptureStatusPresenter::onRecordingConversionStarted()
{
    clearStatsLabel();

    // No timeout: the message stays until the recording is saved.
    window_->statusBar()->showMessage(tr("Converting to standard MP4... Please wait."));
}

void CaptureStatusPresenter::onRecordingFinalized(const QString& outputPath)
{
    clearStatsLabel();

    window_->statusBar()->showMessage(tr("Recording saved: %1").arg(outputPath),
                                      kStatusMessageTimeoutMs);
}

void CaptureStatusPresenter::onRecordingWarning(const QString& message)
{
    QMessageBox::warning(window_, tr("Recording warning"), message);
}

void CaptureStatusPresenter::onRecordingError(const QString& message)
{
    QMessageBox::critical(window_, tr("Recording error"), message);
}

void CaptureStatusPresenter::onRecordingStatsChanged(const RecorderStats& stats)
{
    const auto status = capture_utils::formatRecordingStatus(recordingController_->recordingState(), stats);

    if (status.text.isEmpty())
    {
        clearStatsLabel();
        return;
    }

    recordingStatsLabel_->setText(status.text);
    recordingStatsLabel_->show();
}

#endif

} // namespace fluvel
