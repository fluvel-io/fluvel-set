// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_loader.hpp"

#include <QDialog>
#include <QIcon>
#include <QString>

#include <optional>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QSpinBox;
class QWidget;

namespace fluvel
{

/**
 * @brief Dialog asking the layout of a raw volume file.
 *
 * A raw file contains only voxels: its width, height, depth, voxel type and byte order cannot
 * be read from it. The fields are pre-filled from the file name when it contains them (for
 * example "tooth_103x94x161_uint16.raw"). The dialog compares the size announced by the fields with
 * the size of the file and enables OK only when they match, which avoids loading a skewed volume
 * because of a wrong dimension. A green disk shows that the sizes match, an orange one that they
 * do not, like the status disk of the camera.
 *
 * The orientation tells toward which side of the patient each axis goes. A preset (DICOM or RAS)
 * fills the three axes; changing an axis by hand selects the preset it matches, or "Custom".
 */
class RawVolumeDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit RawVolumeDialog(const QString& filePath, QWidget* parent = nullptr);

    /// Parameters currently entered in the dialog.
    volume_loader::RawParameters parameters() const;

    /// True when the entered parameters match the file size (OK is enabled).
    bool matchesFileSize() const;

    /**
     * @brief Shows the dialog.
     *
     * @return The parameters if the user accepted, std::nullopt if the dialog was cancelled.
     */
    static std::optional<volume_loader::RawParameters> ask(const QString& filePath,
                                                           QWidget* parent = nullptr);

private:
    void updateStatus();
    void updateByteOrderEnabled();

    /// Orientation given by the three axis combo boxes.
    VolumeOrientation orientation() const;

    /// Fills the axis combo boxes from the selected preset (nothing for "Custom").
    void applyOrientationPreset();

    /// Selects the preset matching the axis combo boxes, or "Custom".
    void updateOrientationPreset();

    qint64 fileSize_{0};
    bool unsupportedTypeSuspected_{false};

    QSpinBox* widthSpin_{nullptr};
    QSpinBox* heightSpin_{nullptr};
    QSpinBox* depthSpin_{nullptr};
    QSpinBox* headerSpin_{nullptr};
    QComboBox* typeCombo_{nullptr};
    QComboBox* byteOrderCombo_{nullptr};
    QComboBox* orientationCombo_{nullptr};
    QComboBox* xAxisCombo_{nullptr};
    QComboBox* yAxisCombo_{nullptr};
    QComboBox* zAxisCombo_{nullptr};
    QLabel* statusIcon_{nullptr};
    QLabel* statusLabel_{nullptr};
    QIcon matchIcon_;
    QIcon mismatchIcon_;
    QDialogButtonBox* buttons_{nullptr};
};

} // namespace fluvel
