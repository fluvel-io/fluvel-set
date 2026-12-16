// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "application_settings_types.hpp"
#include "snapshot_worker.hpp"

#include <QImage>
#include <QObject>

namespace fluvel
{

/**
 * @brief Handles the snapshots (still images, with their segmentation mask).
 *
 * The controller owns the snapshot worker, which writes the files in its own thread, and provides
 * the API of the snapshot operations. It does not know where the image comes from: the window
 * which displays it answers snapshotRequested() with saveSnapshot().
 *
 * The recording of videos is the job of RecordingController.
 */
class SnapshotController : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Constructs a snapshot controller.
     *
     * @param parent Parent QObject.
     */
    explicit SnapshotController(QObject* parent = nullptr);

    ~SnapshotController() override = default;

    /**
     * @brief Sets the streaming state.
     *
     * @param streaming True if a stream is currently active.
     */
    void setStreaming(bool streaming);

    /**
     * @brief Returns whether a stream is active.
     */
    [[nodiscard]]
    bool isStreaming() const noexcept;

    /**
     * @brief Requests a snapshot of the current displayed frame.
     *
     * Emits snapshotRequested(). The associated window is responsible for
     * providing the current display frame to the controller.
     */
    void requestSnapshot();

    /**
     * @brief Saves a snapshot image.
     *
     * The image is saved according to the snapshot preferences given to
     * setSnapshotPreferences(). A copy of these preferences is taken when the
     * snapshot is queued.
     *
     * @param image Image to save.
     */
    void saveSnapshot(const QImage& image);

    /**
     * @brief Saves a snapshot image together with its segmentation mask.
     *
     * The mask is saved next to the image as a lossless 8-bit PNG named after
     * it, with a "_mask" suffix. A null mask is ignored.
     *
     * @param image Image to save.
     * @param mask Segmentation mask (8-bit grayscale, 255 inside, 0 outside).
     */
    void saveSnapshot(const QImage& image, const QImage& mask);

    /**
     * @brief Returns whether the snapshot preferences ask for the mask to be saved too.
     */
    [[nodiscard]]
    bool saveMaskWithSnapshot() const noexcept;

    /**
     * @brief Sets the preferences used for the next snapshots.
     *
     * The controller does not read the application settings itself: the owner
     * gives the preferences once at start-up and again whenever they change.
     *
     * @param preferences Snapshot preferences.
     */
    void setSnapshotPreferences(const SnapshotPreferences& preferences);

signals:

    /**
     * @brief Emitted when a snapshot is requested.
     *
     * The window displaying the current frame should respond by providing
     * the image to save through saveSnapshot().
     */
    void snapshotRequested();

    /**
     * @brief Emitted after a snapshot has been saved.
     */
    void snapshotSaved(const QString& filename);

    /**
     * @brief Emitted when snapshot creation fails.
     */
    void snapshotError(const QString& message);

    /**
     * @brief Emitted when the streaming state changes.
     */
    void streamingChanged(bool streaming);

private:
    bool streaming_{false};

    SnapshotPreferences snapshotPreferences_{};
    SnapshotWorker snapshotWorker_;
};

} // namespace fluvel
