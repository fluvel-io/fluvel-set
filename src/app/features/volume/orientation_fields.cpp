// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "orientation_fields.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QSignalBlocker>

#include <array>

namespace fluvel
{

namespace
{

/// Combo box choosing the direction of one axis: @p negative is stored as false, @p positive as
/// true (the value of the matching VolumeOrientation field).
QComboBox* makeAxisCombo(const QString& negative, const QString& positive, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->addItem(negative, false);
    combo->addItem(positive, true);
    return combo;
}

/// Presets of the combo box, in the order of its items ("Custom" comes after them).
/// "As stored" is the default value of VolumeOrientation, with which no axis is flipped on
/// display. DICOM is LPS: x toward the left, y toward the back, z toward the head.
constexpr std::array<VolumeOrientation, 3> kPresets{
    VolumeOrientation{},                   // As stored
    VolumeOrientation{false, false, true}, // DICOM (LPS)
    VolumeOrientation{true, true, true},   // RAS
};

/// Codes of the items of the combo box (their data): a preset of kPresets is its index.
constexpr int kCustom = static_cast<int>(kPresets.size());
constexpr int kFromFile = -1;

} // namespace

OrientationFields::OrientationFields(QFormLayout* form, QWidget* parent)
    : QObject(parent)
{
    presetCombo_ = new QComboBox(parent);
    fillPresets();
    presetCombo_->setToolTip(tr("Side of the patient toward which each axis of the file goes. "
                                "As stored, no axis is flipped on display. DICOM and ITK use "
                                "LPS, 3D Slicer and NIfTI use RAS."));

    xAxisCombo_ = makeAxisCombo(tr("Left (L)"), tr("Right (R)"), parent);
    yAxisCombo_ = makeAxisCombo(tr("Back (P)"), tr("Front (A)"), parent);
    zAxisCombo_ = makeAxisCombo(tr("Feet (I)"), tr("Head (S)"), parent);

    form->addRow(tr("Orientation:"), presetCombo_);
    form->addRow(tr("x toward:"), xAxisCombo_);
    form->addRow(tr("y toward:"), yAxisCombo_);
    form->addRow(tr("z toward:"), zAxisCombo_);

    connect(presetCombo_, &QComboBox::currentIndexChanged, this, &OrientationFields::applyPreset);

    for (QComboBox* axis : {xAxisCombo_, yAxisCombo_, zAxisCombo_})
        connect(axis, &QComboBox::currentIndexChanged, this, &OrientationFields::updatePreset);

    // The first preset (as stored) gives the axes.
    presetCombo_->setCurrentIndex(presetCombo_->findData(0));
    applyPreset();
}

QString OrientationFields::presetName(int code) const
{
    switch (code)
    {
        case 0:
            return tr("As stored");
        case 1:
            return tr("DICOM (LPS)");
        case 2:
            return tr("RAS (3D Slicer, NIfTI)");
        default:
            return tr("Custom");
    }
}

void OrientationFields::fillPresets()
{
    const QSignalBlocker block(presetCombo_);
    presetCombo_->clear();

    // The orientation of the file comes first, with the convention it matches.
    if (fileOrientation_.has_value())
    {
        int match = kCustom;

        for (std::size_t i = 0; i < kPresets.size(); ++i)
        {
            if (kPresets[i] == *fileOrientation_)
                match = static_cast<int>(i);
        }

        // The short name of the convention: the item stays narrow.
        const QString convention = match == 1   ? QStringLiteral("LPS")
                                   : match == 2 ? QStringLiteral("RAS")
                                                : presetName(match);

        presetCombo_->addItem(tr("From the file (%1)").arg(convention), kFromFile);
    }

    for (int code = 0; code <= kCustom; ++code)
        presetCombo_->addItem(presetName(code), code);
}

void OrientationFields::setFileOrientation(const std::optional<VolumeOrientation>& orientation)
{
    if (orientation == fileOrientation_)
        return;

    fileOrientation_ = orientation;
    fillPresets();

    // The axes are kept: only the preset that names them may change.
    selectPreset();
}

VolumeOrientation OrientationFields::orientation() const
{
    return {xAxisCombo_->currentData().toBool(), yAxisCombo_->currentData().toBool(),
            zAxisCombo_->currentData().toBool()};
}

void OrientationFields::setOrientation(const VolumeOrientation& orientation)
{
    {
        // The axes are set together: each change would otherwise select a preset.
        const QSignalBlocker blockX(xAxisCombo_);
        const QSignalBlocker blockY(yAxisCombo_);
        const QSignalBlocker blockZ(zAxisCombo_);

        xAxisCombo_->setCurrentIndex(xAxisCombo_->findData(orientation.xToRight));
        yAxisCombo_->setCurrentIndex(yAxisCombo_->findData(orientation.yToAnterior));
        zAxisCombo_->setCurrentIndex(zAxisCombo_->findData(orientation.zToSuperior));
    }

    updatePreset();
}

void OrientationFields::applyPreset()
{
    const int code = presetCombo_->currentData().toInt();

    VolumeOrientation preset;

    if (code == kFromFile && fileOrientation_.has_value())
        preset = *fileOrientation_;
    else if (code >= 0 && code < kCustom)
        preset = kPresets[static_cast<std::size_t>(code)];
    else
        return; // Custom: the axes are set by hand.

    {
        // The axes are set together: each change would otherwise select the preset again.
        const QSignalBlocker blockX(xAxisCombo_);
        const QSignalBlocker blockY(yAxisCombo_);
        const QSignalBlocker blockZ(zAxisCombo_);

        xAxisCombo_->setCurrentIndex(xAxisCombo_->findData(preset.xToRight));
        yAxisCombo_->setCurrentIndex(yAxisCombo_->findData(preset.yToAnterior));
        zAxisCombo_->setCurrentIndex(zAxisCombo_->findData(preset.zToSuperior));
    }

    emit orientationChanged();
}

void OrientationFields::selectPreset()
{
    const VolumeOrientation current = orientation();

    // The orientation of the file is named as such, before the preset it matches.
    int code = kCustom;

    if (fileOrientation_.has_value() && *fileOrientation_ == current)
    {
        code = kFromFile;
    }
    else
    {
        for (std::size_t i = 0; i < kPresets.size(); ++i)
        {
            if (kPresets[i] == current)
                code = static_cast<int>(i);
        }
    }

    const QSignalBlocker block(presetCombo_);
    presetCombo_->setCurrentIndex(presetCombo_->findData(code));
}

void OrientationFields::updatePreset()
{
    selectPreset();
    emit orientationChanged();
}

} // namespace fluvel
