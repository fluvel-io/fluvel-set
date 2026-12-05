// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "mask_comparison_window_base.hpp"

namespace fluvel
{

class MaskOverlayWidget;

/**
 * @brief Window comparing two masks (binary images) with overlap and distance measures.
 *
 * The user opens two mask images, for example the mask saved with a snapshot and a reference
 * drawn by hand. A pixel is inside a mask when its value is not 0. The masks must have the same
 * size: the mask of a snapshot has the size of the image processed by the algorithm, so two masks
 * of the same image must be made with the same downscale factor. The distances are in pixels.
 * See MaskComparisonWindowBase for the rules and the measures.
 *
 * Next to the measures, a picture shows the two masks one over the other, in three colors, to see
 * where they differ.
 */
class ImageMaskComparisonWindow : public MaskComparisonWindowBase
{
    Q_OBJECT

public:
    explicit ImageMaskComparisonWindow(QWidget* parent = nullptr);

protected:
    MaskReadResult readMask(const QString& path) override;
    QString slotInfoText(const ComparableMask& mask) const override;
    QString sizeProblem(const ComparableMask& first, const ComparableMask& second) const override;
    QString distanceText(double value) const override;
    QString sizeText(double size, std::size_t voxels) const override;
    QWidget* createPreview() override;
    void masksChanged() override;

private:
    MaskOverlayWidget* preview_{nullptr};
};

} // namespace fluvel
