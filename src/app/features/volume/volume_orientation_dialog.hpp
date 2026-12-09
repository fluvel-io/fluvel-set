// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_geometry.hpp"

#include <QDialog>

#include <optional>

namespace fluvel
{

class OrientationFields;

/**
 * @brief Dialog that changes the orientation of the volume shown.
 *
 * A file may give no orientation (the volume is then shown as stored) or a wrong one. The dialog
 * shows the orientation in force with the same fields as the raw dialog (see OrientationFields)
 * and says whether the file gave it. Only the display and the geometry of a written mask change:
 * the segmentation is kept.
 */
class VolumeOrientationDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @param orientation Orientation in force.
     * @param givenByFile True when the file gave the orientation of the volume.
     * @param remembered True when the choice is remembered for the file or folder.
     * @param parent Parent widget.
     */
    VolumeOrientationDialog(const VolumeOrientation& orientation, bool givenByFile, bool remembered,
                            QWidget* parent = nullptr);

    /// Orientation chosen in the dialog.
    [[nodiscard]]
    VolumeOrientation orientation() const;

    /**
     * @brief Shows the dialog.
     *
     * @return The orientation if the user accepted, std::nullopt if the dialog was cancelled.
     * @see VolumeOrientationDialog() for the parameters.
     */
    static std::optional<VolumeOrientation> ask(const VolumeOrientation& orientation,
                                                bool givenByFile, bool remembered,
                                                QWidget* parent = nullptr);

private:
    OrientationFields* fields_{nullptr};
};

} // namespace fluvel
