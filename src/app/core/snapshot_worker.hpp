// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "application_settings_types.hpp"

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QWaitCondition>

#include <cstddef>
#include <deque>
#include <thread>

namespace fluvel
{

/**
 * @brief Asynchronously saves captured images to disk.
 *
 * SnapshotWorker owns a dedicated worker thread and a FIFO queue of requests.
 * Snapshot requests are queued and processed sequentially so that image
 * encoding and file I/O do not block the caller thread.
 *
 * Each request carries its own copy of the snapshot preferences, taken by the
 * caller when the request is queued. The worker thread never reads the
 * application settings, so it cannot race with the thread that edits them.
 *
 * The queue has a bounded capacity to prevent an excessive number of
 * pending snapshots from accumulating in memory.
 */
class SnapshotWorker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Maximum number of snapshots waiting to be saved.
     */
    static constexpr std::size_t kMaxPendingSnapshots{8};

    /**
     * @brief Constructs and starts the snapshot worker.
     */
    SnapshotWorker();

    /**
     * @brief Stops the worker and waits for the worker thread to finish.
     */
    ~SnapshotWorker() override;

    SnapshotWorker(const SnapshotWorker&) = delete;
    SnapshotWorker& operator=(const SnapshotWorker&) = delete;

    /**
     * @brief Queues an image for asynchronous saving.
     *
     * @param image Image to save.
     * @param preferences Snapshot preferences to use for this image (copied).
     * @param mask Optional segmentation mask (8-bit grayscale). When not null it
     *        is saved next to the image, as a PNG named after it with a
     *        "_mask" suffix, whatever the image format is.
     * @return true if the image was queued, false if the queue is full.
     */
    bool enqueue(const QImage& image, const SnapshotPreferences& preferences,
                 const QImage& mask = {});

signals:
    /**
     * @brief Emitted when a snapshot has been successfully saved.
     *
     * @param fileName Path of the saved snapshot.
     */
    void snapshotSaved(const QString& fileName);

    /**
     * @brief Emitted when a snapshot cannot be saved.
     *
     * @param message Error description.
     */
    void snapshotError(const QString& message);

private:
    /**
     * @brief Processes queued snapshots in the worker thread.
     */
    void processQueue();

    /**
     * @brief One queued snapshot: the image and the preferences to save it with.
     */
    struct Request
    {
        QImage image;
        SnapshotPreferences preferences;
        QImage mask;
    };

    /**
     * @brief Saves one request according to its own preferences.
     *
     * @param request Image and preferences.
     */
    void saveImage(const Request& request);

    std::thread workerThread_;

    QMutex mutex_;
    QWaitCondition condition_;

    std::deque<Request> requestQueue_;

    bool stopping_{false};
};

} // namespace fluvel