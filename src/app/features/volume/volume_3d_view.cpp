// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_3d_view.hpp"

#include <rhi/qrhi.h>
#include <rhi/qshader.h>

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

/// Layout of the uniform block of mip.frag (std140): 7 vec4.
struct Params
{
    float right[4];
    float up[4];
    float forward[4];
    float halfExtent[4];
    float signs[4];
    float window[4];
    float view[4];
};

static_assert(sizeof(Params) == 112);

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
    setToolTip(tr("Maximum intensity projection. Drag to turn, wheel to zoom, double click to "
                  "reset."));
}

Volume3DView::~Volume3DView() = default;

void Volume3DView::setVolume(std::shared_ptr<const AnyVolume> volume)
{
    volume_ = std::move(volume);
    volumeDirty_ = true;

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

void Volume3DView::releaseResources()
{
    pipeline_.reset();
    bindings_.reset();
    sampler_.reset();
    texture_.reset();
    uniformBuffer_.reset();
    vertexBuffer_.reset();

    vertexUploaded_ = false;

    // The texture is lost: it is made again from the volume.
    volumeDirty_ = true;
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

    bindings_.reset(rhi()->newShaderResourceBindings());
    bindings_->setBindings(
        {QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage,
                                                  uniformBuffer_.get()),
         QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage,
                                                   texture_.get(), sampler_.get())});
    bindings_->create();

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

    if (volumeDirty_ && uploadVolume(updates))
        createPipeline();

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

        params.view[0] = kViewHalfHeight / zoom_;
        params.view[1] = size.height() > 0 ? static_cast<float>(size.width()) / size.height() : 1.f;
        params.view[2] = rhi()->isYUpInNDC() ? 1.f : -1.f;
        params.view[3] = static_cast<float>(samples_);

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

    update();
}

void Volume3DView::mouseDoubleClickEvent(QMouseEvent*)
{
    resetCamera();
}

void Volume3DView::wheelEvent(QWheelEvent* event)
{
    const float steps = static_cast<float>(event->angleDelta().y()) / 120.f;

    zoom_ = std::clamp(zoom_ * std::pow(1.15f, steps), kMinZoom, kMaxZoom);

    update();
}

} // namespace fluvel
