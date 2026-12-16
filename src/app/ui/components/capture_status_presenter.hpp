// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "recording_types.hpp"

#include <QObject>
#include <QString>

class QLabel;
class QMainWindow;

namespace fluvel
{

class SnapshotController;

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
class RecordingController;
#endif

/**
 * @brief Reports capture events (recording, snapshots) in a window.
 *
 * Shared by every window that owns a SnapshotController, and a
 * RecordingController when the application records videos. It listens to the
 * controller signals and reports them through the window status bar, a
 * permanent recording-statistics label, and message boxes for warnings
 * and errors.
 *
 * The presenter is parented to the window and must not outlive the
 * controllers.
 */
class CaptureStatusPresenter : public QObject
{
    Q_OBJECT

public:
    /**
     * @param window     Window whose status bar is used and which parents
     *                   message boxes. Must not be null.
     * @param controller Source of the snapshot signals. Must not be null.
     */
    CaptureStatusPresenter(QMainWindow* window, SnapshotController* controller);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    /**
     * @brief Reports the events of a recording controller too.
     *
     * @param controller Source of the recording signals. Must not be null.
     */
    void setRecordingController(RecordingController* controller);
#endif

private:
    void onSnapshotSaved(const QString& filename);
    void onSnapshotError(const QString& message);

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    void onRecordingStatsChanged(const RecorderStats& stats);
    void onRecordingStarted(const QString& outputPath);
    void onRecordingConversionStarted();
    void onRecordingFinalized(const QString& outputPath);
    void onRecordingWarning(const QString& message);
    void onRecordingError(const QString& message);

    void clearStatsLabel();

    QLabel* recordingStatsLabel_{nullptr};
#endif

    QMainWindow* window_{nullptr};
    SnapshotController* snapshotController_{nullptr};

#ifdef FLUVEL_ENABLE_VIDEO_EXPORT
    RecordingController* recordingController_{nullptr};
#endif
};

} // namespace fluvel
