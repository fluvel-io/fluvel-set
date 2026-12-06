// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "dicom_loader.hpp"

#include <QDialog>

#include <optional>
#include <vector>

class QDialogButtonBox;
class QTableWidget;
class QWidget;

namespace fluvel
{

/**
 * @brief Dialog asking which series of a DICOM folder to open.
 *
 * A folder exported by a scanner often holds several series (a localizer and the images of the
 * exam, several sequences of an MRI...). They are listed with their modality, description, number
 * of images and size. The one with the most images is selected, and a series that cannot be
 * opened is shown grayed with its reason.
 */
class DicomSeriesDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit DicomSeriesDialog(const std::vector<dicom_loader::Series>& series,
                               QWidget* parent = nullptr);

    /// Index in the list of the selected series, or -1 when none is.
    int selectedIndex() const;

    /**
     * @brief Shows the dialog.
     *
     * @return The index of the chosen series, or std::nullopt if the dialog was cancelled.
     */
    static std::optional<int> ask(const std::vector<dicom_loader::Series>& series,
                                  QWidget* parent = nullptr);

private:
    void updateButtons();

    QTableWidget* table_{nullptr};
    QDialogButtonBox* buttons_{nullptr};
};

} // namespace fluvel
