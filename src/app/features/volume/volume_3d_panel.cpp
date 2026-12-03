// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_3d_panel.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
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
constexpr auto kImageKey = "volume/3d_image";
constexpr auto kContourKey = "volume/3d_contour";
constexpr auto kLayerKey = "volume/3d_contour_layer";
constexpr auto kPaletteKey = "volume/3d_palette";

constexpr int kDefaultShellPercent = 50;

/// What the view shows the first time: the Surface mode (its threshold is 50 % by default) and the
/// third layer of the segmentation (the brain under the skin and the skull).
constexpr auto kDefaultMode = static_cast<int>(Render3DMode::Surface);
constexpr int kDefaultLayer = 2;
constexpr auto kDefaultPalette = static_cast<int>(Palette3D::Anatomy);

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

    paletteCombo_ = new QComboBox(this);
    paletteCombo_->addItem(tr("Gray"), static_cast<int>(Palette3D::Gray));
    paletteCombo_->addItem(tr("Anatomy"), static_cast<int>(Palette3D::Anatomy));
    paletteCombo_->addItem(tr("Anatomy CT"), static_cast<int>(Palette3D::AnatomyCt));
    paletteCombo_->addItem(tr("Anatomy MRI"), static_cast<int>(Palette3D::AnatomyMri));
    paletteCombo_->addItem(tr("Fire"), static_cast<int>(Palette3D::Fire));
    paletteCombo_->addItem(tr("Ice"), static_cast<int>(Palette3D::Ice));
    paletteCombo_->addItem(tr("Spectrum"), static_cast<int>(Palette3D::Spectrum));
    paletteCombo_->setToolTip(
        tr("Colors of the image. Anatomy looks at the values to choose between CT (the colors "
           "follow the tissues) and MRI (the colors follow the contrast window)."));

    auto* modeRow = new QHBoxLayout;
    modeRow->addWidget(modeCombo_);
    modeRow->addWidget(strengthSlider_, 1);
    modeRow->addWidget(strengthLabel_);
    modeRow->addWidget(paletteCombo_);

    planesCheck_ = new QCheckBox(tr("Planes"), this);
    planesCheck_->setToolTip(tr("Show the planes of the three slice views."));

    imageCheck_ = new QCheckBox(tr("Image"), this);
    imageCheck_->setToolTip(
        tr("Show the projection of the volume. Hide it to see the surface of the segmentation "
           "alone."));

    contourCheck_ = new QCheckBox(tr("Segmentation surface"), this);
    contourCheck_->setToolTip(tr("Show the surface of the segmentation, even inside the volume."));

    // Not exclusive by themselves, as in the MIP view: turning the volume by hand unchecks all
    // of them, and a click on the checked one puts the volume back.
    obliqueButton_ = new QRadioButton(tr("Oblique"), this);
    obliqueButton_->setToolTip(tr("Three-quarter view from above."));
    obliqueButton_->setAutoExclusive(false);

    const std::pair<QString, fluvel_ip::VolumeAxis> directions[] = {
        {tr("Axial"), fluvel_ip::VolumeAxis::Axial},
        {tr("Coronal"), fluvel_ip::VolumeAxis::Coronal},
        {tr("Sagittal"), fluvel_ip::VolumeAxis::Sagittal}};

    auto* directionRow = new QHBoxLayout;
    directionRow->addStretch(1);
    directionRow->addWidget(obliqueButton_);

    connect(obliqueButton_, &QRadioButton::clicked, this,
            [this]
            {
                // The direction and the zoom (a double click maximizes the view).
                view_->resetCamera();
                checkDirection(obliqueButton_);
            });

    for (std::size_t i = 0; i < axisButtons_.size(); ++i)
    {
        const auto& [text, axis] = directions[i];

        auto* button = new QRadioButton(text, this);
        button->setAutoExclusive(false);
        axisButtons_[i] = button;
        directionRow->addWidget(button);

        connect(button, &QRadioButton::clicked, this,
                [this, button, axis]
                {
                    view_->setViewAxis(axis);
                    checkDirection(button);
                });
    }

    directionRow->addStretch(1);
    directionRow->addWidget(imageCheck_);
    directionRow->addWidget(planesCheck_);
    directionRow->addWidget(contourCheck_);

    // Turning the volume by hand leaves the standard directions; a double click returns to the
    // oblique one.
    connect(view_, &Volume3DView::cameraTurned, this,
            [this]
            {
                checkDirection(nullptr);
            });
    connect(view_, &Volume3DView::toggleFullscreenRequested, this,
            &Volume3DPanel::toggleFullscreenRequested);

    obliqueButton_->setChecked(true);

    // The layers met along a line of sight, from the viewer (0, 1...) or from the back (-1, -2...).
    layerCombo_ = new QComboBox(this);
    layerCombo_->setToolTip(
        tr("Layer of the surface to show when a line of sight crosses several of them (the skin, "
           "the skull, the brain...), counted from the viewer or from the back."));

    const std::pair<QString, int> layers[] = {{tr("1st"), 0},
                                              {tr("2nd"), 1},
                                              {tr("3rd"), 2},
                                              {tr("4th"), 3},
                                              {tr("5th"), 4},
                                              {tr("6th"), 5},
                                              {tr("Last"), -1},
                                              {tr("2nd from last"), -2},
                                              {tr("3rd from last"), -3},
                                              {tr("4th from last"), -4}};

    for (const auto& [text, layer] : layers)
        layerCombo_->addItem(text, layer);

    auto* shellRow = new QHBoxLayout;
    shellRow->addWidget(shellCaption);
    shellRow->addWidget(shellSlider_, 1);
    shellRow->addWidget(shellLabel_);
    shellRow->addWidget(layerCombo_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(view_, 1);
    layout->addLayout(directionRow);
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

    layerCombo_->setCurrentIndex(
        std::max(0, layerCombo_->findData(settings.value(kLayerKey, kDefaultLayer).toInt())));
    view_->setContourLayer(layerCombo_->currentData().toInt());

    planesCheck_->setChecked(settings.value(kPlanesKey, true).toBool());
    view_->setPlanesVisible(planesCheck_->isChecked());

    imageCheck_->setChecked(settings.value(kImageKey, true).toBool());
    view_->setImageVisible(imageCheck_->isChecked());

    contourCheck_->setChecked(settings.value(kContourKey, true).toBool());
    view_->setContourVisible(contourCheck_->isChecked());

    paletteCombo_->setCurrentIndex(
        std::max(0, paletteCombo_->findData(settings.value(kPaletteKey, kDefaultPalette).toInt())));
    view_->setPalette(static_cast<Palette3D>(paletteCombo_->currentData().toInt()));

    const int savedIndex = modeCombo_->findData(settings.value(kModeKey, kDefaultMode).toInt());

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

    connect(paletteCombo_, &QComboBox::activated, this,
            [this](int index)
            {
                QSettings().setValue(kPaletteKey, paletteCombo_->itemData(index));
                view_->setPalette(static_cast<Palette3D>(paletteCombo_->itemData(index).toInt()));
            });

    connect(layerCombo_, &QComboBox::activated, this,
            [this](int index)
            {
                QSettings().setValue(kLayerKey, layerCombo_->itemData(index));
                view_->setContourLayer(layerCombo_->itemData(index).toInt());
            });

    connect(planesCheck_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                QSettings().setValue(kPlanesKey, checked);
                view_->setPlanesVisible(checked);
            });

    connect(view_, &Volume3DView::unavailable, this, &Volume3DPanel::unavailable);

    connect(imageCheck_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                QSettings().setValue(kImageKey, checked);
                view_->setImageVisible(checked);
                applyMode();
            });

    connect(contourCheck_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                QSettings().setValue(kContourKey, checked);
                view_->setContourVisible(checked);
                applyMode();
            });

    applyMode();
}

void Volume3DPanel::checkDirection(QRadioButton* checked)
{
    obliqueButton_->setChecked(obliqueButton_ == checked);

    for (QRadioButton* button : axisButtons_)
        button->setChecked(button == checked);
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

    // The mode only changes the image: the surface of the segmentation and the planes do not
    // depend on it when the image is hidden.
    const bool imageShown = imageCheck_->isChecked();

    modeCombo_->setEnabled(imageShown);
    paletteCombo_->setEnabled(imageShown);

    // The segmentation does not depend on the image or on the mode: its opacity stays available
    // (translucent, the surfaces behind the first one are seen through it).
    shellSlider_->setEnabled(contourCheck_->isChecked());
    layerCombo_->setEnabled(contourCheck_->isChecked());
    strengthSlider_->setEnabled(imageShown && !maximum);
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
