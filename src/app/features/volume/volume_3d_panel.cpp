// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_3d_panel.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>

#include "volume_cursor.hpp"

#include <algorithm>

namespace fluvel
{

namespace
{

constexpr auto kModeKey = "volume/3d_mode";
constexpr auto kDepthKey = "volume/3d_depth";
constexpr auto kThresholdKey = "volume/3d_threshold";
constexpr auto kOpacityKey = "volume/3d_opacity";
constexpr auto kShellKey = "volume/3d_shell";
constexpr auto kPlanesKey = "volume/3d_planes";

constexpr int kDefaultShellPercent = 60;

} // namespace

Volume3DPanel::Volume3DPanel(QWidget* parent)
    : QWidget(parent)
{
    view_ = new Volume3DView(this);

    modeCombo_ = new QComboBox(this);
    modeCombo_->addItem(tr("Maximum"), static_cast<int>(Render3DMode::Maximum));
    modeCombo_->addItem(tr("Depth"), static_cast<int>(Render3DMode::Depth));
    modeCombo_->addItem(tr("Local"), static_cast<int>(Render3DMode::Local));
    modeCombo_->addItem(tr("Surface"), static_cast<int>(Render3DMode::Surface));
    modeCombo_->addItem(tr("Transparent"), static_cast<int>(Render3DMode::Transparent));

    modeCombo_->setItemData(0, tr("The largest value along each line of voxels."), Qt::ToolTipRole);
    modeCombo_->setItemData(1,
                            tr("The largest value, with the voxels at the back darkened: what is "
                               "near is not hidden by brighter things behind."),
                            Qt::ToolTipRole);
    modeCombo_->setItemData(2,
                            tr("The top of the first structure above a threshold: a bright "
                               "structure behind does not hide it."),
                            Qt::ToolTipRole);
    modeCombo_->setItemData(3,
                            tr("The first surface above a threshold, lit as a solid: skin or bone "
                               "of a scan."),
                            Qt::ToolTipRole);
    modeCombo_->setItemData(4,
                            tr("All the voxels, more or less transparent: the values of the "
                               "contrast window go from transparent to opaque, so the layers can "
                               "be seen through each other."),
                            Qt::ToolTipRole);

    strengthSlider_ = new QSlider(Qt::Horizontal, this);
    strengthSlider_->setRange(0, 100);

    strengthLabel_ = new QLabel(this);
    strengthLabel_->setMinimumWidth(40);
    strengthLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* shellCaption = new QLabel(tr("Segmentation"), this);

    shellSlider_ = new QSlider(Qt::Horizontal, this);
    shellSlider_->setRange(0, 100);
    shellSlider_->setToolTip(tr("Opacity of the surface of the segmentation."));

    shellLabel_ = new QLabel(this);
    shellLabel_->setMinimumWidth(40);
    shellLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* modeRow = new QHBoxLayout;
    modeRow->addWidget(modeCombo_);
    modeRow->addWidget(strengthSlider_, 1);
    modeRow->addWidget(strengthLabel_);

    planesCheck_ = new QCheckBox(tr("Planes"), this);
    planesCheck_->setToolTip(tr("Show the planes of the three slice views."));

    auto* shellRow = new QHBoxLayout;
    shellRow->addWidget(shellCaption);
    shellRow->addWidget(shellSlider_, 1);
    shellRow->addWidget(shellLabel_);
    shellRow->addWidget(planesCheck_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(view_, 1);
    layout->addLayout(modeRow);
    layout->addLayout(shellRow);

    const QSettings settings;

    depthPercent_ = std::clamp(settings.value(kDepthKey, depthPercent_).toInt(), 0, 100);
    thresholdPercent_ =
        std::clamp(settings.value(kThresholdKey, thresholdPercent_).toInt(), 0, 100);
    opacityPercent_ = std::clamp(settings.value(kOpacityKey, opacityPercent_).toInt(), 0, 100);

    const int shellPercent =
        std::clamp(settings.value(kShellKey, kDefaultShellPercent).toInt(), 0, 100);

    {
        const QSignalBlocker blocker(shellSlider_);
        shellSlider_->setValue(shellPercent);
    }

    shellLabel_->setText(QStringLiteral("%1 %").arg(shellPercent));
    view_->setShellOpacity(shellPercent);

    planesCheck_->setChecked(settings.value(kPlanesKey, true).toBool());
    view_->setPlanesVisible(planesCheck_->isChecked());

    const int savedIndex = modeCombo_->findData(settings.value(kModeKey, 0).toInt());

    if (savedIndex >= 0)
        modeCombo_->setCurrentIndex(savedIndex);

    connect(modeCombo_, &QComboBox::activated, this,
            [this](int)
            {
                QSettings().setValue(kModeKey, static_cast<int>(mode()));
                applyMode();
            });

    connect(strengthSlider_, &QSlider::valueChanged, this,
            [this](int percent)
            {
                if (mode() == Render3DMode::Maximum)
                    return;

                strength() = percent;

                const char* key = mode() == Render3DMode::Depth         ? kDepthKey
                                  : mode() == Render3DMode::Transparent ? kOpacityKey
                                                                        : kThresholdKey;

                QSettings().setValue(key, percent);
                applyMode();
            });

    connect(shellSlider_, &QSlider::valueChanged, this,
            [this](int percent)
            {
                QSettings().setValue(kShellKey, percent);
                shellLabel_->setText(QStringLiteral("%1 %").arg(percent));
                view_->setShellOpacity(percent);
            });

    connect(planesCheck_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                QSettings().setValue(kPlanesKey, checked);
                view_->setPlanesVisible(checked);
            });

    applyMode();
}

void Volume3DPanel::setCursor(VolumeCursor* cursor)
{
    if (!cursor)
        return;

    const auto follow = [this, cursor]
    {
        view_->setPlanePosition(cursor->position());
    };

    connect(cursor, &VolumeCursor::positionChanged, this, follow);
    follow();
}

Render3DMode Volume3DPanel::mode() const
{
    return static_cast<Render3DMode>(modeCombo_->currentData().toInt());
}

int& Volume3DPanel::strength()
{
    switch (mode())
    {
        case Render3DMode::Depth:
            return depthPercent_;
        case Render3DMode::Transparent:
            return opacityPercent_;
        default:
            return thresholdPercent_;
    }
}

void Volume3DPanel::applyMode()
{
    const bool maximum = mode() == Render3DMode::Maximum;
    const int percent = maximum ? 0 : strength();

    {
        const QSignalBlocker blocker(strengthSlider_);
        strengthSlider_->setValue(percent);
    }

    strengthSlider_->setEnabled(!maximum);
    strengthLabel_->setText(maximum ? QString() : QStringLiteral("%1 %").arg(percent));

    switch (mode())
    {
        case Render3DMode::Depth:
            strengthSlider_->setToolTip(tr("How much the voxels at the back are darkened."));
            break;
        case Render3DMode::Transparent:
            strengthSlider_->setToolTip(tr("Opacity of the voxels."));
            break;
        default:
            strengthSlider_->setToolTip(
                tr("Brightness, as a share of the contrast window, that a structure must reach "
                   "to hide what is behind it."));
            break;
    }

    view_->setRenderMode(mode(), percent);
}

void Volume3DPanel::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    view_->setVolume(std::move(volume));
}

void Volume3DPanel::setWindow(const fluvel_ip::VoxelWindow& window)
{
    view_->setWindow(window);
}

void Volume3DPanel::setLevelSet(std::shared_ptr<const fluvel_ip::BasicDiscreteLevelSet<3>> phi)
{
    view_->setLevelSet(std::move(phi));
}

void Volume3DPanel::setContourStyle(const ContourStyleConfig& style)
{
    view_->setContourStyle(style);
}

} // namespace fluvel
