// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "image_processing_worker.hpp"

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#include "image_file_reader.hpp"
#include "point_layer.hpp"
#endif

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>

#include <cstddef>
#include <deque>

namespace fluvel
{

/**
 * @brief High-level controller for image-based processing.
 *
 * ImageController acts as the bridge between the user interface and
 * the image-processing backend.
 *
 * Responsibilities include:
 * - loading images from disk
 * - applying preprocessing operations (downscaling, filtering)
 * - configuring and driving the active contour worker
 * - forwarding processed images and contour updates to the UI
 * - managing the processing lifecycle (restart, pause, step, convergence)
 *
 * This class is intended to run in the Qt main thread and coordinates
 * all image-processing operations for a static image session.
 *
 * @note This class is intended to run in the Qt main thread.
 */
class ImageController : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Construct an ImageController with initial session settings.
     */
    ImageController(const ImageSessionSettings& session, QObject* parent);

    /**
     * @brief Sets the reader of the DICOM files.
     *
     * DICOM is read by the volume session: the image window gives its reader here when the
     * application is built with it. Without a reader, a DICOM file is read by QImageReader, which
     * refuses it.
     *
     * @param reader Reads a DICOM file as an 8-bit image (may be empty).
     */
    void setDicomReader(ImageFileReader reader);

    /**
     * @brief Load an image from disk.
     *
     * @param path Path to the image file.
     */
    void loadImage(const QString& path);

    /// Takes an image already decoded as the input, e.g. from a content URI.
    void setImage(const QImage& image, const QString& name);

    /**
     * @brief Update processing configuration.
     */
    void onImageSettingsChanged(const fluvel::ImageSessionSettings& session);

    /**
     * @brief Update display configuration.
     */
    void onImageDisplaySettingsChanged(const fluvel::DisplayConfig& display);

    /**
     * @brief Restart processing from initial state.
     */
    void restart();

    /**
     * @brief Toggle pause/resume of the algorithm.
     */
    void togglePause();

    /**
     * @brief Execute a single iteration of the algorithm.
     */
    void step();

    /**
     * @brief Run the algorithm until convergence.
     */
    void converge();

    /**
     * @brief Asks for the current segmentation.
     *
     * Asynchronous: the answer is sent by segmentationReady().
     */
    void requestSegmentation();

signals:
    /// Emitted when an error occurs (e.g. failed image load).
    void errorOccurred(const QString& msg);

    /// Emitted when a warning occurs.
    void warningOccurred(const QString& msg);

    /// Emitted when an image is successfully opened.
    void imageOpened(const QString& path);

    /// Emitted when the input image is ready.
    void inputImageReady(const QImage& inputImage);

    /// Emitted when the displayed image is updated.
    void displayedImageReady(const QImage& displayed);

    /// Emitted when the contour layers are updated (UI representation, styled).
    void contourUpdated(const QVector<fluvel::PointLayer>& layers);

    /**
     * @brief Answer to requestSegmentation().
     *
     * @param mask Segmentation mask (8-bit, 255 inside, 0 outside), at the size
     *        of the image processed by the algorithm. Null if there is none.
     * @param layers Styled layers of the contours of the same state as the
     *        mask, as they are displayed.
     */
    void segmentationReady(const QImage& mask, const QVector<fluvel::PointLayer>& layers);

    /// Emitted when worker state changes.
    void stateChanged(fluvel::WorkerState state);

    /// Emitted with textual diagnostics information.
    void textDiagnosticsUpdated(QString string);

private:
    /// Handle processed image from worker.
    void onProcessedImageReady(const QImage& processed, quint64 generation);

    /// Handle contour update from worker (core representation).
    void onContourUpdated(const fluvel_ip::Contour& outerContour,
                          const fluvel_ip::Contour& innerContour);

    /// Handle the segmentation sent by the worker.
    void onResultReady(const QImage& mask, const fluvel_ip::Contour& outerContour,
                       const fluvel_ip::Contour& innerContour);

    /// Handle worker state change.
    void onStateChanged(fluvel::WorkerState state);

    /// Handle diagnostics update from worker.
    void onDiagnosticsUpdated(const fluvel_ip::ContourDiagnostics& diag, bool streaming);

    /// Takes @p img (read from @p path) as the input image and starts again from it.
    void setInputImage(const QImage& img, const QString& path);

    /// Apply downscaling to the input image if enabled.
    void downscaleImage();

    /// Reinitialize the worker with current configuration.
    bool reinitializeWorker();

    /// Builds the styled layers of the last contour with the current configuration.
    [[nodiscard]] QVector<PointLayer> currentLayers() const;

    /// Refresh displayed image and overlays.
    void refreshView();

    /// Original input image.
    QImage inputImage_;

    /// Downscaled image used for processing.
    QImage downscaledImage_;

    /// Last processed image.
    QImage processedImage_;

    /// Generation of the last initialization requested to the worker: its
    /// processed image is the only one to display.
    quint64 initGeneration_{0};

    /// Display configuration.
    DisplayConfig displayConfig_{};

    /// Last contours, kept to restyle them when the display configuration changes.
    /// Step count and compute time of the previous diagnostics update.
    int lastStepCount_{0};
    double lastComputeSec_{0.0};

    /// Number of updates averaged in the diagnostics while the run is streamed.
    static constexpr std::size_t kSmoothingWindow{120};

    /// Minimum delay between two refreshes of the smoothed values (ms), so
    /// that the digits stay readable.
    static constexpr qint64 kSmoothedRefreshMs{300};

    /// One diagnostics update received while streaming.
    struct StreamSample
    {
        std::size_t contourSize{0};
        int steps{0};
        double sec{0.0};
    };

    /// Sliding window of the last updates received while streaming.
    std::deque<StreamSample> window_;

    /// Smoothed values currently displayed, refreshed at most every kSmoothedRefreshMs.
    QElapsedTimer smoothedTimer_;
    QString smoothedSpeed_;
    QString smoothedContour_;

    QVector<QPointF> lastOuterContour_;
    QVector<QPointF> lastInnerContour_;
    bool hasContour_{false};

    /// Processing configuration.
    ImageComputeConfig computeConfig_{};

    /// Active contour processing worker.
    ImageProcessingWorker processingWorker_;

    /// Reads the DICOM files (see setDicomReader()).
    ImageFileReader dicomReader_;
};

} // namespace fluvel
