// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "processing_worker_types.hpp"

#ifndef Q_MOC_RUN
#include "any_volume.hpp"
#include "application_settings_types.hpp"
#include "dicom_loader.hpp"
#include "volume_geometry.hpp"
#include "volume_loader.hpp"
#include "volume_processing_worker.hpp"
#include "volume_writer.hpp"
#endif

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace fluvel
{

/**
 * @brief Controller of the volume session.
 *
 * VolumeController is the bridge between the volume window and the volume backend, as
 * ImageController is for the image session and VideoController for the video session. It holds
 * the state of the session and has no widget:
 * - loading a volume (files, folders, DICOM series, raw files), with its geometry
 * - choosing the volume shown (the loaded one or the one prepared for the segmentation)
 * - driving the active contour worker (restart, pause, step, converge)
 * - the orientation of the volume, which the user can change after the loading
 * - writing the segmentation as a mask
 *
 * The window shows what the signals send and calls the slots on the actions of the user. What
 * needs the user during a loading (a progress dialog, the choice of a DICOM series) is given as
 * callbacks, so that the loading itself stays here.
 *
 * The voxels (AnyVolume) never depend on the geometry (VolumeGeometry): the views receive both.
 *
 * The orientation of a loaded volume is, in this order:
 * - NRRD, MetaImage, NIfTI: the one chosen before for the file (VolumeGeometryStore), else the
 *   one of the file, else as stored (the default VolumeOrientation, no axis flipped)
 * - a folder of images or a multi-page file: the one chosen before, else as stored
 * - a raw file: the one chosen before, kept with its other parameters (RawVolumeStore), else as
 *   stored
 * - DICOM: always the one of the file. The orientation of each image is part of the standard
 *   (Image Orientation (Patient)) and reliable: a choice of the user applies to the session only,
 *   is never remembered, and a DICOM file or series never opens with a remembered one.
 *
 * The spacing follows the same rules, with 1 along each axis instead of "as stored" (DICOM: Pixel
 * Spacing and the distance between the slices). Changing it gives a new volume that shares the
 * voxels (AnyVolume::withSpacing()), and the segmentation is prepared again, since the
 * preprocessing depends on it.
 *
 * @note This class is intended to run in the Qt main thread.
 */
class VolumeController : public QObject
{
    Q_OBJECT

public:
    /// Chooses one of the series of a DICOM folder (several of them can be opened): its index,
    /// or std::nullopt to cancel.
    using SeriesChooser =
        std::function<std::optional<int>(const std::vector<dicom_loader::Series>& series)>;

    /**
     * @brief Constructs the controller with the settings of the session.
     */
    explicit VolumeController(const VolumeSessionSettings& session, QObject* parent = nullptr);

    ~VolumeController() override;

    /**
     * @name Loading
     *
     * A loading reads the files in a thread of the pool (QPromise, QFuture), so that the
     * interface stays responsive on a large volume. Each call is followed by loadingStarted(),
     * loadingProgress() while the files are read, then loadingFinished(); on success the volume
     * has become the one of the session and volumeOpened() was emitted before, on failure
     * errorOccurred() follows. A cancelled loading (see cancelLoading()) reports nothing else.
     *
     * One loading at a time: a call during a loading is ignored (see isLoading()).
     * @{
     */

    /// Loads a volume file: NRRD, MetaImage, NIfTI or a DICOM file.
    void loadVolumeFile(const QString& path);

    /// Loads a raw file, described by @p parameters, which are remembered for the next time.
    void loadRawVolume(const QString& path, const volume_loader::RawParameters& parameters);

    /**
     * @brief Loads the images of a folder as slices, or one of its DICOM series.
     *
     * The folder is looked through in the thread too (the headers of a long DICOM series take a
     * moment); @p chooseSeries is then called in the thread of the controller, when several series
     * can be opened, before the series is read.
     */
    void loadFolder(const QString& folder, const SeriesChooser& chooseSeries);

    /// Loads images (or the pages of a single multi-page file) as slices.
    void loadImageSeries(const QStringList& files, const QString& sourceName);

    /**
     * @brief Stops the loading in progress: the volume of the session stays.
     *
     * The reading stops at its next slice. Looking through a DICOM folder cannot be stopped: its
     * result is then ignored.
     */
    void cancelLoading();

    /// True from loadingStarted() to loadingFinished().
    [[nodiscard]]
    bool isLoading() const noexcept
    {
        return loading_;
    }

    /**
     * @brief Loads the demo volume embedded in the application, or a synthetic one when it
     *        cannot be read.
     *
     * Read at once, in the calling thread: it is small, and the window starts with it.
     *
     * @return True when the demo volume was loaded (false for the synthetic one).
     */
    bool loadDemoVolume();

    /** @} */

    /// Parameters a raw file was last loaded with, if any (see RawVolumeStore).
    [[nodiscard]]
    std::optional<volume_loader::RawParameters> previousRawParameters(const QString& path) const;

    /**
     * @brief Replaces the volume of the session.
     *
     * The segmentation of the previous volume is abandoned and the new one is prepared.
     *
     * @param volume The volume.
     * @param geometry Where it lies relative to the patient.
     * @param sourceName Where it comes from (file or folder name), for the name of the mask.
     */
    void setVolume(std::shared_ptr<const AnyVolume> volume, const VolumeGeometry& geometry,
                   const QString& sourceName = {});

    /// The volume as loaded (null before the first one).
    [[nodiscard]]
    const std::shared_ptr<const AnyVolume>& volume() const noexcept
    {
        return volume_;
    }

    /// The volume shown: the loaded one, or the one prepared for the segmentation.
    [[nodiscard]]
    const std::shared_ptr<const AnyVolume>& shownVolume() const noexcept
    {
        return shown_;
    }

    [[nodiscard]]
    const VolumeGeometry& geometry() const noexcept
    {
        return geometry_;
    }

    /// Where the volume comes from (file or folder name); empty for the demo volume.
    [[nodiscard]]
    const QString& sourceName() const noexcept
    {
        return sourceName_;
    }

    /// The orientation that the file gives, if it gives one (else the volume is shown as stored
    /// until the user chooses one). It may differ from the orientation in force (see geometry()).
    [[nodiscard]]
    const std::optional<VolumeOrientation>& fileOrientation() const noexcept
    {
        return fileOrientation_;
    }

    /// True when the orientation and the spacing chosen with setOrientation() and setSpacing() are
    /// remembered for the next opening of the same file or folder (not for DICOM, whose geometry
    /// is reliable).
    [[nodiscard]]
    bool orientationRemembered() const noexcept
    {
        return !sourcePath_.isEmpty();
    }

    /**
     * @brief Changes where the volume lies relative to the patient.
     *
     * Only the display and the geometry of a written mask change: the voxels and the
     * segmentation, which works on their indices, are kept. The orientation is remembered for
     * the file or folder of the volume (see orientationRemembered()); the orientation of the file
     * (see fileOrientation()) forgets the one remembered.
     */
    void setOrientation(const VolumeOrientation& orientation);

    /// The spacing that the file gives, if it gives one (else the spacing is 1 along each axis
    /// until the user chooses one). It may differ from the spacing in force.
    [[nodiscard]]
    const std::optional<fluvel_ip::VoxelSpacing>& fileSpacing() const noexcept
    {
        return fileSpacing_;
    }

    /**
     * @brief Changes the distance between the voxels along each axis, in millimeters.
     *
     * The views show the same voxels with the new proportions, and a mask written afterwards has
     * this spacing. The preprocessing depends on it, so the segmentation is prepared again. The
     * spacing is remembered like the orientation (see setOrientation()).
     */
    void setSpacing(const fluvel_ip::VoxelSpacing& spacing);

    /// The boundaries of the last state of the segmentation (null when there is none).
    [[nodiscard]]
    const VolumeContour& contour() const noexcept
    {
        return lastContour_;
    }

    /**
     * @brief The inside of the contour last received (null when there is none).
     *
     * It is the one of the contour shown when the contour is still. While it runs, it is only
     * kept up to date when it is wanted (see setInsideWhileRunning()).
     */
    [[nodiscard]]
    const VolumeInside& inside() const noexcept
    {
        return lastInside_;
    }

    /// True when there is a segmentation to write (see exportMask()).
    [[nodiscard]]
    bool hasSegmentation() const noexcept
    {
        return lastContour_ != nullptr && volume_ != nullptr;
    }

    /// True while a mask is being exported (see exportMask()).
    [[nodiscard]]
    bool isExporting() const noexcept
    {
        return pendingExport_.has_value();
    }

    /**
     * @brief Whether the inside of the contour is wanted while the contour runs.
     *
     * The window wants it while it shows the 3D view, which draws it. Otherwise the worker only
     * sends it when the contour stops (see VolumeProcessingWorker).
     */
    void setInsideWhileRunning(bool wanted);

    /**
     * @brief Writes the inside of the contour as a volume of 0 and 1, with the size and the
     *        geometry of the loaded volume.
     *
     * Asynchronous, as the result of the image session: the inside of the current state is asked
     * to the worker, so that a mask written while the contour runs is the one of that moment.
     * It is then brought to the size of the volume and written in a thread of the pool (a large
     * mask takes a moment to write). The answer is maskExported(). One export at a time: a call
     * during an export is ignored.
     */
    void exportMask(const QString& path, volume_formats::FileFormat format);

    /// Start again from the initial contour, then run interactively.
    void restart();

    /// Pause the execution, or resume it.
    void togglePause();

    /// Advance by one iteration.
    void step();

    /// Run until a stopping condition.
    void converge();

    /// New computation settings: the segmentation starts again.
    void onComputeSettingsChanged(const VolumeComputeConfig& compute);

    /// New display settings: the volume shown may change.
    void onDisplaySettingsChanged(const DisplayConfig& display);

signals:
    /// A loading failed.
    void errorOccurred(const QString& message);

    /// A loading starts (see the Loading group).
    void loadingStarted();

    /// The files of a loading are being read: @p done slices out of @p total.
    void loadingProgress(int done, int total);

    /// A loading ended: @p loaded is true when its volume is the one of the session.
    void loadingFinished(bool loaded);

    /**
     * @brief A volume was loaded and is now the one of the session.
     *
     * @param sourceName Where it comes from.
     * @param note What the user should know about it (empty when nothing).
     */
    void volumeOpened(const QString& sourceName, const QString& note);

    /// The volume of the session was replaced (see setVolume()).
    void volumeChanged();

    /**
     * @brief The volume to show changed.
     *
     * @param volume The volume shown (see shownVolume()).
     * @param geometry Where it lies relative to the patient.
     * @param keepPosition True when the views should keep the point they show (the same volume,
     *                     prepared or not), false for a new volume.
     */
    void shownVolumeChanged(std::shared_ptr<const fluvel::AnyVolume> volume,
                            const fluvel::VolumeGeometry& geometry, bool keepPosition);

    /// The orientation of the volume changed (see setOrientation()): the views show the same
    /// volume, which lies otherwise.
    void orientationChanged(const fluvel::VolumeOrientation& orientation);

    /// The spacing of the volume changed (see setSpacing()); the volume to show follows.
    void spacingChanged(const fluvel_ip::VoxelSpacing& spacing);

    /// The boundaries of a new state of the segmentation; null when there is none (a new
    /// volume, new settings).
    void contourUpdated(fluvel::VolumeContour contour);

    /// The inside of the contour of a new state (see inside()); null when there is none.
    void insideUpdated(fluvel::VolumeInside inside);

    /// Answer to exportMask(): @p problem is empty on success, else what went wrong.
    void maskExported(const QString& path, const QString& problem);

    /// The volume prepared for the segmentation differs from the loaded one, or no longer.
    void preprocessingAvailableChanged(bool available);

    /// The segmentation of the volume is being prepared.
    void segmentationPreparing();

    /// The preparation of the segmentation failed.
    void segmentationFailed(const QString& message);

    /// The state of the worker changed.
    void stateChanged(fluvel::WorkerState state);

    /// Diagnostics of the segmentation (see VolumeProcessingWorker::diagnosticsUpdated()).
    void diagnosticsUpdated(const fluvel_ip::ContourDiagnostics& diagnostics, bool streaming);

private:
    /// Where a loaded volume comes from, to remember the orientation chosen for it.
    enum class SourceKind
    {
        None,   ///< Nothing to remember (a DICOM series, the demo volume).
        File,   ///< A volume file or a single image file (see VolumeGeometryStore).
        Folder, ///< A folder of images (see VolumeGeometryStore).
        Raw     ///< A raw file (see RawVolumeStore, which keeps its other parameters).
    };

    /// What a loading has to know once its files are read.
    struct PendingLoad
    {
        QString sourceName;
        SourceKind kind{SourceKind::None};
        QString sourcePath;

        /// The parameters of a raw file, remembered once it is loaded.
        std::optional<volume_loader::RawParameters> raw;
    };

    /// What the thread finds in a folder (see loadFolder()).
    struct FolderScan
    {
        bool dicom{false};
        QStringList images;
        dicom_loader::Scan scan;
    };

    /// A reading of the files (see the Loading group): run in a thread of the pool.
    using ReadJob = std::function<volume_loader::Result(const volume_loader::ProgressCallback&)>;

    /// Starts a loading: loadingStarted(). False when one is already in progress.
    bool beginLoading();

    /// Ends a loading: loadingFinished(), then errorOccurred() when @p error is not empty.
    void endLoading(bool loaded, const QString& error = {});

    /// Reads the files in a thread of the pool, then takes the volume (see onReadFinished()).
    void startReading(ReadJob read, PendingLoad pending);

    /// The files are read: the volume becomes the one of the session.
    void onReadFinished();

    /// The folder was looked through (see loadFolder()): reads its images or a DICOM series.
    void onScanFinished();

    /**
     * @brief Makes the volume of a successful loading the one of the session.
     *
     * The orientation chosen before for the source replaces the one of the file.
     *
     * @return An empty string on success, else what went wrong.
     */
    QString takeLoaded(volume_loader::Result result, const QString& sourceName, SourceKind kind,
                       const QString& sourcePath);

    /// See setVolume(), with where the volume comes from (see fileOrientation(), fileSpacing()
    /// and orientationRemembered()).
    void replaceVolume(std::shared_ptr<const AnyVolume> volume, const VolumeGeometry& geometry,
                       const QString& sourceName,
                       const std::optional<VolumeOrientation>& fileOrientation,
                       const std::optional<fluvel_ip::VoxelSpacing>& fileSpacing, SourceKind kind,
                       const QString& sourcePath);

    /// Asks the worker to prepare the segmentation of the volume.
    void initializeSegmentation();

    /// Forgets the segmentation.
    void clearSegmentation();

    /// Chooses the volume shown from the display settings.
    void updateShownVolume(bool keepPosition);

    VolumeComputeConfig compute_;
    DisplayConfig display_;

    std::shared_ptr<const AnyVolume> volume_;
    VolumeGeometry geometry_;
    QString sourceName_;
    std::optional<VolumeOrientation> fileOrientation_;
    std::optional<fluvel_ip::VoxelSpacing> fileSpacing_;

    /// The file or folder that the orientation is remembered for (empty: none), and its kind.
    QString sourcePath_;
    SourceKind sourceKind_{SourceKind::None};

    /// The volume that the algorithm works on, sent by the worker: volume_ itself, or the volume
    /// prepared for it (downscaled, with noise, filtered).
    std::shared_ptr<const AnyVolume> processed_;

    /// The volume shown: volume_ or processed_.
    std::shared_ptr<const AnyVolume> shown_;

    /**
     * @brief Writes an inside of the segmentation as a mask of the size of the volume (see
     *        exportMask()). Run in a thread of the pool: it only uses its arguments.
     *
     * @return An empty string on success, else what went wrong.
     */
    [[nodiscard]]
    static QString writeMask(const QString& path, volume_formats::FileFormat format,
                             const volume_formats::MaskGeometry& geometry,
                             const VolumeInsideData& inside);

    /// Answer of the worker to an export (see exportMask()): the mask is written.
    void onResultReady(const VolumeInside& inside, quint64 generation);

    /// The mask of an export is written (see exportMask()).
    void onMaskWritten();

    /// An export waiting for the inside of the worker.
    struct PendingExport
    {
        QString path;
        volume_formats::FileFormat format;
        quint64 generation{0};
    };

    VolumeContour lastContour_;
    VolumeInside lastInside_;
    std::optional<PendingExport> pendingExport_;
    QFutureWatcher<QString> exportWatcher_;

    std::unique_ptr<VolumeProcessingWorker> worker_;

    // Loading (see the Loading group).
    bool loading_{false};
    PendingLoad pending_;
    QFutureWatcher<volume_loader::Result> readWatcher_;
    QFutureWatcher<FolderScan> scanWatcher_;
    QString scannedFolder_;
    SeriesChooser chooseSeries_;

    /// Generation of the last request to the worker: the results of older ones are ignored.
    quint64 requestedGeneration_{0};
};

} // namespace fluvel
