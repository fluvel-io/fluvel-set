// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_orientation_dialog.hpp"
#include "orientation_fields.hpp"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace fluvel
{

VolumeOrientationDialog::VolumeOrientationDialog(const VolumeOrientation& orientation,
                                                 bool givenByFile, bool remembered, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Orientation of the volume"));

    auto* intro = new QLabel(tr("Toward which side of the patient each axis of the volume goes. "
                                "Only the display and the exported mask change: the "
                                "segmentation is kept."),
                             this);
    intro->setWordWrap(true);

    // What the user should know before changing it: where the orientation in force comes from,
    // and whether the choice lasts.
    const QString source = givenByFile ? tr("The file gives an orientation.")
                                       : tr("The file gives no orientation: the volume is shown as "
                                            "stored.");

    const QString lasting =
        remembered ? tr("The choice is remembered for this volume and applied when it is opened "
                        "again.")
                   : tr("The choice is kept until another volume is opened.");

    auto* note = new QLabel(source + QLatin1Char(' ') + lasting, this);
    note->setWordWrap(true);
    note->setEnabled(false); // Secondary text, shown dimmed.

    auto* form = new QFormLayout;
    fields_ = new OrientationFields(form, this);
    fields_->setOrientation(orientation);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(intro);
    layout->addLayout(form);
    layout->addWidget(note);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // The height of the wrapped texts depends on the width of the dialog, which Qt does not take
    // into account when it first sizes a window: it could open with the texts squeezed. A width
    // of about 60 characters, then the height that the texts need at this width, avoid it.
    setMinimumWidth(fontMetrics().averageCharWidth() * 60);
    adjustSize();
    setMinimumHeight(height());
}

VolumeOrientation VolumeOrientationDialog::orientation() const
{
    return fields_->orientation();
}

std::optional<VolumeOrientation> VolumeOrientationDialog::ask(const VolumeOrientation& orientation,
                                                              bool givenByFile, bool remembered,
                                                              QWidget* parent)
{
    VolumeOrientationDialog dialog(orientation, givenByFile, remembered, parent);

    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;

    return dialog.orientation();
}

} // namespace fluvel
