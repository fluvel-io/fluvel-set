// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_projection_view.hpp"

#include "application_settings_types.hpp"
#include "autofit_behavior.hpp"
#include "color_adapters.hpp"
#include "compass_overlay.hpp"
#include "drag_behavior.hpp"
#include "fullscreen_behavior.hpp"
#include "image_adapters.hpp"
#include "image_viewer_widget.hpp"
#include "interaction_set.hpp"
#include "pan_behavior.hpp"
#include "volume_cursor.hpp"
#include "volume_palette.hpp"
#include "volume_plane_style.hpp"
#include "volume_slice_view.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QGraphicsPixmapItem>
#include <QPainter>
#include <QGraphicsPolygonItem>
#include <QGraphicsScene>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QRadioButton>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <utility>

namespace fluvel
{

namespace
{

/// The gray image seen through a table of 256 colors (the image itself when the table is empty).
QImage coloredImage(const QImage& gray, const QVector<QRgb>& table)
{
    if (table.isEmpty())
        return gray;

    const QImage source = gray.format() == QImage::Format_Grayscale8
                              ? gray
                              : gray.convertToFormat(QImage::Format_Grayscale8);

    QImage indexed(source.width(), source.height(), QImage::Format_Indexed8);
    indexed.setColorTable(table);

    for (int y = 0; y < source.height(); ++y)
        std::memcpy(indexed.scanLine(y), source.constScanLine(y),
                    static_cast<std::size_t>(source.width()));

    return indexed.convertToFormat(QImage::Format_RGB32);
}

constexpr auto kImageKey = "volume/mip_image";
constexpr auto kPlanesKey = "volume/mip_planes";
constexpr auto kContourKey = "volume/mip_contour";
constexpr auto kContourLayerKey = "volume/mip_contour_layer";
constexpr auto kModeKey = "volume/mip_mode";
constexpr auto kDepthKey = "volume/mip_depth";
constexpr auto kThresholdKey = "volume/mip_threshold";

/// Time between two shells of a running segmentation (the level sets in between are dropped).
constexpr int kContourMilliseconds = 100;

/// A surface of more voxels is drawn with a part of them, to bound the time of an image.
constexpr std::size_t kMaxContourVoxels = 600'000;

/// Time without any change of the settings before the full image is computed.
constexpr int kSettleMilliseconds = 200;

/// Largest side of the full image, in pixels.
constexpr int kMaxImageSide = 720;

/// Smallest side of any image.
constexpr int kMinImageSide = 64;

/// The fast images made while the volume is turned have this fraction of the side of the full
/// image (1 / 2: a quarter of the pixels).
constexpr int kPreviewDivisor = 2;

/// Each pixel of an image is the mean of this many by this many rays (antialiasing): the fast
/// images, and the full image once the volume stops. 1 turns it off.
constexpr int kPreviewSupersampling = 2;
constexpr int kFinalSupersampling = 2;

/// A volume with fewer voxels is turned at full resolution, even for the fast images.
constexpr std::size_t kReduceFromVoxels = 8'000'000;

/// Angle added for each pixel of a drag, in radians (a drag over 300 pixels is a half turn).
constexpr double kRadiansPerPixel = std::numbers::pi / 300.0;

constexpr std::size_t indexOf(fluvel_ip::VolumeAxis axis) noexcept
{
    return static_cast<std::size_t>(axis);
}

/// Camera of the axial (seen from the feet), coronal (from the front) and sagittal (from the
/// left of the screen, the front of the patient on the left) views.
fluvel_ip::ProjectionCamera cameraOf(fluvel_ip::VolumeAxis axis)
{
    constexpr double kQuarter = std::numbers::pi / 2.0;

    switch (axis)
    {
        case fluvel_ip::VolumeAxis::Axial:
            return {0.0, -kQuarter};
        case fluvel_ip::VolumeAxis::Sagittal:
            return {-kQuarter, 0.0};
        case fluvel_ip::VolumeAxis::Coronal:
            break;
    }

    return {0.0, 0.0};
}

/// Camera of the oblique view: three quarters (45 degrees to the left), seen from above (30
/// degrees), the patient looking toward the left and the bottom of the screen. It is the view
/// shown at start.
fluvel_ip::ProjectionCamera obliqueCamera()
{
    constexpr double kDegree = std::numbers::pi / 180.0;

    return {-45.0 * kDegree, 30.0 * kDegree};
}

/// Brings an angle back to [-pi, pi].
double wrapped(double angle)
{
    constexpr double kTwoPi = 2.0 * std::numbers::pi;

    angle = std::fmod(angle + std::numbers::pi, kTwoPi);

    if (angle < 0.0)
        angle += kTwoPi;

    return angle - std::numbers::pi;
}

/// Size of the images: a square that holds the volume whatever its direction.
struct ImageGeometry
{
    int side{0};
    double pixelSize{1.0};
};

ImageGeometry imageGeometry(const AnyVolume& volume, int maxSide)
{
    const auto [w, h, d] = volume.visit(
        [](const auto& v)
        {
            return std::array<int, 3>{v.view().width(), v.view().height(), v.view().depth()};
        });

    const auto& s = volume.spacing();
    const double lx = w * s.x;
    const double ly = h * s.y;
    const double lz = d * s.z;
    const double diagonal = std::sqrt(lx * lx + ly * ly + lz * lz);
    const double smallest = std::min({s.x, s.y, s.z});

    // One pixel per voxel along the longest diagonal, within the limits.
    const int side = std::clamp(static_cast<int>(std::ceil(diagonal / smallest)), kMinImageSide,
                                std::max(kMinImageSide, maxSide));

    return {side, diagonal / side};
}

/// Renders an image of @p side pixels where each pixel is the mean of @p supersampling squared
/// rays (a larger image is rendered, then reduced). Same extent as an image without it.
fluvel_ip::VoxelProjection
renderAntialiased(const AnyVolume& source, const VolumeOrientation& orientation,
                  const fluvel_ip::ProjectionCamera& camera, int side, double pixelSize,
                  const fluvel_ip::RenderOptions& options, int supersampling)
{
    if (supersampling <= 1)
        return source.renderProjection(orientation, camera, side, side, pixelSize, options);

    const auto large =
        source.renderProjection(orientation, camera, side * supersampling, side * supersampling,
                                pixelSize / supersampling, options);

    // A surface is black where there is nothing: its edge is softened by the mean. The other
    // modes keep the values of the rays that met the volume.
    return fluvel_ip::reduceProjection(large, supersampling,
                                       options.mode == fluvel_ip::RenderMode::Surface);
}

std::size_t voxelCount(const AnyVolume& volume)
{
    return volume.visit(
        [](const auto& v)
        {
            return static_cast<std::size_t>(v.view().width()) *
                   static_cast<std::size_t>(v.view().height()) *
                   static_cast<std::size_t>(v.view().depth());
        });
}

} // namespace

VolumeProjectionView::VolumeProjectionView(QWidget* parent)
    : QWidget(parent)
{
    // Same gestures as the slice views: the left button acts (here it turns the volume), the
    // middle one pans a zoomed image and the right one sets the contrast.
    ViewConfig view;
    view.algorithmOverlayEnabled = false;
    view.miniMapEnabled = true;

    viewer_ = new ImageViewerWidget(view, this);
    // The volume window takes the drops, wherever they fall on it.
    viewer_->setAcceptDrops(false);
    viewer_->setBackgroundBrush(Qt::black);
    viewer_->setMinimumSize(120, 120);
    viewer_->setToolTip(tr("Left-drag to turn the volume, wheel to zoom, middle-drag to pan, "
                           "right-drag to adjust the contrast.") +
                        QLatin1Char('\n') + tr("Double-click to maximize the view."));

    compass_ = new CompassOverlay(viewer_->viewport());

    auto* interaction = new InteractionSet;
    interaction->addBehavior(std::make_unique<AutoFitBehavior>());
    interaction->addBehavior(std::make_unique<PanBehavior>(Qt::MiddleButton));
    interaction->addBehavior(std::make_unique<DragBehavior>(Qt::RightButton,
                                                            [this](int dx, int dy)
                                                            {
                                                                emit windowDragged(dx, dy);

                                                                // The window is already the new
                                                                // one: shown in a corner, so that
                                                                // it does not move with the mouse.
                                                                viewer_->showCornerMessage(
                                                                    windowDescription(window_));
                                                            }));
    interaction->addBehavior(std::make_unique<DragBehavior>(
        Qt::LeftButton,
        [this](int dx, int dy)
        {
            camera_.yaw = wrapped(camera_.yaw + dx * kRadiansPerPixel);
            camera_.pitch = wrapped(camera_.pitch + dy * kRadiansPerPixel);

            // The volume no longer lies in one of the three views.
            updateButtons(std::nullopt);
            requestImage(false);
        },
        [this]
        {
            requestImage(true);
        }));
    interaction->addBehavior(std::make_unique<FullscreenBehavior>());
    viewer_->setInteraction(interaction);

    connect(viewer_, &ImageViewerWidget::toggleFullscreenRequested, this,
            &VolumeProjectionView::toggleFullscreenRequested);

    obliqueButton_ = new QRadioButton(tr("Oblique"), this);
    obliqueButton_->setToolTip(tr("Three-quarter view from above."));

    buttons_[indexOf(fluvel_ip::VolumeAxis::Axial)] = new QRadioButton(tr("Axial"), this);
    buttons_[indexOf(fluvel_ip::VolumeAxis::Coronal)] = new QRadioButton(tr("Coronal"), this);
    buttons_[indexOf(fluvel_ip::VolumeAxis::Sagittal)] = new QRadioButton(tr("Sagittal"), this);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);

    // Same behavior as the other buttons (see below).
    obliqueButton_->setAutoExclusive(false);
    buttonRow->addWidget(obliqueButton_);
    connect(obliqueButton_, &QRadioButton::clicked, this, &VolumeProjectionView::setObliqueView);

    for (std::size_t i = 0; i < buttons_.size(); ++i)
    {
        // Not exclusive by themselves: turning the volume unchecks all of them, and a click on
        // the checked one must still put the volume back.
        buttons_[i]->setAutoExclusive(false);
        buttonRow->addWidget(buttons_[i]);

        connect(buttons_[i], &QRadioButton::clicked, this,
                [this, i]
                {
                    setView(static_cast<fluvel_ip::VolumeAxis>(i));
                });
    }

    buttonRow->addStretch(1);

    imageCheck_ = new QCheckBox(tr("Volume"), this);
    imageCheck_->setToolTip(
        tr("Show the volume. Hide it to see the surface of the segmentation alone."));
    imageCheck_->setChecked(QSettings().value(kImageKey, true).toBool());

    connect(imageCheck_, &QCheckBox::toggled, this,
            [this](bool shown)
            {
                QSettings().setValue(kImageKey, shown);
                updateModeControls();
                updatePlanes();
                updateCanvas();
            });

    planesCheck_ = new QCheckBox(tr("Planes"), this);
    planesCheck_->setToolTip(tr("Show the planes of the three slice views."));
    planesCheck_->setChecked(QSettings().value(kPlanesKey, true).toBool());
    buttonRow->insertWidget(0, planesCheck_);

    connect(planesCheck_, &QCheckBox::toggled, this,
            [this](bool shown)
            {
                QSettings().setValue(kPlanesKey, shown);
                updatePlanes();
            });

    contourCheck_ = new QCheckBox(tr("Segmentation"), this);
    contourCheck_->setToolTip(tr("Show the surface of the segmentation, even inside the volume."));
    contourCheck_->setChecked(QSettings().value(kContourKey, true).toBool());

    // The layers met along a ray, from the viewer (0, 1...) or from the back (-1, -2...).
    contourLayerCombo_ = new QComboBox(this);
    contourLayerCombo_->setToolTip(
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
        contourLayerCombo_->addItem(text, layer);

    contourLayerCombo_->setCurrentIndex(
        std::max(0, contourLayerCombo_->findData(QSettings().value(kContourLayerKey, 0).toInt())));
    contourLayerCombo_->setEnabled(contourCheck_->isChecked());

    connect(contourLayerCombo_, &QComboBox::activated, this,
            [this](int index)
            {
                QSettings().setValue(kContourLayerKey, contourLayerCombo_->itemData(index));
                updateContour();
            });

    contourTimer_ = new QTimer(this);
    contourTimer_->setSingleShot(true);
    contourTimer_->setInterval(kContourMilliseconds);

    connect(contourTimer_, &QTimer::timeout, this,
            [this]
            {
                collectContour();
                updateContour();
                emit contourRefreshed();
            });

    connect(contourCheck_, &QCheckBox::toggled, this,
            [this](bool shown)
            {
                QSettings().setValue(kContourKey, shown);
                contourLayerCombo_->setEnabled(shown);
                collectContour();
                updateContour();
            });

    modeCombo_ = new QComboBox(this);
    modeCombo_->addItem(tr("Maximum"), static_cast<int>(fluvel_ip::RenderMode::Maximum));
    modeCombo_->addItem(tr("Depth"), static_cast<int>(fluvel_ip::RenderMode::DepthWeighted));
    modeCombo_->addItem(tr("Local"), static_cast<int>(fluvel_ip::RenderMode::Local));
    modeCombo_->addItem(tr("Surface"), static_cast<int>(fluvel_ip::RenderMode::Surface));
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

    paletteCombo_ = createPaletteCombo(this);
    selectPalette(paletteCombo_, palette_);

    connect(paletteCombo_, &QComboBox::activated, this,
            [this]
            {
                const VolumePalette palette = selectedPalette(paletteCombo_);
                setPalette(palette);
                emit paletteChanged(palette);
            });

    strengthSlider_ = new QSlider(Qt::Horizontal, this);
    strengthSlider_->setRange(0, 100);

    strengthLabel_ = new QLabel(this);
    strengthLabel_->setMinimumWidth(40);
    strengthLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    settleTimer_ = new QTimer(this);
    settleTimer_->setSingleShot(true);
    settleTimer_->setInterval(kSettleMilliseconds);

    connect(settleTimer_, &QTimer::timeout, this,
            [this]
            {
                requestImage(true);
            });

    connect(modeCombo_, &QComboBox::activated, this,
            [this](int index)
            {
                setMode(static_cast<fluvel_ip::RenderMode>(modeCombo_->itemData(index).toInt()));
            });

    connect(strengthSlider_, &QSlider::valueChanged, this,
            [this](int percent)
            {
                setStrength(percent);
            });

    // One row per layer: its check box, then what it is made of.
    auto* modeRow = new QHBoxLayout;
    modeRow->addWidget(imageCheck_);
    modeRow->addWidget(modeCombo_);
    modeRow->addWidget(paletteCombo_);
    modeRow->addWidget(strengthSlider_, 1);
    modeRow->addWidget(strengthLabel_);

    auto* contourRow = new QHBoxLayout;
    contourRow->addWidget(contourCheck_);
    contourRow->addStretch(1);
    contourRow->addWidget(contourLayerCombo_);

    // The sliders of the two rows start at the same place.
    const int checkWidth =
        std::max({planesCheck_->sizeHint().width(), imageCheck_->sizeHint().width(),
                  contourCheck_->sizeHint().width()});
    planesCheck_->setMinimumWidth(checkWidth);
    imageCheck_->setMinimumWidth(checkWidth);
    contourCheck_->setMinimumWidth(checkWidth);

    // As wide as the check box on the left, so that the buttons stay centered.
    buttonRow->addSpacing(checkWidth);

    // The rows under the image are in one widget, so that a maximized view can move them.
    controls_ = new QWidget(this);

    auto* controlsLayout = new QVBoxLayout(controls_);
    controlsLayout->setContentsMargins(0, 0, 0, 0);
    controlsLayout->addLayout(buttonRow);
    controlsLayout->addLayout(modeRow);
    controlsLayout->addLayout(contourRow);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->addWidget(viewer_, 1);
    layout->addWidget(controls_);

    // The oblique view is always the one at start: it shows the volume best.
    const QSettings settings;

    camera_ = obliqueCamera();
    updateButtons(std::nullopt, true);

    // The combo must show the restored mode, not only the view use it.
    const int savedModeIndex = modeCombo_->findData(settings.value(kModeKey, 0).toInt());

    if (savedModeIndex >= 0)
    {
        modeCombo_->setCurrentIndex(savedModeIndex);
        mode_ = static_cast<fluvel_ip::RenderMode>(modeCombo_->itemData(savedModeIndex).toInt());
    }

    depthPercent_ = std::clamp(settings.value(kDepthKey, depthPercent_).toInt(), 0, 100);
    thresholdPercent_ =
        std::clamp(settings.value(kThresholdKey, thresholdPercent_).toInt(), 0, 100);

    updateModeControls();
    updateCanvas();
}

VolumeProjectionView::~VolumeProjectionView()
{
    stopWorker();
}

void VolumeProjectionView::stopWorker()
{
    if (cancel_)
        cancel_->store(true);

    if (worker_.joinable())
        worker_.join();

    busy_ = false;
    previewOnly_ = false;
}

void VolumeProjectionView::setVolume(std::shared_ptr<const AnyVolume> volume,
                                     const VolumeOrientation& orientation)
{
    stopWorker();

    volume_ = std::move(volume);
    orientation_ = orientation;
    reduced_.reset();
    projection_ = {};
    window_ = volume_ ? volume_->defaultWindow() : fluvel_ip::VoxelWindow{};

    // A segmentation belongs to the previous volume.
    phi_.reset();
    contourVoxels_.clear();
    contourStale_ = false;

    updateCanvas();
    requestImage(true);
}

void VolumeProjectionView::setOrientation(const VolumeOrientation& orientation)
{
    if (orientation == orientation_)
        return;

    stopWorker();

    orientation_ = orientation;
    projection_ = {};

    updateCanvas();
    requestImage(true);
}

void VolumeProjectionView::setWindow(const fluvel_ip::VoxelWindow& window)
{
    window_ = window;
    updateCanvas();

    // The threshold of these modes is a share of the window: the image must be computed again.
    if (usesThreshold())
        settingsChanged();
}

QWidget* VolumeProjectionView::controlsWidget() const
{
    return controls_;
}

QWidget* VolumeProjectionView::displayWidget() const
{
    return viewer_;
}

void VolumeProjectionView::setPalette(VolumePalette palette)
{
    palette_ = palette;
    selectPalette(paletteCombo_, palette);
    updateCanvas();
}

fluvel_ip::RenderMode VolumeProjectionView::mode() const
{
    return mode_;
}

void VolumeProjectionView::setMode(fluvel_ip::RenderMode mode)
{
    if (mode == mode_)
        return;

    mode_ = mode;

    QSettings settings;
    settings.setValue(kModeKey, static_cast<int>(mode_));

    const int index = modeCombo_->findData(static_cast<int>(mode_));
    modeCombo_->setCurrentIndex(index);

    updateModeControls();
    settingsChanged();
}

bool VolumeProjectionView::usesThreshold() const
{
    return mode_ == fluvel_ip::RenderMode::Local || mode_ == fluvel_ip::RenderMode::Surface;
}

int VolumeProjectionView::strength() const
{
    return usesThreshold() ? thresholdPercent_ : depthPercent_;
}

void VolumeProjectionView::setStrength(int percent)
{
    percent = std::clamp(percent, 0, 100);

    if (mode_ == fluvel_ip::RenderMode::Maximum || percent == strength())
        return;

    const bool threshold = usesThreshold();

    (threshold ? thresholdPercent_ : depthPercent_) = percent;

    QSettings settings;
    settings.setValue(threshold ? kThresholdKey : kDepthKey, percent);

    updateModeControls();
    settingsChanged();
}

void VolumeProjectionView::updateModeControls()
{
    const bool maximum = mode_ == fluvel_ip::RenderMode::Maximum;

    {
        const QSignalBlocker blocker(strengthSlider_);
        strengthSlider_->setValue(strength());
    }

    // The mode only changes the image: the surface of the segmentation and the planes do not
    // depend on it when the image is hidden.
    const bool imageShown = imageCheck_->isChecked();

    modeCombo_->setEnabled(imageShown);
    strengthSlider_->setEnabled(imageShown && !maximum);
    strengthLabel_->setText(maximum ? QString() : QStringLiteral("%1 %").arg(strength()));

    strengthSlider_->setToolTip(
        usesThreshold()
            ? tr("Brightness, as a share of the contrast window, that a structure must reach to "
                 "hide what is behind it.")
            : tr("How much the voxels at the back are darkened."));
}

fluvel_ip::RenderOptions VolumeProjectionView::modeOptions() const
{
    fluvel_ip::RenderOptions options;
    options.mode = mode_;
    options.recordDepth = true; // the planes are hidden behind a surface
    options.depthStrength = depthPercent_ / 100.0;
    options.threshold = window_.low + (thresholdPercent_ / 100.0) * (window_.high - window_.low);

    if (volume_ && !volume_->isEmpty())
    {
        const auto range = volume_->displayRange();

        // Fade toward the lowest value of the volume, which is shown as black.
        options.depthFloor = range.first;

        // The padding value of a scanner (outside the displayed range) must not count.
        if (range.second > range.first)
        {
            options.validMin = range.first;
            options.validMax = range.second;
        }
    }

    return options;
}

void VolumeProjectionView::settingsChanged()
{
    requestImage(false);
    settleTimer_->start();
}

void VolumeProjectionView::setView(fluvel_ip::VolumeAxis axis)
{
    camera_ = cameraOf(axis);
    updateButtons(axis);
    requestImage(true);
}

void VolumeProjectionView::setObliqueView()
{
    camera_ = obliqueCamera();
    updateButtons(std::nullopt, true);
    requestImage(true);
}

fluvel_ip::ProjectionCamera VolumeProjectionView::camera() const
{
    return camera_;
}

void VolumeProjectionView::setCamera(const fluvel_ip::ProjectionCamera& camera)
{
    camera_ = {wrapped(camera.yaw), wrapped(camera.pitch)};
    updateButtons(std::nullopt);
    requestImage(true);
}

bool VolumeProjectionView::isBusy() const
{
    return busy_;
}

void VolumeProjectionView::updateButtons(std::optional<fluvel_ip::VolumeAxis> checked,
                                         bool obliqueChecked)
{
    obliqueButton_->setChecked(obliqueChecked);

    for (std::size_t i = 0; i < buttons_.size(); ++i)
        buttons_[i]->setChecked(checked && indexOf(*checked) == i);
}

void VolumeProjectionView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);

    if (imageStale_)
        requestImage(true);
}

void VolumeProjectionView::requestImage(bool finalImage)
{
    // The planes follow the camera at once, before the image is ready.
    updatePlanes();

    if (!volume_ || volume_->isEmpty())
        return;

    // A hidden view (the 3D view is on top of it, or its dock is closed) computes nothing.
    if (!isVisible())
    {
        imageStale_ = true;
        return;
    }

    imageStale_ = false;

    // While the volume is turned, a fast image in progress is left to finish, and the next one
    // is made for the latest direction. Waiting for it costs a few tens of milliseconds; a
    // cancellation at every movement would starve the display.
    if (!finalImage && busy_ && previewOnly_)
    {
        previewPending_ = true;
        return;
    }

    // Any other image in progress is for a direction that is no longer the current one.
    stopWorker();
    previewPending_ = false;
    previewOnly_ = !finalImage;

    cancel_ = std::make_shared<std::atomic<bool>>(false);
    busy_ = true;

    const quint64 generation = ++generation_;
    const auto cancel = cancel_;
    const auto volume = volume_;
    const auto orientation = orientation_;
    const auto reducedAtStart = reduced_;
    const auto camera = camera_;
    const auto modeSettings = modeOptions();
    const bool large = voxelCount(*volume) >= kReduceFromVoxels;

    worker_ = std::thread(
        [this, generation, cancel, volume, orientation, reducedAtStart, camera, modeSettings,
         finalImage, large]
        {
            auto reduced = reducedAtStart;

            const auto cancelled = [&]
            {
                return cancel->load();
            };

            // 1. The fast and coarse image, from a reduced copy when the volume is large.
            {
                if (large && !reduced)
                    reduced = volume->reducedByMaximum(cancel.get(), true);

                if (cancelled())
                    return;

                const AnyVolume& source = (large && reduced) ? *reduced : *volume;

                const auto fullGeometry = imageGeometry(*volume, kMaxImageSide);
                const int side = std::max(kMinImageSide, fullGeometry.side / kPreviewDivisor);

                fluvel_ip::RenderOptions options = modeSettings;
                options.stepScale = large ? 1.0 : 2.0;
                options.cancel = cancel.get();

                auto projection =
                    renderAntialiased(source, orientation, camera, side,
                                      fullGeometry.pixelSize * fullGeometry.side / side, options,
                                      kPreviewSupersampling);

                if (cancelled())
                    return;

                QMetaObject::invokeMethod(
                    this,
                    [this, generation, reduced, finalImage, camera, mode = modeSettings.mode,
                     p = std::move(projection)]() mutable
                    {
                        showResult(generation, std::move(p), mode, camera, true, !finalImage,
                                   reduced);
                    },
                    Qt::QueuedConnection);
            }

            // 2. The full image.
            if (!finalImage)
                return;

            const auto geometry = imageGeometry(*volume, kMaxImageSide);

            fluvel_ip::RenderOptions options = modeSettings;
            options.cancel = cancel.get();

            auto projection = renderAntialiased(*volume, orientation, camera, geometry.side,
                                                geometry.pixelSize, options, kFinalSupersampling);

            if (cancelled())
                return;

            QMetaObject::invokeMethod(
                this,
                [this, generation, camera, mode = modeSettings.mode,
                 p = std::move(projection)]() mutable
                {
                    showResult(generation, std::move(p), mode, camera, false, true, nullptr);
                },
                Qt::QueuedConnection);
        });
}

void VolumeProjectionView::showResult(quint64 generation, fluvel_ip::VoxelProjection projection,
                                      fluvel_ip::RenderMode mode,
                                      const fluvel_ip::ProjectionCamera& camera, bool preview,
                                      bool last, std::shared_ptr<const AnyVolume> reduced)
{
    // A result computed for a direction that has changed since is dropped.
    if (generation != generation_)
        return;

    if (reduced)
        reduced_ = std::move(reduced);

    projection_ = std::move(projection);
    projectionMode_ = mode;
    projectionCamera_ = camera;

    if (last)
    {
        busy_ = false;

        if (previewPending_)
        {
            previewPending_ = false;
            requestImage(false);
        }
    }

    updateCanvas();
    emit imageShown(preview);
}

void VolumeProjectionView::setCursor(VolumeCursor* cursor)
{
    if (cursor == cursor_)
        return;

    if (cursor_)
        disconnect(cursor_, &VolumeCursor::positionChanged, this, nullptr);

    cursor_ = cursor;

    if (cursor_)
        connect(cursor_, &VolumeCursor::positionChanged, this, &VolumeProjectionView::updatePlanes);

    updatePlanes();
}

void VolumeProjectionView::updatePlanes()
{
    QGraphicsScene* scene = viewer_->scene();

    if (!scene)
        return;

    if (!planeItems_[0])
    {
        // Sagittal (x), coronal (y) and axial (z), in the colors of their views.
        const std::array<fluvel_ip::VolumeAxis, 3> planes{fluvel_ip::VolumeAxis::Sagittal,
                                                          fluvel_ip::VolumeAxis::Coronal,
                                                          fluvel_ip::VolumeAxis::Axial};

        for (int k = 0; k < 3; ++k)
        {
            QColor color = planeColor(planes[k]);

            QPen pen(color, 1.5);
            pen.setCosmetic(true);

            color.setAlpha(28);

            auto* item = scene->addPolygon(QPolygonF(), pen, QBrush(color));
            item->setZValue(50.0);
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->hide();
            planeItems_[k] = item;
        }
    }

    const bool visible = planesCheck_->isChecked() && cursor_ && volume_ && !volume_->isEmpty() &&
                         !projection_.isEmpty();

    // A surface (modes Surface and Local) hides the part of the planes that lies behind it.
    const bool hasSurface = imageCheck_->isChecked() &&
                            (projectionMode_ == fluvel_ip::RenderMode::Surface ||
                             projectionMode_ == fluvel_ip::RenderMode::Local) &&
                            !projection_.depths.empty();

    if (!planeImageItem_)
    {
        planeImageItem_ = scene->addPixmap(QPixmap());
        planeImageItem_->setZValue(50.0);
        planeImageItem_->setAcceptedMouseButtons(Qt::NoButton);
        planeImageItem_->hide();
    }

    for (auto* item : planeItems_)
        item->setVisible(visible && !hasSurface);

    planeImageItem_->setVisible(visible && hasSurface);

    if (!visible)
        return;

    const auto geometry = imageGeometry(*volume_, kMaxImageSide);
    const auto [cx, cy, cz] = cursor_->position();

    if (hasSurface)
    {
        // Sagittal (x), coronal (y) and axial (z): the planes perpendicular to each axis.
        const auto rgb = [](fluvel_ip::VolumeAxis plane)
        {
            const QColor color = planeColor(plane);
            return std::array<std::uint8_t, 3>{static_cast<std::uint8_t>(color.red()),
                                               static_cast<std::uint8_t>(color.green()),
                                               static_cast<std::uint8_t>(color.blue())};
        };

        const auto pixels = volume_->renderPlanes(
            orientation_, projectionCamera_, geometry.side, geometry.side, geometry.pixelSize,
            {static_cast<double>(cx), static_cast<double>(cy), static_cast<double>(cz)},
            {rgb(fluvel_ip::VolumeAxis::Sagittal), rgb(fluvel_ip::VolumeAxis::Coronal),
             rgb(fluvel_ip::VolumeAxis::Axial)},
            &projection_);

        const QImage image(pixels.data(), geometry.side, geometry.side,
                           static_cast<qsizetype>(geometry.side) * 4,
                           QImage::Format_RGBA8888_Premultiplied);

        planeImageItem_->setPixmap(QPixmap::fromImage(image));
        return;
    }

    // Positions of the planes and limits of the box of the volume, along x, y and z (the center
    // of voxel i is at i).
    const double at[3] = {static_cast<double>(cx), static_cast<double>(cy),
                          static_cast<double>(cz)};
    const double low[3] = {-0.5, -0.5, -0.5};
    const double high[3] = {volume_->width() - 0.5, volume_->height() - 0.5,
                            volume_->depth() - 0.5};

    for (int k = 0; k < 3; ++k)
    {
        // The two other axes give the sides of the rectangle.
        const int a = (k + 1) % 3;
        const int b = (k + 2) % 3;

        const double corners[4][2] = {
            {low[a], low[b]}, {high[a], low[b]}, {high[a], high[b]}, {low[a], high[b]}};

        QPolygonF polygon;

        for (const auto& corner : corners)
        {
            double p[3];
            p[k] = at[k];
            p[a] = corner[0];
            p[b] = corner[1];

            const auto s =
                volume_->projectPoint(orientation_, camera_, geometry.side, geometry.side,
                                      geometry.pixelSize, p[0], p[1], p[2]);
            polygon << QPointF(s[0], s[1]);
        }

        planeItems_[k]->setPolygon(polygon);
    }
}

void VolumeProjectionView::setLevelSet(std::shared_ptr<const fluvel_ip::DiscreteLevelSetND<3>> phi)
{
    phi_ = std::move(phi);

    if (!phi_)
    {
        contourTimer_->stop();
        contourVoxels_.clear();
        contourStale_ = false;
        updateContour();
        return;
    }

    // Nothing is done for a hidden shell. Otherwise the next one is made after a short time,
    // from the last level set: the ones that come before are dropped.
    contourStale_ = true;

    if (contourCheck_->isChecked() && !contourTimer_->isActive())
        contourTimer_->start();
}

QImage VolumeProjectionView::nativeImage() const
{
    QImage image = viewer_->displayFrame().image.convertToFormat(QImage::Format_RGB32);

    if (image.isNull())
        return {};

    // The shell is an image of the same side as the projection, drawn over it.
    if (contourItem_ && contourItem_->isVisible() && !contourItem_->pixmap().isNull())
    {
        QPainter painter(&image);
        painter.drawPixmap(QRect(QPoint(0, 0), image.size()), contourItem_->pixmap());
    }

    return image;
}

void VolumeProjectionView::setContourStyle(const ContourStyleConfig& style)
{
    contourStyle_ = style;

    updateContour();
}

void VolumeProjectionView::collectContour()
{
    if (!contourCheck_->isChecked() || !contourStale_)
        return;

    contourStale_ = false;
    contourVoxels_.clear();

    contourVoxelScale_ = 1.0;

    // The level set may come from a downscaled volume: it is then smaller than the volume shown,
    // and each of its voxels stands for a block of voxels of the volume.
    if (!phi_ || !volume_ || volume_->isEmpty() || phi_->width() <= 0 || phi_->height() <= 0 ||
        phi_->depth() <= 0 || phi_->width() > volume_->width() ||
        phi_->height() > volume_->height() || phi_->depth() > volume_->depth())
        return;

    const double rx = static_cast<double>(volume_->width()) / phi_->width();
    const double ry = static_cast<double>(volume_->height()) / phi_->height();
    const double rz = static_cast<double>(volume_->depth()) / phi_->depth();

    contourVoxelScale_ = std::max({rx, ry, rz});

    const bool scaled = contourVoxelScale_ > 1.0;

    // Index in the volume of the center of the block of a voxel of the level set.
    const auto centerOf = [](int index, double ratio, int size)
    {
        return std::min(size - 1, static_cast<int>((index + 0.5) * ratio));
    };

    for (int z = 0; z < phi_->depth(); ++z)
    {
        for (int y = 0; y < phi_->height(); ++y)
        {
            for (int x = 0; x < phi_->width(); ++x)
            {
                const fluvel_ip::PhiValue value = phi_->at(x, y, z);

                if (value == fluvel_ip::PhiValue::ExteriorBoundary ||
                    value == fluvel_ip::PhiValue::InteriorBoundary)
                {
                    if (scaled)
                        contourVoxels_.push_back({centerOf(x, rx, volume_->width()),
                                                  centerOf(y, ry, volume_->height()),
                                                  centerOf(z, rz, volume_->depth())});
                    else
                        contourVoxels_.push_back({x, y, z});
                }
            }
        }
    }
}

void VolumeProjectionView::updateContour()
{
    QGraphicsScene* scene = viewer_->scene();

    if (!scene)
        return;

    if (!contourItem_)
    {
        contourItem_ = scene->addPixmap(QPixmap());

        // Under the planes.
        contourItem_->setZValue(49.0);
        contourItem_->setAcceptedMouseButtons(Qt::NoButton);
        contourItem_->hide();
    }

    const bool visible = contourCheck_->isChecked() && contourStyle_.outerVisible &&
                         !contourVoxels_.empty() && volume_ && !volume_->isEmpty() &&
                         !projection_.isEmpty();

    contourItem_->setVisible(visible);

    if (!visible)
        return;

    const auto geometry = imageGeometry(*volume_, kMaxImageSide);

    const QColor color = toQColor(contourStyle_.outerColor);

    // With a surface (modes Surface and Local) the part of the shell that lies behind it is
    // fainter, so that the viewer can tell what is in front. Not needed on a black display.
    const bool hasSurface = imageCheck_->isChecked() &&
                            (projectionMode_ == fluvel_ip::RenderMode::Surface ||
                             projectionMode_ == fluvel_ip::RenderMode::Local) &&
                            !projection_.depths.empty();

    // Alone on the black display, the shell is opaque: a translucent one would only be darker.
    const double alpha = imageCheck_->isChecked() ? fluvel_ip::kVoxelSurfaceAlpha : 1.0;

    const std::size_t stride = (contourVoxels_.size() + kMaxContourVoxels - 1) / kMaxContourVoxels;

    // The camera of the image shown: the shell must agree with it, not with a camera that has
    // moved since.
    const auto pixels = volume_->renderVoxelSurface(
        orientation_, projectionCamera_, geometry.side, geometry.side, geometry.pixelSize,
        contourVoxels_,
        {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
         static_cast<std::uint8_t>(color.blue())},
        contourLayerCombo_->currentData().toInt(), alpha, stride,
        hasSurface ? &projection_ : nullptr, contourVoxelScale_);

    if (pixels.empty())
    {
        contourItem_->hide();
        return;
    }

    const QImage image(pixels.data(), geometry.side, geometry.side,
                       static_cast<qsizetype>(geometry.side) * 4,
                       QImage::Format_RGBA8888_Premultiplied);

    contourItem_->setPixmap(QPixmap::fromImage(image));
}

void VolumeProjectionView::updateCanvas()
{
    if (!volume_ || volume_->isEmpty() || projection_.isEmpty())
    {
        viewer_->setImage({});
        viewer_->setText({});
        compass_->setAxes(std::nullopt);
        updateContour();
        return;
    }

    // A surface is made of brightnesses from 0 to 1 and not of values of the volume: the window
    // is only used for the threshold.
    const fluvel_ip::VoxelWindow shown = projectionMode_ == fluvel_ip::RenderMode::Surface
                                             ? fluvel_ip::VoxelWindow{0.0, 1.0}
                                             : window_;

    // The orientation and the voxel spacing are already applied by the rendering: square pixels.
    QImage image = toQImageCopy(fluvel_ip::projectionToGray8(projection_, shown));

    // The projection is still computed (the planes and the shell use it), only not shown.
    if (!imageCheck_->isChecked())
        image.fill(Qt::black);

    // The colors follow the contrast window. A hidden image is black and stays so. A surface is
    // made of brightnesses, not of values: it takes the color of its threshold, lit, as in the 3D
    // view. This comes before the resizing below, which turns the gray levels into another format.
    if (imageCheck_->isChecked())
    {
        const VolumePalette palette = resolvedPalette(palette_, *volume_);
        const auto stops = paletteStops(palette, window_);

        image = coloredImage(image, projectionMode_ == fluvel_ip::RenderMode::Surface
                                        ? surfaceColorTable(stops, thresholdPercent_ / 100.0)
                                        : paletteColorTable(stops));
    }

    // A fast image has fewer pixels than the final one: give them the same size so that the
    // zoom of the viewer does not jump when the final image replaces it.
    const int fullSide = imageGeometry(*volume_, kMaxImageSide).side;
    if (image.width() != fullSide)
        image = image.scaledToWidth(fullSide, Qt::SmoothTransformation);

    viewer_->setImage(image);
    updatePlanes();
    updateContour();

    const auto m = fluvel_ip::cameraMatrix(camera_);

    compass_->setAxes(std::array<QPointF, 3>{QPointF(m[0][0], m[1][0]), QPointF(m[0][1], m[1][1]),
                                             QPointF(m[0][2], m[1][2])});
}

} // namespace fluvel
