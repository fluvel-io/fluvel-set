// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_geometry.hpp"

#include <QObject>
#include <QString>

#include <optional>

class QComboBox;
class QFormLayout;
class QWidget;

namespace fluvel
{

/**
 * @brief Fields that choose the orientation of a volume, added to a form.
 *
 * A preset (as stored, DICOM, RAS) and one combo box per axis, which tells toward which side of
 * the patient the axis goes. A preset fills the three axes; changing an axis by hand selects the
 * preset it matches, or "Custom", so that the convention in force is always visible. When the
 * file gives an orientation, "From the file" comes first and brings it back.
 *
 * Used by the dialog of a raw file, which says nothing about its orientation, and by the display
 * panel of the volume window, where the orientation of the volume shown changes at once.
 */
class OrientationFields : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief Adds the rows of the fields to @p form.
     *
     * @param form Form that receives the rows.
     * @param parent Widget that owns the combo boxes.
     */
    OrientationFields(QFormLayout* form, QWidget* parent);

    /// Orientation given by the three axes.
    [[nodiscard]]
    VolumeOrientation orientation() const;

    /// Shows @p orientation, with the preset it matches.
    void setOrientation(const VolumeOrientation& orientation);

    /**
     * @brief Gives the orientation of the file, if it gives one.
     *
     * The first preset is then "From the file", named with the convention it matches, which
     * brings this orientation back after a change. The axes shown are kept.
     */
    void setFileOrientation(const std::optional<VolumeOrientation>& orientation);

signals:
    /// The orientation was changed, by a preset or by an axis.
    void orientationChanged();

private:
    /// Fills the axes from the selected preset (nothing for "Custom").
    void applyPreset();

    /// Selects the preset matching the axes, or "Custom", then tells the change.
    void updatePreset();

    /// Selects the preset matching the axes ("From the file" first), or "Custom".
    void selectPreset();

    /// Fills the combo box of the presets.
    void fillPresets();

    /// Name of a preset, from its code (see the codes of the items).
    [[nodiscard]]
    QString presetName(int code) const;

    QComboBox* presetCombo_{nullptr};
    QComboBox* xAxisCombo_{nullptr};
    QComboBox* yAxisCombo_{nullptr};
    QComboBox* zAxisCombo_{nullptr};

    /// Orientation given by the file, if any.
    std::optional<VolumeOrientation> fileOrientation_;
};

} // namespace fluvel
