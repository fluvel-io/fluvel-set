// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "image_mask_comparison_window.hpp"

#include "mask_overlay_widget.hpp"

#include <QFileInfo>
#include <QImage>
#include <QImageReader>

#include <utility>

namespace fluvel
{

ImageMaskComparisonWindow::ImageMaskComparisonWindow(QWidget* parent)
    : MaskComparisonWindowBase(parent)
{
    MaskComparisonConfig config;

    config.defaultSize = QSize(860, 600);
    config.geometryKey = QStringLiteral("ui_geometry/image_mask_comparison_window");
    config.recentKey = QStringLiteral("history/recent_image_masks");
    config.directoryKey = QStringLiteral("history/last_mask_directory");

    config.openToolTip = tr("Open a mask image, for example the mask saved with a snapshot. A "
                            "pixel is inside the mask when its value is not 0.");
    config.fileFilter = tr("Mask images: PNG, BMP, TIFF (*.png *.bmp *.tif *.tiff);;All files (*)");

    config.loadingText = tr("Loading the mask...");
    config.cancelText = tr("Cancel");

    config.diceToolTip = tr("Twice the common pixels divided by the pixels of both masks "
                            "(1 = identical masks, 0 = nothing in common).");
    config.jaccardToolTip = tr("Common pixels divided by the pixels of at least one mask.");
    config.size1Label = tr("Area of mask 1:");
    config.size2Label = tr("Area of mask 2:");
    config.size1ToolTip = tr("Area of the first mask.");
    config.size2ToolTip = tr("Area of the second mask.");

    config.distanceGroupTitle = tr("Distance between the contours");
    config.hausdorffToolTip = tr("Largest distance from a point of the contour of a mask to "
                                 "the contour of the other one, in both directions.");
    config.quantileToolTip =
        tr("The distance under which 95 % of the points of a contour are from the "
           "other contour, in the worse direction: less sensitive to isolated points "
           "than the Hausdorff distance.");
    config.meanLabel = tr("Mean contour distance:");
    config.meanToolTip = tr("Mean distance between the contours, in both directions.");

    initialize(config);
}

QWidget* ImageMaskComparisonWindow::createPreview()
{
    preview_ = new MaskOverlayWidget(this);
    return preview_;
}

void ImageMaskComparisonWindow::masksChanged()
{
    const ComparableMask* first = mask(0);
    const ComparableMask* second = mask(1);

    const ComparableMask* any = first ? first : second;

    if (!any)
    {
        preview_->clear();
        return;
    }

    // The two masks have the same size: it was checked when the second one was opened.
    preview_->setMasks(any->width, any->height, first ? first->voxels : nullptr,
                       second ? second->voxels : nullptr);
}

MaskReader ImageMaskComparisonWindow::maskReader() const
{
    // Run in a thread of the pool: nothing of the window is used. An image is read at once, with
    // no progress to report.
    return [](const QString& path, const MaskReadProgress&)
    {
        MaskReadResult read;

        QImageReader reader(path);
        reader.setAutoTransform(false);

        QImage image = reader.read();

        if (image.isNull())
        {
            read.error = tr("%1 cannot be read as an image: %2")
                             .arg(QFileInfo(path).fileName(), reader.errorString());
            return read;
        }

        // 16 bits per pixel, so that a value of an image with more than 8 bits is not lost.
        image = image.convertToFormat(QImage::Format_Grayscale16);

        ComparableMask mask;
        mask.name = QFileInfo(path).fileName();
        mask.width = image.width();
        mask.height = image.height();
        mask.depth = 1;

        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(mask.width) * mask.height);
        std::size_t out = 0;

        for (int y = 0; y < mask.height; ++y)
        {
            const auto* line = reinterpret_cast<const quint16*>(image.constScanLine(y));

            for (int x = 0; x < mask.width; ++x, ++out)
            {
                const bool set = line[x] != 0;
                pixels[out] = set ? 1 : 0;
                mask.inside += set;
            }
        }

        mask.voxels = std::make_shared<const std::vector<std::uint8_t>>(std::move(pixels));

        read.mask = std::move(mask);

        return read;
    };
}

QString ImageMaskComparisonWindow::slotInfoText(const ComparableMask& mask) const
{
    return tr("%1 x %2 pixels, %3 pixels inside").arg(mask.width).arg(mask.height).arg(mask.inside);
}

QString ImageMaskComparisonWindow::sizeProblem(const ComparableMask& first,
                                               const ComparableMask& second) const
{
    return tr("The masks must have the same size: %1 x %2 and %3 x %4. The masks of an image "
              "processed with different downscale factors do not have the same size.")
        .arg(first.width)
        .arg(first.height)
        .arg(second.width)
        .arg(second.height);
}

QString ImageMaskComparisonWindow::distanceText(double value) const
{
    return tr("%1 pixels").arg(QString::number(value, 'f', 2));
}

QString ImageMaskComparisonWindow::sizeText(double, std::size_t voxels) const
{
    return tr("%1 pixels").arg(voxels);
}

} // namespace fluvel
