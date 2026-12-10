// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_controller.hpp"

#include "dicom_file.hpp"
#include "file_utils.hpp"
#include "raw_volume_store.hpp"
#include "run_in_pool.hpp"
#include "volume_geometry_store.hpp"

#include <QFileInfo>
#include <QPromise>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace fluvel
{

namespace
{

/// Demo volume embedded in the application (see resources/data/MRHead.README.md).
constexpr auto kDemoVolumePath = ":/data/MRHead.nrrd";

/**
 * @brief Builds a synthetic volume (a sphere with a cavity and a box).
 *
 * Used when the embedded demo volume cannot be read.
 */
fluvel_ip::VolumeOwner<std::uint8_t> makeTestVolume(int size)
{
    size = std::max(size, 8);

    fluvel_ip::VolumeOwner<std::uint8_t> volume(size, size, size, 20);

    const double c = (size - 1) / 2.0;
    const double outer = size * 0.36;
    const double inner = size * 0.20;

    for (int z = 0; z < size; ++z)
    {
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                const double dx = x - c;
                const double dy = y - c;
                const double dz = z - c;
                const double r2 = dx * dx + dy * dy + dz * dz;

                std::uint8_t value = 20;

                if (r2 <= inner * inner)
                    value = 90; // cavity
                else if (r2 <= outer * outer)
                    value = 220; // shell

                // Off-center box, to tell the three orientations apart.
                if (x > size * 0.70 && y < size * 0.35 && z > size * 0.15 && z < size * 0.45)
                    value = 160;

                volume.at(x, y, z) = value;
            }
        }
    }

    return volume;
}

/// The spacing that a loaded file gives, if it gives one.
std::optional<fluvel_ip::VoxelSpacing> fileSpacingOf(const volume_loader::Result& result)
{
    if (!result.spacingGiven || !result.volume)
        return std::nullopt;

    return result.volume->spacing();
}

/// The orientation that a loaded file gives, if it gives one.
std::optional<VolumeOrientation> fileOrientationOf(const volume_loader::Result& result)
{
    if (!result.orientationGiven)
        return std::nullopt;

    return result.geometry.orientation;
}

} // namespace

VolumeController::VolumeController(const VolumeSessionSettings& session, QObject* parent)
    : QObject(parent)
    , compute_(session.compute)
    , display_(session.display)
    , worker_(std::make_unique<VolumeProcessingWorker>())
{
    // The results of the loadings come back in this thread (see the Loading group).
    connect(&readWatcher_, &QFutureWatcherBase::progressValueChanged, this,
            [this](int done)
            {
                emit loadingProgress(done, readWatcher_.progressMaximum());
            });

    connect(&readWatcher_, &QFutureWatcherBase::finished, this, &VolumeController::onReadFinished);
    connect(&scanWatcher_, &QFutureWatcherBase::finished, this, &VolumeController::onScanFinished);
    connect(&exportWatcher_, &QFutureWatcherBase::finished, this, &VolumeController::onMaskWritten);

    connect(worker_.get(), &VolumeProcessingWorker::processedVolumeReady, this,
            [this](const ProcessedVolume& volume, quint64 generation)
            {
                // The volume may have been replaced since the request.
                if (generation != requestedGeneration_)
                    return;

                processed_ = volume;

                // The choice of the image only matters when the volume has been changed.
                emit preprocessingAvailableChanged(processed_ && processed_ != volume_);

                updateShownVolume(true);
            });

    connect(worker_.get(), &VolumeProcessingWorker::contourUpdated, this,
            [this](const VolumeContour& contour, quint64 generation)
            {
                // The volume may have been replaced since the request.
                if (generation == requestedGeneration_)
                {
                    lastContour_ = contour;
                    emit contourUpdated(contour);
                }

                // The worker computes the next frame once this one is shown: the receivers of
                // the signal (direct connections) have shown it.
                worker_->acknowledgeFrame();
            });

    connect(worker_.get(), &VolumeProcessingWorker::insideUpdated, this,
            [this](const VolumeInside& inside, quint64 generation)
            {
                if (generation == requestedGeneration_)
                {
                    lastInside_ = inside;
                    emit insideUpdated(inside);
                }
            });

    connect(worker_.get(), &VolumeProcessingWorker::resultReady, this,
            &VolumeController::onResultReady);

    connect(worker_.get(), &VolumeProcessingWorker::diagnosticsUpdated, this,
            [this](const fluvel_ip::ContourDiagnostics& d, bool streaming, quint64 generation)
            {
                if (generation == requestedGeneration_)
                    emit diagnosticsUpdated(d, streaming);
            });

    connect(worker_.get(), &VolumeProcessingWorker::stateChanged, this,
            &VolumeController::stateChanged);

    connect(worker_.get(), &VolumeProcessingWorker::initializationFailed, this,
            [this](quint64 generation, const QString& message)
            {
                if (generation == requestedGeneration_)
                    emit segmentationFailed(message);
            });
}

VolumeController::~VolumeController()
{
    // A reading in progress stops at its next slice; its thread only holds its promise, not this
    // controller, so nothing waits for it.
    readWatcher_.cancel();
    scanWatcher_.cancel();
}

bool VolumeController::beginLoading()
{
    if (loading_)
        return false;

    loading_ = true;
    emit loadingStarted();
    return true;
}

void VolumeController::endLoading(bool loaded, const QString& error)
{
    loading_ = false;
    pending_ = {};
    chooseSeries_ = {};

    emit loadingFinished(loaded);

    if (!error.isEmpty())
        emit errorOccurred(error);
}

void VolumeController::cancelLoading()
{
    readWatcher_.cancel();
    scanWatcher_.cancel();
}

void VolumeController::startReading(ReadJob read, PendingLoad pending)
{
    pending_ = std::move(pending);

    readWatcher_.setFuture(runInPool<volume_loader::Result>(
        [read = std::move(read)](QPromise<volume_loader::Result>& promise)
        {
            // Called by the loader after each slice, in this thread: it reports the progress
            // and stops the reading once the loading is cancelled.
            const volume_loader::ProgressCallback progress = [&promise](int done, int total)
            {
                promise.setProgressRange(0, total);
                promise.setProgressValue(done);

                return !promise.isCanceled();
            };

            promise.addResult(read(progress));
        }));
}

void VolumeController::onReadFinished()
{
    const QFuture<volume_loader::Result> future = readWatcher_.future();

    // Cancelled: the result, if any, is not wanted.
    if (future.isCanceled() || future.resultCount() == 0)
    {
        endLoading(false);
        return;
    }

    volume_loader::Result result = future.result();

    if (result.cancelled)
    {
        endLoading(false);
        return;
    }

    const PendingLoad pending = pending_;

    const QString problem =
        takeLoaded(std::move(result), pending.sourceName, pending.kind, pending.sourcePath);

    // Next time, the dialog starts from these parameters: a wrong voxel type or orientation is
    // fixed without entering the sizes again.
    if (problem.isEmpty() && pending.raw.has_value())
        RawVolumeStore().save(pending.sourcePath, *pending.raw);

    endLoading(problem.isEmpty(), problem);
}

void VolumeController::loadVolumeFile(const QString& path)
{
    if (!beginLoading())
        return;

    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        endLoading(false, problem);
        return;
    }

    // The orientation of a DICOM file is reliable: what the user chooses is not remembered.
    const SourceKind kind = dicom_file::isDicomFile(path) ? SourceKind::None : SourceKind::File;

    startReading(
        [path](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadVolumeFile(path, progress);
        },
        {QFileInfo(path).fileName(), kind, path, std::nullopt});
}

void VolumeController::loadRawVolume(const QString& path,
                                     const volume_loader::RawParameters& parameters)
{
    if (!beginLoading())
        return;

    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        endLoading(false, problem);
        return;
    }

    startReading(
        [path, parameters](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadRaw(path, parameters, progress);
        },
        {QFileInfo(path).fileName(), SourceKind::Raw, path, parameters});
}

void VolumeController::loadFolder(const QString& folder, const SeriesChooser& chooseSeries)
{
    if (!beginLoading())
        return;

    scannedFolder_ = folder;
    chooseSeries_ = chooseSeries;

    // Looking through a long DICOM series reads the header of each image: in the thread too.
    scanWatcher_.setFuture(runInPool<FolderScan>(
        [folder](QPromise<FolderScan>& promise)
        {
            FolderScan found;

            // A folder exported by a scanner holds DICOM images, which are not read as plain
            // images.
            found.dicom = dicom_file::folderHoldsDicom(folder);

            if (found.dicom)
                found.scan = dicom_loader::scanFolder(folder);
            else
                found.images = volume_loader::imageFilesInFolder(folder);

            promise.addResult(std::move(found));
        }));
}

void VolumeController::onScanFinished()
{
    const QFuture<FolderScan> future = scanWatcher_.future();

    if (future.isCanceled() || future.resultCount() == 0)
    {
        endLoading(false);
        return;
    }

    const FolderScan found = future.result();
    const QString folder = scannedFolder_;

    if (!found.dicom)
    {
        if (found.images.isEmpty())
        {
            endLoading(false, tr("No supported image found in this folder."));
            return;
        }

        startReading(
            [images = found.images](const volume_loader::ProgressCallback& progress)
            {
                return volume_loader::loadImageSeries(images, progress);
            },
            {QFileInfo(folder).fileName(), SourceKind::Folder, folder, std::nullopt});
        return;
    }

    const dicom_loader::Scan& scan = found.scan;

    if (!scan.error.isEmpty())
    {
        endLoading(false, scan.error);
        return;
    }

    if (scan.series.empty())
    {
        endLoading(false, tr("No supported image found in this folder."));
        return;
    }

    // The series that can be opened come first: when the first one cannot, none can.
    if (!scan.series.front().canOpen())
    {
        endLoading(false, scan.series.front().problem);
        return;
    }

    const auto openable = std::count_if(scan.series.begin(), scan.series.end(),
                                        [](const dicom_loader::Series& s)
                                        {
                                            return s.canOpen();
                                        });

    int index = 0;

    if (openable > 1 && chooseSeries_)
    {
        const auto choice = chooseSeries_(scan.series);

        if (!choice.has_value())
        {
            endLoading(false);
            return;
        }

        index = *choice;
    }

    const dicom_loader::Series& series = scan.series[static_cast<std::size_t>(index)];

    const QString name =
        series.description.isEmpty() ? QFileInfo(folder).fileName() : series.description;

    // The orientation of a DICOM series is reliable: what the user chooses is not remembered.
    startReading(
        [series](const volume_loader::ProgressCallback& progress)
        {
            return dicom_loader::loadSeries(series, progress);
        },
        {name, SourceKind::None, {}, std::nullopt});
}

void VolumeController::loadImageSeries(const QStringList& files, const QString& sourceName)
{
    if (!beginLoading())
        return;

    if (files.isEmpty())
    {
        endLoading(false, tr("No supported image found in this folder."));
        return;
    }

    if (files.size() == 1)
    {
        if (const QString problem = file_utils::readableFileError(files.first());
            !problem.isEmpty())
        {
            endLoading(false, problem);
            return;
        }
    }

    // A single file is a multi-page file; several files are kept as their folder (see the recent
    // entries of the window).
    const bool single = files.size() == 1;
    const QString sourcePath = single ? files.first() : QFileInfo(files.first()).absolutePath();

    startReading(
        [files](const volume_loader::ProgressCallback& progress)
        {
            return volume_loader::loadImageSeries(files, progress);
        },
        {sourceName, single ? SourceKind::File : SourceKind::Folder, sourcePath, std::nullopt});
}

bool VolumeController::loadDemoVolume()
{
    const auto result = volume_loader::loadVolumeFile(kDemoVolumePath);

    if (result.ok())
    {
        replaceVolume(result.volume, result.geometry, {}, fileOrientationOf(result),
                      fileSpacingOf(result), SourceKind::None, {});
        return true;
    }

    // The embedded volume cannot be read: start on a synthetic one instead.
    setVolume(std::make_shared<const AnyVolume>(makeTestVolume(96)), {});
    return false;
}

std::optional<volume_loader::RawParameters>
VolumeController::previousRawParameters(const QString& path) const
{
    return RawVolumeStore().parametersFor(path);
}

QString VolumeController::takeLoaded(volume_loader::Result result, const QString& sourceName,
                                     SourceKind kind, const QString& sourcePath)
{
    if (!result.ok())
        return result.error;

    // Taken before what the user chose replaces them.
    const auto fileOrientation = fileOrientationOf(result);
    const auto fileSpacing = fileSpacingOf(result);

    // What the user chose for this file or folder replaces what it gives (a raw file is loaded
    // with the orientation and the spacing of its parameters).
    if (kind == SourceKind::File || kind == SourceKind::Folder)
    {
        const auto chosen = VolumeGeometryStore().entryFor(sourcePath);

        if (chosen.orientation.has_value())
            result.geometry.orientation = *chosen.orientation;

        // The voxels are shared, not copied.
        if (chosen.spacing.has_value())
            result.volume = result.volume->withSpacing(*chosen.spacing);
    }

    replaceVolume(result.volume, result.geometry, sourceName, fileOrientation, fileSpacing, kind,
                  sourcePath);

    emit volumeOpened(sourceName, result.note);
    return {};
}

void VolumeController::setVolume(std::shared_ptr<const AnyVolume> volume,
                                 const VolumeGeometry& geometry, const QString& sourceName)
{
    replaceVolume(std::move(volume), geometry, sourceName, std::nullopt, std::nullopt,
                  SourceKind::None, {});
}

void VolumeController::replaceVolume(std::shared_ptr<const AnyVolume> volume,
                                     const VolumeGeometry& geometry, const QString& sourceName,
                                     const std::optional<VolumeOrientation>& fileOrientation,
                                     const std::optional<fluvel_ip::VoxelSpacing>& fileSpacing,
                                     SourceKind kind, const QString& sourcePath)
{
    // A segmentation of the previous volume is abandoned, and its results are ignored.
    worker_->cancel();
    requestedGeneration_ = 0;

    volume_ = std::move(volume);
    geometry_ = geometry;
    sourceName_ = sourceName;

    // Known before volumeChanged(): the receivers show where the orientation comes from.
    fileOrientation_ = fileOrientation;
    fileSpacing_ = fileSpacing;
    sourceKind_ = kind;
    sourcePath_ = kind == SourceKind::None ? QString() : sourcePath;

    processed_.reset();
    shown_.reset();

    emit volumeChanged();

    clearSegmentation();

    emit preprocessingAvailableChanged(false);

    // The source volume is shown until the worker has prepared the volume to segment.
    updateShownVolume(false);

    initializeSegmentation();
}

void VolumeController::setInsideWhileRunning(bool wanted)
{
    worker_->setInsideWhileRunning(wanted);
}

void VolumeController::exportMask(const QString& path, volume_formats::FileFormat format)
{
    if (pendingExport_)
        return;

    if (!hasSegmentation())
    {
        emit maskExported(path, tr("No segmentation available."));
        return;
    }

    pendingExport_ = PendingExport{path, format, requestedGeneration_};

    worker_->requestResult();
}

void VolumeController::onResultReady(const VolumeInside& inside, quint64 generation)
{
    if (!pendingExport_)
        return;

    // Already being written.
    if (exportWatcher_.isRunning())
        return;

    const PendingExport request = *pendingExport_;

    // The volume may have been replaced since the request: its segmentation is gone.
    if (!inside || generation != request.generation || generation != requestedGeneration_ ||
        !volume_)
    {
        pendingExport_.reset();
        emit maskExported(request.path, tr("No segmentation available."));
        return;
    }

    // The size and the geometry of the loaded volume, taken now: the writing does not use the
    // controller, which may be gone or have another volume before it ends.
    volume_formats::MaskGeometry geometry;
    geometry.width = volume_->width();
    geometry.height = volume_->height();
    geometry.depth = volume_->depth();
    geometry.spacing = volume_->spacing();
    geometry.orientation = geometry_.orientation;
    geometry.origin = geometry_.origin;

    exportWatcher_.setFuture(runInPool<QString>(
        [path = request.path, format = request.format, geometry, inside](QPromise<QString>& promise)
        {
            promise.addResult(writeMask(path, format, geometry, *inside));
        }));
}

void VolumeController::onMaskWritten()
{
    if (!pendingExport_)
        return;

    const QString path = pendingExport_->path;
    pendingExport_.reset();

    const QFuture<QString> future = exportWatcher_.future();

    emit maskExported(path, future.resultCount() > 0 ? future.result()
                                                     : tr("No segmentation available."));
}

QString VolumeController::writeMask(const QString& path, volume_formats::FileFormat format,
                                    const volume_formats::MaskGeometry& geometry,
                                    const VolumeInsideData& inside)
{
    const int width = geometry.width;
    const int height = geometry.height;
    const int depth = geometry.depth;

    const auto& extents = inside.extents;

    if (extents[0] <= 0 || extents[1] <= 0 || extents[2] <= 0 || extents[0] > width ||
        extents[1] > height || extents[2] > depth ||
        inside.voxels.size() != static_cast<std::size_t>(extents[0]) *
                                    static_cast<std::size_t>(extents[1]) *
                                    static_cast<std::size_t>(extents[2]))
        return tr("No segmentation available.");

    // The segmentation can be smaller than the volume (downscale): each of its voxels covers a
    // block of voxels, found as the views do (see VolumeSliceView::refreshContour()).
    const auto indexMap = [](int volumeSize, int gridSize)
    {
        std::vector<int> map(static_cast<std::size_t>(volumeSize));
        const double ratio = static_cast<double>(volumeSize) / gridSize;

        for (int i = 0; i < volumeSize; ++i)
            map[static_cast<std::size_t>(i)] = std::min(gridSize - 1, static_cast<int>(i / ratio));

        return map;
    };

    const std::vector<int> mapX = indexMap(width, extents[0]);
    const std::vector<int> mapY = indexMap(height, extents[1]);
    const std::vector<int> mapZ = indexMap(depth, extents[2]);

    const std::size_t rowSize = static_cast<std::size_t>(extents[0]);
    const std::size_t planeSize = rowSize * static_cast<std::size_t>(extents[1]);

    std::vector<std::uint8_t> mask(static_cast<std::size_t>(width) * height * depth);
    std::size_t next = 0;

    for (int z = 0; z < depth; ++z)
    {
        const std::size_t plane =
            static_cast<std::size_t>(mapZ[static_cast<std::size_t>(z)]) * planeSize;

        for (int y = 0; y < height; ++y)
        {
            const std::uint8_t* row =
                inside.voxels.data() + plane +
                static_cast<std::size_t>(mapY[static_cast<std::size_t>(y)]) * rowSize;

            for (int x = 0; x < width; ++x)
                mask[next++] = row[mapX[static_cast<std::size_t>(x)]];
        }
    }

    return volume_formats::writeMask(path, format, geometry, mask);
}

void VolumeController::setOrientation(const VolumeOrientation& orientation)
{
    if (!volume_ || orientation == geometry_.orientation)
        return;

    geometry_.orientation = orientation;

    switch (sourceKind_)
    {
        case SourceKind::File:
        case SourceKind::Folder:
            // Back to the orientation of the file: nothing to remember any more.
            if (orientation == fileOrientation_)
                VolumeGeometryStore().forgetOrientation(sourcePath_);
            else
                VolumeGeometryStore().saveOrientation(sourcePath_, orientation);
            break;

        case SourceKind::Raw:
        {
            // The raw dialog shows it the next time, with the other parameters.
            const RawVolumeStore store;

            if (auto parameters = store.parametersFor(sourcePath_))
            {
                parameters->orientation = orientation;
                store.save(sourcePath_, *parameters);
            }
            break;
        }

        case SourceKind::None:
            break;
    }

    emit orientationChanged(orientation);
}

void VolumeController::setSpacing(const fluvel_ip::VoxelSpacing& spacing)
{
    if (!volume_ || volume_->isEmpty() || spacing == volume_->spacing())
        return;

    switch (sourceKind_)
    {
        case SourceKind::File:
        case SourceKind::Folder:
            // Back to the spacing of the file: nothing to remember any more.
            if (spacing == fileSpacing_)
                VolumeGeometryStore().forgetSpacing(sourcePath_);
            else
                VolumeGeometryStore().saveSpacing(sourcePath_, spacing);
            break;

        case SourceKind::Raw:
        {
            // The file opens with it the next time, with the other parameters.
            const RawVolumeStore store;

            if (auto parameters = store.parametersFor(sourcePath_))
            {
                parameters->spacing = spacing;
                store.save(sourcePath_, *parameters);
            }
            break;
        }

        case SourceKind::None:
            break;
    }

    // The preprocessing depends on the spacing (the size of the Gaussian blur, the weights of
    // the anisotropic diffusion): the segmentation is prepared again. Its results for the volume
    // with the previous spacing are ignored.
    worker_->cancel();
    requestedGeneration_ = 0;

    // The same voxels, shared, with the new spacing.
    volume_ = volume_->withSpacing(spacing);
    processed_.reset();

    clearSegmentation();
    emit preprocessingAvailableChanged(false);
    emit spacingChanged(spacing);

    updateShownVolume(true);
    initializeSegmentation();
}

void VolumeController::restart()
{
    worker_->restart();
}

void VolumeController::togglePause()
{
    worker_->togglePause();
}

void VolumeController::step()
{
    worker_->step();
}

void VolumeController::converge()
{
    worker_->converge();
}

void VolumeController::onComputeSettingsChanged(const VolumeComputeConfig& compute)
{
    compute_ = compute;

    if (!volume_ || volume_->isEmpty())
        return;

    // New algorithm settings are applied right away: the segmentation starts again.
    worker_->cancel();
    requestedGeneration_ = 0;
    clearSegmentation();

    // The worker prepares the volume again (downscale, noise) and sends it back.
    initializeSegmentation();
}

void VolumeController::onDisplaySettingsChanged(const DisplayConfig& display)
{
    display_ = display;

    // The image behind the contour may have changed.
    updateShownVolume(true);
}

void VolumeController::initializeSegmentation()
{
    if (!volume_ || volume_->isEmpty())
        return;

    // The worker publishes the initial contour once ready: the views show it.
    requestedGeneration_ = worker_->initialize(volume_, compute_);

    emit segmentationPreparing();
}

void VolumeController::clearSegmentation()
{
    lastContour_.reset();
    lastInside_.reset();
    emit contourUpdated(nullptr);
    emit insideUpdated(nullptr);
}

void VolumeController::updateShownVolume(bool keepPosition)
{
    const bool preprocessed = display_.background == BackgroundImage::Preprocessed;

    const auto& wanted = (preprocessed && processed_) ? processed_ : volume_;

    if (wanted == shown_)
        return;

    shown_ = wanted;

    // The preprocessed volume lies as the loaded one: the same geometry is shown.
    emit shownVolumeChanged(shown_, geometry_, keepPosition);
}

} // namespace fluvel
