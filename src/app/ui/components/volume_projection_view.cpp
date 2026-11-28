// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_projection_view.hpp"

#include "image_adapters.hpp"
#include "volume_slice_view.hpp"

#include <QApplication>
#include <QHBoxLayout>
#include <QRadioButton>
#include <QSettings>
#include <QVBoxLayout>

namespace fluvel
{

namespace
{

constexpr auto kAxisKey = "volume/mip_axis";

constexpr std::size_t indexOf(fluvel_ip::VolumeAxis axis) noexcept
{
    return static_cast<std::size_t>(axis);
}

} // namespace

VolumeProjectionView::VolumeProjectionView(QWidget* parent)
    : QWidget(parent)
{
    canvas_ = new SliceCanvas(this);
    canvas_->setToolTip(tr("Right-click and drag to adjust the contrast."));
    connect(canvas_, &SliceCanvas::dragged, this, &VolumeProjectionView::windowDragged);

    buttons_[indexOf(fluvel_ip::VolumeAxis::Axial)] = new QRadioButton(tr("Axial"), this);
    buttons_[indexOf(fluvel_ip::VolumeAxis::Coronal)] = new QRadioButton(tr("Coronal"), this);
    buttons_[indexOf(fluvel_ip::VolumeAxis::Sagittal)] = new QRadioButton(tr("Sagittal"), this);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);

    for (QRadioButton* button : buttons_)
    {
        buttonRow->addWidget(button);
        connect(button, &QRadioButton::toggled, this,
                [this](bool checked)
                {
                    if (!checked)
                        return;

                    QSettings settings;
                    settings.setValue(kAxisKey, static_cast<int>(axis()));

                    refresh();
                });
    }

    buttonRow->addStretch(1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(canvas_, 1);
    layout->addLayout(buttonRow);

    // The first time, the projection of the front of the patient (coronal) is the usual one.
    const QSettings settings;
    const int saved =
        settings.value(kAxisKey, static_cast<int>(fluvel_ip::VolumeAxis::Coronal)).toInt();

    const bool valid = saved >= 0 && saved < static_cast<int>(buttons_.size());
    buttons_[valid ? static_cast<std::size_t>(saved) : indexOf(fluvel_ip::VolumeAxis::Coronal)]
        ->setChecked(true);
}

void VolumeProjectionView::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    volume_ = std::move(volume);
    window_ = volume_ ? volume_->defaultWindow() : fluvel_ip::VoxelWindow{};

    for (auto& projection : projections_)
        projection = {};

    refresh();
}

void VolumeProjectionView::setWindow(const fluvel_ip::VoxelWindow& window)
{
    window_ = window;
    refresh();
}

fluvel_ip::VolumeAxis VolumeProjectionView::axis() const
{
    for (std::size_t i = 0; i < buttons_.size(); ++i)
    {
        if (buttons_[i]->isChecked())
            return static_cast<fluvel_ip::VolumeAxis>(i);
    }

    return fluvel_ip::VolumeAxis::Coronal;
}

void VolumeProjectionView::setAxis(fluvel_ip::VolumeAxis axis)
{
    buttons_[indexOf(axis)]->setChecked(true);
}

void VolumeProjectionView::refresh()
{
    if (!volume_ || volume_->isEmpty())
    {
        canvas_->setImage({});
        canvas_->setOverlayText({});
        return;
    }

    const auto current = axis();
    auto& projection = projections_[indexOf(current)];

    if (projection.isEmpty())
    {
        // One pass over all the voxels: a short wait on a large volume.
        QApplication::setOverrideCursor(Qt::WaitCursor);
        projection = volume_->maximumProjection(current);
        QApplication::restoreOverrideCursor();
    }

    canvas_->setPixelAspect(pixelAspectOf(volume_->spacing(), current));
    canvas_->setImage(toQImageCopy(volume_->projectionToGray8(projection, current, window_)));
    canvas_->setOverlayText(windowDescription(window_));
}

} // namespace fluvel
