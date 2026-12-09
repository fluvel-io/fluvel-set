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

constexpr int kCustom = static_cast<int>(kPresets.size());

} // namespace

OrientationFields::OrientationFields(QFormLayout* form, QWidget* parent)
    : QObject(parent)
{
    presetCombo_ = new QComboBox(parent);
    presetCombo_->addItem(tr("As stored"));
    presetCombo_->addItem(tr("DICOM (LPS)"));
    presetCombo_->addItem(tr("RAS (3D Slicer, NIfTI)"));
    presetCombo_->addItem(tr("Custom"));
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
    applyPreset();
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
    const int index = presetCombo_->currentIndex();

    if (index < 0 || index >= kCustom)
        return;

    const VolumeOrientation& preset = kPresets[static_cast<std::size_t>(index)];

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

void OrientationFields::updatePreset()
{
    const VolumeOrientation current = orientation();
    int index = kCustom;

    for (std::size_t i = 0; i < kPresets.size(); ++i)
    {
        if (kPresets[i] == current)
            index = static_cast<int>(i);
    }

    {
        const QSignalBlocker block(presetCombo_);
        presetCombo_->setCurrentIndex(index);
    }

    emit orientationChanged();
}

} // namespace fluvel
