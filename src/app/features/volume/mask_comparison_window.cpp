// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_window.hpp"

#include "any_volume.hpp"
#include "volume_loader.hpp"

#include <QFileInfo>
#include <QProgressDialog>

#include <utility>

namespace fluvel
{

namespace
{

/// Copies the voxels of a volume as a mask: 1 for a voxel that is not 0, else 0.
std::vector<std::uint8_t> binarize(const AnyVolume& volume, std::size_t& inside)
{
    inside = 0;

    return volume.visit(
        [&inside](const auto& owner)
        {
            const auto view = owner.view();

            std::vector<std::uint8_t> voxels(static_cast<std::size_t>(view.width()) *
                                             view.height() * view.depth());

            std::size_t out = 0;

            for (int z = 0; z < view.depth(); ++z)
                for (int y = 0; y < view.height(); ++y)
                {
                    const auto* row = view.data() + z * view.sliceStride() + y * view.rowStride();

                    for (int x = 0; x < view.width(); ++x, ++out)
                    {
                        // Any value other than zero is inside the mask, a float one too.
                        // NOLINTNEXTLINE(clang-diagnostic-float-equal)
                        const bool set = row[x] != 0;
                        voxels[out] = set ? 1 : 0;
                        inside += set;
                    }
                }

            return voxels;
        });
}

} // namespace

MaskComparisonWindow::MaskComparisonWindow(QWidget* parent)
    : MaskComparisonWindowBase(parent)
{
    MaskComparisonConfig config;

    config.defaultSize = QSize(720, 520);
    config.geometryKey = QStringLiteral("ui_geometry/mask_comparison_window");
    config.recentKey = QStringLiteral("history/recent_masks");
    config.directoryKey = QStringLiteral("history/last_volume_directory");

    config.openToolTip = tr("Open a NRRD, MetaImage or NIfTI file. A voxel is inside the mask "
                            "when its value is not 0.");
    config.fileFilter = tr("Volumes: NRRD, MetaImage, NIfTI "
                           "(*.nrrd *.nhdr *.mha *.mhd *.nii *.nii.gz);;All files (*)");

    config.diceToolTip = tr("Twice the common voxels divided by the voxels of both masks "
                            "(1 = identical masks, 0 = nothing in common).");
    config.jaccardToolTip = tr("Common voxels divided by the voxels of at least one mask.");
    config.size1Label = tr("Volume of mask 1:");
    config.size2Label = tr("Volume of mask 2:");
    config.size1ToolTip = tr("Volume of the first mask.");
    config.size2ToolTip = tr("Volume of the second mask.");

    config.distanceGroupTitle = tr("Distance between the surfaces");
    config.hausdorffToolTip = tr("Largest distance from a point of the surface of a mask to "
                                 "the surface of the other one, in both directions.");
    config.quantileToolTip =
        tr("The distance under which 95 % of the points of a surface are from the "
           "other surface, in the worse direction: less sensitive to isolated points "
           "than the Hausdorff distance.");
    config.meanLabel = tr("Mean surface distance:");
    config.meanToolTip = tr("Mean distance between the surfaces, in both directions.");

    initialize(config);
}

MaskReadResult MaskComparisonWindow::readMask(const QString& path)
{
    QProgressDialog progress(tr("Loading the mask..."), tr("Cancel"), 0, 100, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(400);

    const auto result = volume_loader::loadVolumeFile(path,
                                                      [&progress](int done, int total)
                                                      {
                                                          progress.setMaximum(total);
                                                          progress.setValue(done);

                                                          return !progress.wasCanceled();
                                                      });

    progress.close();

    MaskReadResult read;

    if (result.cancelled)
    {
        read.cancelled = true;
        return read;
    }

    if (!result.ok())
    {
        read.error = result.error;
        return read;
    }

    const AnyVolume& volume = *result.volume;

    ComparableMask mask;
    mask.name = QFileInfo(path).fileName();
    mask.width = volume.width();
    mask.height = volume.height();
    mask.depth = volume.depth();
    mask.spacing = volume.spacing();
    mask.orientation = {result.geometry.orientation.xToRight,
                        result.geometry.orientation.yToAnterior,
                        result.geometry.orientation.zToSuperior};
    mask.origin = result.geometry.origin;
    mask.voxels = std::make_shared<const std::vector<std::uint8_t>>(binarize(volume, mask.inside));

    read.mask = std::move(mask);

    return read;
}

QString MaskComparisonWindow::slotInfoText(const ComparableMask& mask) const
{
    return tr("%1 x %2 x %3 voxels, %4 voxels inside")
        .arg(mask.width)
        .arg(mask.height)
        .arg(mask.depth)
        .arg(mask.inside);
}

QString MaskComparisonWindow::sizeProblem(const ComparableMask& first,
                                          const ComparableMask& second) const
{
    return tr("The masks must have the same size: %1 x %2 x %3 and %4 x %5 x %6.")
        .arg(first.width)
        .arg(first.height)
        .arg(first.depth)
        .arg(second.width)
        .arg(second.height)
        .arg(second.depth);
}

bool MaskComparisonWindow::spacingIsKnown() const
{
    const ComparableMask* first = mask(0);

    return first && !(first->spacing == fluvel_ip::VoxelSpacing{});
}

QString MaskComparisonWindow::distanceText(double value) const
{
    const QString number = QString::number(value, 'f', 2);

    return spacingIsKnown() ? tr("%1 mm").arg(number) : tr("%1 voxels").arg(number);
}

QString MaskComparisonWindow::sizeText(double size, std::size_t voxels) const
{
    if (!spacingIsKnown())
        return tr("%1 voxels").arg(voxels);

    return tr("%1 mm³ (%2 voxels)").arg(QString::number(size, 'f', 1)).arg(voxels);
}

} // namespace fluvel
