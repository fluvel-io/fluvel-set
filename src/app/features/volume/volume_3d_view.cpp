// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_3d_view.hpp"

#include <rhi/qrhi.h>
#include <rhi/qshader.h>

#include "color_adapters.hpp"
#include "volume_plane_style.hpp"
#include <QFile>

#include <QMouseEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace fluvel
{

namespace
{

/// Angle added for each pixel of a drag, in radians (a drag over 300 pixels is a half turn), as
/// in the MIP view.
constexpr double kRadiansPerPixel = std::numbers::pi / 300.0;

/// Camera at start: three quarters (45 degrees to the left), seen from above (30 degrees).
fluvel_ip::ProjectionCamera obliqueCamera()
{
    constexpr double kDegree = std::numbers::pi / 180.0;

    return {-45.0 * kDegree, 30.0 * kDegree};
}

/// Camera of the axial (seen from the feet), coronal (from the front) and sagittal (from the
/// left of the screen) views, the same as in the MIP view.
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

/// A color of a palette and its place from 0 (black) to 1 (white).
struct PaletteStop
{
    float red;
    float green;
    float blue;
    float place;
};

/// The colors of a palette (at most 8): a gray palette has none.
std::vector<PaletteStop> paletteStops(Palette3D palette, const fluvel_ip::VoxelWindow& window)
{
    switch (palette)
    {
        case Palette3D::AnatomyCt:
        {
            // The tissues of a CT are at known values (Hounsfield units): air and lung, fat, soft
            // tissue, vessels with contrast, bone. The places are those of the values in the
            // contrast window, so the colors stay on their tissue when the window moves.
            struct Tissue
            {
                double value;
                float red;
                float green;
                float blue;
            };

            static constexpr Tissue kTissues[] = {
                {-1000.0, 0.00f, 0.00f, 0.10f}, {-600.0, 0.30f, 0.35f, 0.60f},
                {-100.0, 0.95f, 0.82f, 0.40f},  {30.0, 0.88f, 0.45f, 0.42f},
                {200.0, 0.80f, 0.15f, 0.15f},   {350.0, 0.93f, 0.90f, 0.80f},
                {1000.0, 1.00f, 1.00f, 1.00f}};

            const double width = window.high - window.low;

            if (!(width > 0.0))
                return {};

            std::vector<PaletteStop> stops;

            for (const Tissue& tissue : kTissues)
            {
                stops.push_back({tissue.red, tissue.green, tissue.blue,
                                 static_cast<float>((tissue.value - window.low) / width)});
            }

            return stops;
        }
        case Palette3D::Anatomy:
        case Palette3D::AnatomyMri:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.35f, 0.12f, 0.14f, 0.20f},
                    {0.78f, 0.43f, 0.43f, 0.45f},
                    {0.92f, 0.69f, 0.63f, 0.70f},
                    {1.00f, 0.98f, 0.94f, 1.00f}};
        case Palette3D::Fire:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.51f, 0.00f, 0.00f, 0.30f},
                    {1.00f, 0.47f, 0.00f, 0.60f},
                    {1.00f, 0.86f, 0.16f, 0.85f},
                    {1.00f, 1.00f, 1.00f, 1.00f}};
        case Palette3D::Ice:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.00f, 0.16f, 0.55f, 0.35f},
                    {0.00f, 0.63f, 0.86f, 0.70f},
                    {1.00f, 1.00f, 1.00f, 1.00f}};
        case Palette3D::Spectrum:
            return {{0.08f, 0.00f, 0.24f, 0.00f},
                    {0.00f, 0.31f, 1.00f, 0.25f},
                    {0.00f, 0.86f, 0.47f, 0.50f},
                    {1.00f, 0.86f, 0.00f, 0.75f},
                    {1.00f, 0.24f, 0.24f, 1.00f}};
        case Palette3D::Gray:
            break;
    }

    return {};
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

constexpr float kMinZoom = 0.25f;
constexpr float kMaxZoom = 12.f;

/// Half height of the view for a zoom of 1: the box (its longest side is 1) fits in whatever its
/// orientation.
constexpr float kViewHalfHeight = 0.9f;

constexpr int kMinSamples = 64;
constexpr int kMaxSamples = 768;

/// Layout of the uniform block of mip.frag (std140): 22 vec4.
struct Params
{
    float right[4];
    float up[4];
    float forward[4];
    float halfExtent[4];
    float signs[4];
    float window[4];
    float shell[4];
    float render[4];
    float planeAt[4];
    float planeColors[3][4];
    float view[4];
    float contour[4];
    float palette[8][4];
};

static_assert(sizeof(Params) == 352);

QShader loadShader(const QString& resource)
{
    QFile file(resource);

    if (!file.open(QIODevice::ReadOnly))
        return {};

    return QShader::fromSerialized(file.readAll());
}

} // namespace

Volume3DView::Volume3DView(QWidget* parent)
    : QRhiWidget(parent)
    , camera_(obliqueCamera())
{
    setMinimumSize(120, 120);

    // The segmentation is sent to the graphics card at most a few times per second.
    levelSetTimer_.setSingleShot(true);
    levelSetTimer_.setInterval(200);

    connect(&levelSetTimer_, &QTimer::timeout, this,
            [this]
            {
                update();
            });

    connect(this, &QRhiWidget::renderFailed, this, &Volume3DView::unavailable);

    setToolTip(tr("Maximum intensity projection. Drag to turn, wheel to zoom, double click to "
                  "maximize the view."));
}

Volume3DView::~Volume3DView() = default;

void Volume3DView::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    volume_ = std::move(volume);
    volumeDirty_ = true;

    update();
}

void Volume3DView::setPlanePosition(const std::array<int, 3>& position)
{
    planePosition_ = position;

    update();
}

void Volume3DView::setPlanesVisible(bool visible)
{
    planesVisible_ = visible;

    update();
}

void Volume3DView::setRenderMode(Render3DMode mode, int percent)
{
    mode_ = mode;
    strengthPercent_ = std::clamp(percent, 0, 100);

    update();
}

void Volume3DView::setShellOpacity(int percent)
{
    shellPercent_ = std::clamp(percent, 0, 100);

    update();
}

void Volume3DView::setLevelSet(std::shared_ptr<const fluvel_ip::BasicDiscreteLevelSet<3>> phi)
{
    const bool removed = !phi;

    levelSet_ = std::move(phi);
    levelSetDirty_ = true;

    if (removed)
        update();
    else if (!levelSetTimer_.isActive())
        levelSetTimer_.start();
}

void Volume3DView::setContourStyle(const ContourStyleConfig& style)
{
    contourStyle_ = style;

    update();
}

void Volume3DView::setWindow(const fluvel_ip::VoxelWindow& window)
{
    window_ = window;

    update();
}

void Volume3DView::resetCamera()
{
    camera_ = obliqueCamera();
    zoom_ = 1.f;

    update();
}

void Volume3DView::setViewAxis(fluvel_ip::VolumeAxis axis)
{
    camera_ = cameraOf(axis);

    update();
}

void Volume3DView::setObliqueView()
{
    camera_ = obliqueCamera();

    update();
}

void Volume3DView::setImageVisible(bool visible)
{
    imageVisible_ = visible;

    update();
}

void Volume3DView::setPalette(Palette3D palette)
{
    palette_ = palette;

    update();
}

void Volume3DView::setContourLayer(int layer)
{
    contourLayer_ = std::clamp(layer, -4, 8);

    update();
}

void Volume3DView::setContourVisible(bool visible)
{
    contourVisible_ = visible;

    update();
}

void Volume3DView::releaseResources()
{
    pipeline_.reset();
    bindings_.reset();
    sampler_.reset();
    insideTexture_.reset();
    insideSize_ = {0, 0, 0};
    texture_.reset();
    uniformBuffer_.reset();
    vertexBuffer_.reset();

    vertexUploaded_ = false;

    // The textures are lost: they are made again from the volume and the segmentation.
    volumeDirty_ = true;
    levelSetDirty_ = true;
}

void Volume3DView::initialize(QRhiCommandBuffer*)
{
    if (rhi_ != rhi())
    {
        releaseResources();
        rhi_ = rhi();
    }
}

bool Volume3DView::uploadVolume(QRhiResourceUpdateBatch* updates)
{
    pipeline_.reset();
    bindings_.reset();
    texture_.reset();

    volumeDirty_ = false;

    if (!volume_ || volume_->isEmpty())
        return false;

    if (!rhi()->isFeatureSupported(QRhi::ThreeDimensionalTextures))
        return false;

    const int w = volume_->width();
    const int h = volume_->height();
    const int d = volume_->depth();

    // The texture is limited in size: a larger volume is not shown (a reduction by downscale
    // fits it).
    const int limit = rhi()->resourceLimit(QRhi::TextureSizeMax);

    if (w > limit || h > limit || d > limit)
        return false;

    // The same range as the contrast control: the values it can reach.
    const auto [lowest, highest] = volume_->displayRange();
    const fluvel_ip::VoxelWindow standard = volume_->defaultWindow();

    // A CT in Hounsfield units has air near -1000 and bone above 300, an MRI has no such range.
    looksLikeCt_ = lowest <= -300.0 && highest >= 400.0;

    lowest_ = std::min(lowest, standard.low);
    highest_ = std::max(highest, standard.high);

    if (!(highest_ > lowest_))
        highest_ = lowest_ + 1.0;

    const std::vector<std::uint16_t> voxels = volume_->toNormalizedU16(lowest_, highest_);

    texture_.reset(rhi()->newTexture(QRhiTexture::R16, w, h, d, 1, QRhiTexture::ThreeDimensional));

    if (!texture_->create())
    {
        texture_.reset();
        return false;
    }

    // One entry per plane of the 3D texture.
    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    std::vector<QRhiTextureUploadEntry> entries;
    entries.reserve(static_cast<std::size_t>(d));

    for (int z = 0; z < d; ++z)
    {
        const QByteArray plane(
            reinterpret_cast<const char*>(voxels.data() + static_cast<std::size_t>(z) * planeSize),
            static_cast<qsizetype>(planeSize * sizeof(std::uint16_t)));

        entries.emplace_back(z, 0, QRhiTextureSubresourceUploadDescription(plane));
    }

    QRhiTextureUploadDescription description;
    description.setEntries(entries.cbegin(), entries.cend());

    updates->uploadTexture(texture_.get(), description);

    // The box: its longest side is 1, the others follow the spacing of the voxels.
    const auto& spacing = volume_->spacing();

    const double sizeX = w * (spacing.x > 0.0 ? spacing.x : 1.0);
    const double sizeY = h * (spacing.y > 0.0 ? spacing.y : 1.0);
    const double sizeZ = d * (spacing.z > 0.0 ? spacing.z : 1.0);
    const double longest = std::max({sizeX, sizeY, sizeZ});

    // Along the display axes: X = x, V = z and D = y.
    halfExtent_[0] = static_cast<float>(0.5 * sizeX / longest);
    halfExtent_[1] = static_cast<float>(0.5 * sizeZ / longest);
    halfExtent_[2] = static_cast<float>(0.5 * sizeY / longest);

    frame_ = volume_->renderFrame();

    samples_ = std::clamp(std::max({w, h, d}), kMinSamples, kMaxSamples);

    return true;
}

void Volume3DView::createPipeline()
{
    sampler_.reset(rhi()->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                     QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge,
                                     QRhiSampler::ClampToEdge));
    sampler_->create();

    // The texture of the segmentation, empty until there is one.
    insideSize_ = {0, 0, 0};
    insideTexture_.reset();

    bindings_.reset(rhi()->newShaderResourceBindings());
    uploadLevelSet(nullptr);
    setBindings();

    // The voxels of the segmentation are sent by the next rendering.
    levelSetDirty_ = true;

    pipeline_.reset(rhi()->newGraphicsPipeline());

    pipeline_->setShaderStages({{QRhiShaderStage::Vertex, loadShader(":/shaders/mip.vert.qsb")},
                                {QRhiShaderStage::Fragment, loadShader(":/shaders/mip.frag.qsb")}});

    QRhiVertexInputLayout layout;
    layout.setBindings({{2 * sizeof(float)}});
    layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});

    pipeline_->setVertexInputLayout(layout);
    pipeline_->setShaderResourceBindings(bindings_.get());
    pipeline_->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
    pipeline_->create();
}

void Volume3DView::setBindings()
{
    bindings_->setBindings(
        {QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage,
                                                  uniformBuffer_.get()),
         QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage,
                                                   texture_.get(), sampler_.get()),
         QRhiShaderResourceBinding::sampledTexture(2, QRhiShaderResourceBinding::FragmentStage,
                                                   insideTexture_.get(), sampler_.get())});
    bindings_->create();
}

bool Volume3DView::uploadLevelSet(QRhiResourceUpdateBatch* updates)
{
    levelSetDirty_ = false;

    const bool present =
        levelSet_ && levelSet_->width() > 0 && levelSet_->height() > 0 && levelSet_->depth() > 0;

    // Without segmentation (or before the first one) the texture is a single voxel of 0.
    const int w = present ? levelSet_->width() : 1;
    const int h = present ? levelSet_->height() : 1;
    const int d = present ? levelSet_->depth() : 1;

    const int limit = rhi()->resourceLimit(QRhi::TextureSizeMax);

    if (w > limit || h > limit || d > limit)
        return false;

    bool created = false;

    if (!insideTexture_ || insideSize_ != std::array<int, 3>{w, h, d})
    {
        insideTexture_.reset(
            rhi()->newTexture(QRhiTexture::R8, w, h, d, 1, QRhiTexture::ThreeDimensional));

        if (!insideTexture_->create())
        {
            insideTexture_.reset();
            return false;
        }

        insideSize_ = {w, h, d};
        created = true;
    }

    // Nothing to send to a texture that is already empty.
    if (!updates || (!present && !created))
        return created;

    const std::size_t planeSize = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    std::vector<QRhiTextureUploadEntry> entries;
    entries.reserve(static_cast<std::size_t>(d));

    for (int z = 0; z < d; ++z)
    {
        QByteArray plane(static_cast<qsizetype>(planeSize), 0);

        // The surface (value 0 of the level set) lies between the interior boundary (-1) and the
        // exterior one (+1): the inside is made of the negative values.
        if (present)
        {
            const fluvel_ip::PhiValue* phi =
                levelSet_->data() + static_cast<std::size_t>(z) * planeSize;

            char* out = plane.data();

            for (std::size_t i = 0; i < planeSize; ++i)
                out[i] = static_cast<std::int8_t>(phi[i]) < 0 ? '\xFF' : '\0';
        }

        entries.emplace_back(z, 0, QRhiTextureSubresourceUploadDescription(plane));
    }

    QRhiTextureUploadDescription description;
    description.setEntries(entries.cbegin(), entries.cend());

    updates->uploadTexture(insideTexture_.get(), description);

    return created;
}

void Volume3DView::render(QRhiCommandBuffer* cb)
{
    QRhiResourceUpdateBatch* updates = rhi()->nextResourceUpdateBatch();

    if (!vertexBuffer_)
    {
        // One triangle that covers the whole screen.
        static constexpr float kTriangle[] = {-1.f, -1.f, 3.f, -1.f, -1.f, 3.f};

        vertexBuffer_.reset(
            rhi()->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(kTriangle)));
        vertexBuffer_->create();

        uniformBuffer_.reset(
            rhi()->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, sizeof(Params)));
        uniformBuffer_->create();

        updates->uploadStaticBuffer(vertexBuffer_.get(), kTriangle);
    }

    if (volumeDirty_)
    {
        if (uploadVolume(updates))
            createPipeline();
        else if (volume_ && !volume_->isEmpty())
            QMetaObject::invokeMethod(this, &Volume3DView::unavailable, Qt::QueuedConnection);
    }

    // The pipeline exists once the volume is on the graphics card: the segmentation follows it.
    if (pipeline_ && levelSetDirty_ && uploadLevelSet(updates))
        setBindings();

    const QSize size = renderTarget()->pixelSize();

    if (pipeline_)
    {
        // The axes of the screen in the display space of the volume (rows of the matrix).
        const auto m = fluvel_ip::cameraMatrix(camera_);

        const double span = highest_ - lowest_;

        Params params{};

        for (int k = 0; k < 3; ++k)
        {
            params.right[k] = static_cast<float>(m[0][k]);
            params.up[k] = -static_cast<float>(m[1][k]); // the matrix gives the bottom
            params.forward[k] = static_cast<float>(m[2][k]);
        }

        params.signs[0] = static_cast<float>(frame_.signX);
        params.signs[1] = static_cast<float>(frame_.signY);
        params.signs[2] = static_cast<float>(frame_.signZ);

        std::memcpy(params.halfExtent, halfExtent_, sizeof(halfExtent_));

        params.window[0] = static_cast<float>((window_.low - lowest_) / span);
        params.window[1] = static_cast<float>((window_.high - lowest_) / span);

        // The surface of the segmentation, in the color of the outer contour.
        const QColor shell = toQColor(contourStyle_.outerColor);

        params.shell[0] = static_cast<float>(shell.redF());
        params.shell[1] = static_cast<float>(shell.greenF());
        params.shell[2] = static_cast<float>(shell.blueF());

        params.shell[3] = contourStyle_.outerVisible && contourVisible_ && levelSet_
                              ? static_cast<float>(shellPercent_) / 100.f
                              : 0.f;

        // The threshold is a share of the window, as in the MIP view, and the values of the
        // texture go from 0 to 1 over the whole range.
        const double threshold =
            window_.low + (strengthPercent_ / 100.0) * (window_.high - window_.low);

        params.render[0] = static_cast<float>(mode_);
        params.render[1] = static_cast<float>((threshold - lowest_) / span);
        params.render[2] = static_cast<float>(strengthPercent_) / 100.f;
        params.render[3] = imageVisible_ ? 1.f : 0.f;

        // The planes of the slice views pass through the center of the voxel of the cursor. The
        // texture coordinates go along x, y and z: the plane k is perpendicular to the axis k.
        if (volume_ && planesVisible_)
        {
            const std::array<int, 3> sizes{volume_->width(), volume_->height(), volume_->depth()};

            for (std::size_t k = 0; k < 3; ++k)
                params.planeAt[k] = sizes[k] > 0 ? (static_cast<float>(planePosition_[k]) + 0.5f) /
                                                       static_cast<float>(sizes[k])
                                                 : 0.5f;

            params.planeAt[3] = 1.f;
        }

        // Sagittal (x), coronal (y), axial (z).
        const fluvel_ip::VolumeAxis axes[3] = {fluvel_ip::VolumeAxis::Sagittal,
                                               fluvel_ip::VolumeAxis::Coronal,
                                               fluvel_ip::VolumeAxis::Axial};

        for (int k = 0; k < 3; ++k)
        {
            const QColor color = planeColor(axes[k]);

            params.planeColors[k][0] = static_cast<float>(color.redF());
            params.planeColors[k][1] = static_cast<float>(color.greenF());
            params.planeColors[k][2] = static_cast<float>(color.blueF());
        }

        params.view[0] = kViewHalfHeight / zoom_;
        params.view[1] = size.height() > 0 ? static_cast<float>(size.width()) / size.height() : 1.f;
        params.view[2] = rhi()->isYUpInNDC() ? 1.f : -1.f;
        params.view[3] = static_cast<float>(samples_);

        params.contour[0] = static_cast<float>(contourLayer_);

        // "Anatomy" is the CT palette for what looks like a CT, the MRI one for the rest.
        const Palette3D palette =
            palette_ == Palette3D::Anatomy
                ? (looksLikeCt_ ? Palette3D::AnatomyCt : Palette3D::AnatomyMri)
                : palette_;

        const std::vector<PaletteStop> stops = paletteStops(palette, window_);

        params.contour[1] = static_cast<float>(stops.size());

        for (std::size_t i = 0; i < stops.size() && i < 8; ++i)
        {
            params.palette[i][0] = stops[i].red;
            params.palette[i][1] = stops[i].green;
            params.palette[i][2] = stops[i].blue;
            params.palette[i][3] = stops[i].place;
        }

        updates->updateDynamicBuffer(uniformBuffer_.get(), 0, sizeof(Params), &params);
    }

    cb->beginPass(renderTarget(), QColor::fromRgbF(0.f, 0.f, 0.f, 1.f), {1.f, 0}, updates);

    if (pipeline_)
    {
        cb->setGraphicsPipeline(pipeline_.get());
        cb->setViewport(
            {0.f, 0.f, static_cast<float>(size.width()), static_cast<float>(size.height())});
        cb->setShaderResources();

        const QRhiCommandBuffer::VertexInput input(vertexBuffer_.get(), 0);
        cb->setVertexInput(0, 1, &input);
        cb->draw(3);
    }

    cb->endPass();
}

void Volume3DView::mousePressEvent(QMouseEvent* event)
{
    lastMouse_ = event->position().toPoint();
}

void Volume3DView::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton))
        return;

    const QPoint position = event->position().toPoint();
    const QPoint delta = position - lastMouse_;
    lastMouse_ = position;

    // The same movement of the camera as in the MIP view.
    camera_.yaw = wrapped(camera_.yaw + delta.x() * kRadiansPerPixel);
    camera_.pitch = wrapped(camera_.pitch + delta.y() * kRadiansPerPixel);

    emit cameraTurned();
    update();
}

void Volume3DView::mouseDoubleClickEvent(QMouseEvent*)
{
    emit toggleFullscreenRequested();
}

void Volume3DView::wheelEvent(QWheelEvent* event)
{
    const float steps = static_cast<float>(event->angleDelta().y()) / 120.f;

    zoom_ = std::clamp(zoom_ * std::pow(1.15f, steps), kMinZoom, kMaxZoom);

    update();
}

} // namespace fluvel
