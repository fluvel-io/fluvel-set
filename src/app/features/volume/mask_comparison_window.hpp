// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "mask_comparison_window_base.hpp"

namespace fluvel
{

/**
 * @brief Window comparing two masks (binary volumes) with overlap and distance measures.
 *
 * The user opens two volume files (NRRD, MetaImage or NIfTI), for example the segmentation
 * exported by the application and a reference. A voxel is inside a mask when its value is not 0.
 * See MaskComparisonWindowBase for the rules and the measures.
 */
class MaskComparisonWindow : public MaskComparisonWindowBase
{
    Q_OBJECT

public:
    explicit MaskComparisonWindow(QWidget* parent = nullptr);

protected:
    MaskReadResult readMask(const QString& path) override;
    QString slotInfoText(const ComparableMask& mask) const override;
    QString sizeProblem(const ComparableMask& first, const ComparableMask& second) const override;
    QString distanceText(double value) const override;
    QString sizeText(double size, std::size_t voxels) const override;

private:
    /// Tells whether the voxels have a known spacing (otherwise the unit is the voxel).
    bool spacingIsKnown() const;
};

} // namespace fluvel
