// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "snapshot_controller.hpp"

namespace fluvel
{

SnapshotController::SnapshotController(QObject* parent)
    : QObject(parent)
{
    connect(&snapshotWorker_, &SnapshotWorker::snapshotSaved, this,
            &SnapshotController::snapshotSaved);

    connect(&snapshotWorker_, &SnapshotWorker::snapshotError, this,
            &SnapshotController::snapshotError);
}

void SnapshotController::setStreaming(bool streaming)
{
    if (streaming_ == streaming)
        return;

    streaming_ = streaming;

    emit streamingChanged(streaming_);
}

bool SnapshotController::isStreaming() const noexcept
{
    return streaming_;
}

void SnapshotController::requestSnapshot()
{
    emit snapshotRequested();
}

void SnapshotController::setSnapshotPreferences(const SnapshotPreferences& preferences)
{
    snapshotPreferences_ = preferences;
}

bool SnapshotController::saveMaskWithSnapshot() const noexcept
{
    return snapshotPreferences_.saveMask;
}

void SnapshotController::saveSnapshot(const QImage& image)
{
    saveSnapshot(image, QImage());
}

void SnapshotController::saveSnapshot(const QImage& image, const QImage& mask)
{
    if (image.isNull())
    {
        emit snapshotError(tr("No frame available."));
        return;
    }

    // The preferences are copied here, in the GUI thread, so that the worker
    // thread never shares them with the code that edits them.
    if (!snapshotWorker_.enqueue(image, snapshotPreferences_, mask))
    {
        emit snapshotError(tr("Snapshot queue is full."));
    }
}

} // namespace fluvel
