// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "raw_volume_dialog.hpp"
#include "icon_loader.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <limits>

namespace fluvel
{

namespace
{

QSpinBox* makeSizeSpin(QWidget* parent)
{
    auto* spin = new QSpinBox(parent);
    spin->setRange(1, 65535);
    spin->setGroupSeparatorShown(false);
    return spin;
}

/// Combo box choosing the direction of one axis: @p negative is stored as false, @p positive as
/// true (the value of the matching VolumeOrientation field).
QComboBox* makeAxisCombo(const QString& negative, const QString& positive, QWidget* parent)
{
    auto* combo = new QComboBox(parent);
    combo->addItem(negative, false);
    combo->addItem(positive, true);
    return combo;
}

/// Presets of the orientation combo box, in the order of its items ("Custom" comes after them).
/// "As stored" is the default value of VolumeOrientation, with which no axis is flipped on
/// display. DICOM is LPS: x toward the left, y toward the back, z toward the head.
constexpr std::array<VolumeOrientation, 3> kOrientationPresets{
    VolumeOrientation{},                   // As stored
    VolumeOrientation{false, false, true}, // DICOM (LPS)
    VolumeOrientation{true, true, true},   // RAS
};

constexpr int kCustomOrientation = static_cast<int>(kOrientationPresets.size());

} // namespace

RawVolumeDialog::RawVolumeDialog(const QString& filePath,
                                 const std::optional<volume_loader::RawParameters>& previous,
                                 QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Open raw volume"));

    const QFileInfo info(filePath);
    fileSize_ = info.size();
    unsupportedTypeSuspected_ = volume_loader::nameSuggestsUnsupportedVoxelType(info.fileName());

    auto* nameLabel = new QLabel(info.fileName(), this);
    nameLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    widthSpin_ = makeSizeSpin(this);
    heightSpin_ = makeSizeSpin(this);
    depthSpin_ = makeSizeSpin(this);

    headerSpin_ = new QSpinBox(this);
    headerSpin_->setRange(0, std::numeric_limits<int>::max());
    headerSpin_->setSuffix(tr(" bytes"));
    headerSpin_->setToolTip(tr("Number of bytes to skip at the beginning of the file."));

    typeCombo_ = new QComboBox(this);
    typeCombo_->addItem(tr("8-bit unsigned"), static_cast<int>(VoxelType::UInt8));
    typeCombo_->addItem(tr("8-bit signed"), static_cast<int>(VoxelType::Int8));
    typeCombo_->addItem(tr("16-bit unsigned"), static_cast<int>(VoxelType::UInt16));
    typeCombo_->addItem(tr("16-bit signed"), static_cast<int>(VoxelType::Int16));
    typeCombo_->addItem(tr("32-bit unsigned"), static_cast<int>(VoxelType::UInt32));
    typeCombo_->addItem(tr("32-bit signed"), static_cast<int>(VoxelType::Int32));
    typeCombo_->addItem(tr("32-bit float"), static_cast<int>(VoxelType::Float32));

    byteOrderCombo_ = new QComboBox(this);
    byteOrderCombo_->addItem(tr("Little endian (most files)"), false);
    byteOrderCombo_->addItem(tr("Big endian"), true);
    byteOrderCombo_->setToolTip(tr("Order of the bytes of the voxels of 16 bits or more."));

    orientationCombo_ = new QComboBox(this);
    orientationCombo_->addItem(tr("As stored"));
    orientationCombo_->addItem(tr("DICOM (LPS)"));
    orientationCombo_->addItem(tr("RAS (3D Slicer, NIfTI)"));
    orientationCombo_->addItem(tr("Custom"));
    orientationCombo_->setToolTip(tr("Side of the patient toward which each axis of the file "
                                     "goes. As stored, no axis is flipped on display. DICOM and "
                                     "ITK use LPS, 3D Slicer and NIfTI use RAS."));

    xAxisCombo_ = makeAxisCombo(tr("Left (L)"), tr("Right (R)"), this);
    yAxisCombo_ = makeAxisCombo(tr("Back (P)"), tr("Front (A)"), this);
    zAxisCombo_ = makeAxisCombo(tr("Feet (I)"), tr("Head (S)"), this);

    auto* form = new QFormLayout;
    form->addRow(tr("File:"), nameLabel);

    if (previous.has_value())
    {
        auto* previousLabel = new QLabel(tr("Values of the last opening of this file."), this);
        previousLabel->setEnabled(false); // Secondary text, shown dimmed.
        form->addRow(QString(), previousLabel);
    }

    form->addRow(tr("Width:"), widthSpin_);
    form->addRow(tr("Height:"), heightSpin_);
    form->addRow(tr("Depth (number of slices):"), depthSpin_);
    form->addRow(tr("Header:"), headerSpin_);
    form->addRow(tr("Data type:"), typeCombo_);
    form->addRow(tr("Byte order:"), byteOrderCombo_);
    form->addRow(tr("Orientation:"), orientationCombo_);
    form->addRow(tr("x toward:"), xAxisCombo_);
    form->addRow(tr("y toward:"), yAxisCombo_);
    form->addRow(tr("z toward:"), zAxisCombo_);

    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    statusLabel_->setMinimumHeight(statusLabel_->fontMetrics().lineSpacing() * 3);
    statusLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    // Same colors as the status disk of the camera in the video session.
    matchIcon_ = il::createDisk(QColor::fromRgb(0x4FC98A));
    mismatchIcon_ = il::createDisk(QColor::fromRgb(0xFF9F0A));

    statusIcon_ = new QLabel(this);
    statusIcon_->setAlignment(Qt::AlignCenter);

    auto* statusLayout = new QHBoxLayout;
    statusLayout->addWidget(statusIcon_, 0, Qt::AlignTop);
    statusLayout->addWidget(statusLabel_, 1);

    buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addLayout(statusLayout);
    layout->addWidget(buttons_);

    // Pre-fill from the last loading of the file, else from its name ("name_103x94x161_uint8.raw").
    if (previous.has_value())
    {
        setParameters(*previous);
    }
    else if (const auto guess = volume_loader::guessRawParameters(filePath); guess.has_value())
    {
        widthSpin_->setValue(guess->width);
        heightSpin_->setValue(guess->height);
        depthSpin_->setValue(guess->depth);

        if (const int index = typeCombo_->findData(static_cast<int>(guess->type)); index >= 0)
            typeCombo_->setCurrentIndex(index);
    }

    for (QSpinBox* spin : {widthSpin_, heightSpin_, depthSpin_, headerSpin_})
        connect(spin, &QSpinBox::valueChanged, this, &RawVolumeDialog::updateStatus);

    connect(typeCombo_, &QComboBox::currentIndexChanged, this, &RawVolumeDialog::updateStatus);
    connect(typeCombo_, &QComboBox::currentIndexChanged, this,
            &RawVolumeDialog::updateByteOrderEnabled);

    connect(orientationCombo_, &QComboBox::currentIndexChanged, this,
            &RawVolumeDialog::applyOrientationPreset);

    for (QComboBox* axis : {xAxisCombo_, yAxisCombo_, zAxisCombo_})
        connect(axis, &QComboBox::currentIndexChanged, this,
                &RawVolumeDialog::updateOrientationPreset);

    connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // Without a previous loading, the selected preset (as stored) gives the axes.
    if (!previous.has_value())
        applyOrientationPreset();

    updateByteOrderEnabled();
    updateStatus();
}

volume_loader::RawParameters RawVolumeDialog::parameters() const
{
    volume_loader::RawParameters p;
    p.width = widthSpin_->value();
    p.height = heightSpin_->value();
    p.depth = depthSpin_->value();
    p.headerBytes = headerSpin_->value();
    p.type = static_cast<VoxelType>(typeCombo_->currentData().toInt());
    p.bigEndian = byteOrderCombo_->currentData().toBool();
    p.orientation = orientation();
    return p;
}

bool RawVolumeDialog::matchesFileSize() const
{
    return parameters().expectedFileSize() == fileSize_;
}

void RawVolumeDialog::updateStatus()
{
    const qint64 expected = parameters().expectedFileSize();
    const bool matches = expected == fileSize_;

    QString text;

    if (matches)
    {
        text = tr("The sizes match the file (%1 bytes).").arg(fileSize_);
    }
    else
    {
        text = tr("The sizes do not match the file: %1 bytes expected, %2 bytes in the file.")
                   .arg(expected)
                   .arg(fileSize_);
    }

    if (unsupportedTypeSuspected_)
        text += QLatin1Char('\n') + tr("The file name suggests a voxel type that is not "
                                       "supported.");

    statusLabel_->setText(text);

    // The disk has the height of a line of text, so that it stays beside the first line.
    const int side = statusLabel_->fontMetrics().height();
    statusIcon_->setPixmap((matches ? matchIcon_ : mismatchIcon_)
                               .pixmap(QSize(side, side), devicePixelRatioF()));

    if (auto* ok = buttons_->button(QDialogButtonBox::Ok))
        ok->setEnabled(matches);
}

void RawVolumeDialog::updateByteOrderEnabled()
{
    // The byte order only matters for the voxels of 2 bytes or more.
    const auto type = static_cast<VoxelType>(typeCombo_->currentData().toInt());
    byteOrderCombo_->setEnabled(bytesPerVoxel(type) > 1);
}

VolumeOrientation RawVolumeDialog::orientation() const
{
    return {xAxisCombo_->currentData().toBool(), yAxisCombo_->currentData().toBool(),
            zAxisCombo_->currentData().toBool()};
}

void RawVolumeDialog::setParameters(const volume_loader::RawParameters& p)
{
    widthSpin_->setValue(p.width);
    heightSpin_->setValue(p.height);
    depthSpin_->setValue(p.depth);
    headerSpin_->setValue(static_cast<int>(
        std::min<qint64>(p.headerBytes, std::numeric_limits<int>::max())));

    if (const int index = typeCombo_->findData(static_cast<int>(p.type)); index >= 0)
        typeCombo_->setCurrentIndex(index);

    byteOrderCombo_->setCurrentIndex(byteOrderCombo_->findData(p.bigEndian));

    xAxisCombo_->setCurrentIndex(xAxisCombo_->findData(p.orientation.xToRight));
    yAxisCombo_->setCurrentIndex(yAxisCombo_->findData(p.orientation.yToAnterior));
    zAxisCombo_->setCurrentIndex(zAxisCombo_->findData(p.orientation.zToSuperior));
    updateOrientationPreset();
}

void RawVolumeDialog::applyOrientationPreset()
{
    const int index = orientationCombo_->currentIndex();

    if (index < 0 || index >= kCustomOrientation)
        return;

    const VolumeOrientation& preset = kOrientationPresets[static_cast<std::size_t>(index)];

    // The axes are set together: each change would otherwise select the preset again.
    const QSignalBlocker blockX(xAxisCombo_);
    const QSignalBlocker blockY(yAxisCombo_);
    const QSignalBlocker blockZ(zAxisCombo_);

    xAxisCombo_->setCurrentIndex(xAxisCombo_->findData(preset.xToRight));
    yAxisCombo_->setCurrentIndex(yAxisCombo_->findData(preset.yToAnterior));
    zAxisCombo_->setCurrentIndex(zAxisCombo_->findData(preset.zToSuperior));
}

void RawVolumeDialog::updateOrientationPreset()
{
    const VolumeOrientation current = orientation();
    int index = kCustomOrientation;

    for (std::size_t i = 0; i < kOrientationPresets.size(); ++i)
    {
        if (kOrientationPresets[i] == current)
            index = static_cast<int>(i);
    }

    const QSignalBlocker block(orientationCombo_);
    orientationCombo_->setCurrentIndex(index);
}

std::optional<volume_loader::RawParameters>
RawVolumeDialog::ask(const QString& filePath,
                     const std::optional<volume_loader::RawParameters>& previous, QWidget* parent)
{
    RawVolumeDialog dialog(filePath, previous, parent);

    if (dialog.exec() != QDialog::Accepted)
        return std::nullopt;

    return dialog.parameters();
}

} // namespace fluvel
