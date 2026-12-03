// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "camera_source_panel.hpp"
#include "camera_format_utils.hpp"
#include "camera_video_source.hpp"
#include "device_id_utils.hpp"
#include "icon_loader.hpp"
#include "qt_utils.hpp"
#include "video_controller.hpp"

#include <QColor>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QSettings>
#include <QSignalBlocker>

#include <cassert>
#include <cmath>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QPermission>
#include <QtCore/qpermissions.h>
#endif

namespace
{
constexpr auto kCameraDeviceKey = "camera/device";
constexpr auto kCameraFormatsKey = "camera/formats";

constexpr int kSectionSpacing{12};
} // namespace

namespace fluvel
{

CameraSourcePanel::CameraSourcePanel(QObject* parent)
    : VideoSourcePanel(parent)
{
    deviceLabel_ = new QLabel(tr("Device: "));

    deviceSelector_ = new QComboBox;
    deviceSelector_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    deviceSelector_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    deviceSelector_->setMinimumContentsLength(15);

    auto* deviceLayout = new QHBoxLayout;
    deviceLayout->setContentsMargins(0, 0, 0, 0);
    deviceLayout->addWidget(deviceLabel_);
    deviceLayout->addWidget(deviceSelector_);
    deviceWidget_ = new QWidget;
    deviceWidget_->setLayout(deviceLayout);

    const QColor greenActive = QColor::fromRgb(0x4FC98A);
    const QColor orangeError = QColor::fromRgb(0xFF9F0A);

    deviceActiveIcon_ = il::createDisk(greenActive);
    deviceIdleIcon_ = il::createEmpty();
    deviceErrorIcon_ = il::createDisk(orangeError);

    formatLabel_ = new QLabel(tr("Format: "));

    formatSelector_ = new QComboBox;
    formatSelector_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    formatSelector_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    formatSelector_->setMinimumContentsLength(15);
    formatSelector_->setToolTip(tr("Camera resolution, frame rate and pixel format."));

    auto* formatLayout = new QHBoxLayout;
    formatLayout->setContentsMargins(0, 0, 0, 0);
    formatLayout->addWidget(formatLabel_);
    formatLayout->addWidget(formatSelector_);
    formatWidget_ = new QWidget;
    formatWidget_->setLayout(formatLayout);

    auto* configLayout = new QHBoxLayout;
    configLayout->setContentsMargins(0, 0, 0, 0);
    configLayout->setSpacing(kSectionSpacing);
    configLayout->addWidget(deviceWidget_);
    configLayout->addWidget(formatWidget_);
    configLayout->addStretch();
    configWidget_ = new QWidget;
    configWidget_->setLayout(configLayout);

    formatActiveIcon_ = il::loadIcon(":/icons/status/check-symbolic.svg");
    formatAvailableIcon_ = il::createEmpty();

    // Selector of the fullscreen bar. The bar styles it, since it takes the ownership.
    fullscreenSelector_ = new QComboBox;
    fullscreenSelector_->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    auto* view = new QListView(fullscreenSelector_);
    view->setFrameShape(QFrame::NoFrame);
    view->viewport()->setAutoFillBackground(false);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    fullscreenSelector_->setView(view);
}

void CameraSourcePanel::bind(VideoController* controller)
{
    assert(controller);

    controller_ = controller;
    camera_ = controller->source<CameraVideoSource>();

    loadPreferredFormats();

    connect(deviceSelector_, &QComboBox::currentIndexChanged, this,
            &CameraSourcePanel::onWindowDeviceChanged);

    connect(formatSelector_, &QComboBox::currentIndexChanged, this,
            &CameraSourcePanel::onFormatChanged);

    connect(fullscreenSelector_, &QComboBox::currentIndexChanged, this,
            &CameraSourcePanel::onFullscreenDeviceChanged);

    // Hardware events: cameras plugged or unplugged.
    connect(camera_, &CameraVideoSource::devicesChanged, this,
            &CameraSourcePanel::updateDeviceList);
}

SourceType CameraSourcePanel::type() const
{
    return SourceType::Camera;
}

QString CameraSourcePanel::label() const
{
    return tr("Camera");
}

QIcon CameraSourcePanel::icon() const
{
    return il::loadIcon(":/icons/actions/camera-video-symbolic.svg");
}

QWidget* CameraSourcePanel::configWidget()
{
    return configWidget_;
}

VideoSourcePanel::FullscreenControls CameraSourcePanel::fullscreenControls()
{
    return {.beforeStart = fullscreenSelector_};
}

bool CameraSourcePanel::hasOpenPopup() const
{
    return fullscreenSelector_->view()->isVisible();
}

void CameraSourcePanel::updateControls(bool active)
{
    // Camera controls are only relevant for live camera sources.
    fullscreenSelector_->setVisible(active);
}

bool CameraSourcePanel::canStart() const
{
    return deviceSelector_->count() > 0 && deviceSelector_->currentIndex() >= 0;
}

SourceConfig CameraSourcePanel::config() const
{
    SourceConfig config;

    config.type = SourceType::Camera;
    config.camera.deviceId = deviceSelector_->currentData().toByteArray();
    config.camera.deviceFormat = selectedFormat();

    return config;
}

QString CameraSourcePanel::title(const StreamingInfo& info) const
{
    return info.source.camera.description;
}

QString CameraSourcePanel::startedMessage(const StreamingInfo& info) const
{
    return tr("Camera started: %1").arg(info.source.camera.description);
}

void CameraSourcePanel::refresh()
{
    assert(controller_);

    updateDeviceList(camera_->videoInputs());
}

void CameraSourcePanel::onStreamingStarted(const StreamingInfo& info)
{
    deviceStreamingStatus_[info.source.camera.deviceId] = DeviceStreamingStatus::Streaming;

    preferredFormats_[info.source.camera.deviceId] = info.source.camera.deviceFormat;
}

void CameraSourcePanel::onStreamingStopped()
{
    for (auto& state : deviceStreamingStatus_)
    {
        if (state == DeviceStreamingStatus::Streaming)
            state = DeviceStreamingStatus::Idle;
    }
}

QString CameraSourcePanel::errorTitle() const
{
    return tr("Camera error");
}

void CameraSourcePanel::onSourceFailed(const SourceInfo& info)
{
    deviceStreamingStatus_[info.camera.deviceId] = DeviceStreamingStatus::Error;
}

void CameraSourcePanel::save()
{
    saveSelectedCameraId();
    savePreferredFormats();
}

void CameraSourcePanel::updateDeviceList(const QList<QCameraDevice>& devices)
{
    assert(deviceSelector_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);

    QSignalBlocker blocker(deviceSelector_);

    QByteArray newlyAddedCamera{};
    QSet<QByteArray> currentIds;

    const QByteArray previousSelection = deviceSelector_->currentData().toByteArray();
    deviceSelector_->clear();

    for (const auto& dev : devices)
    {
        const auto deviceId = dev.id();

        currentIds.insert(deviceId);

        if (!lastKnownDeviceIds_.isEmpty() && !lastKnownDeviceIds_.contains(deviceId))
            newlyAddedCamera = deviceId;

        QIcon icon = deviceIdleIcon_;

        const auto state = deviceStreamingStatus_.value(deviceId, DeviceStreamingStatus::Idle);

        if (state == DeviceStreamingStatus::Streaming)
            icon = deviceActiveIcon_;
        else if (state == DeviceStreamingStatus::Error)
            icon = deviceErrorIcon_;

        deviceSelector_->addItem(icon, dev.description(), deviceId);
    }

    lastKnownDeviceIds_ = currentIds;

    const bool hasDevice = !devices.isEmpty();

    if (!hasDevice)
        formatSelector_->clear();

    setDeviceControlsEnabled(hasDevice);

    int currentIndex = -1;

    if (hasDevice)
        currentIndex = computeBestDeviceIndex(previousSelection, newlyAddedCamera);

    deviceSelector_->setCurrentIndex(currentIndex);

    qt_utils::copyComboBox(deviceSelector_, fullscreenSelector_);

    if (currentIndex >= 0)
        refreshFormatListFromSelection();

    // The selection may have changed (new camera plugged): refresh the Start and Apply buttons.
    emit configChanged();
}

int CameraSourcePanel::computeBestDeviceIndex(const QByteArray& previousSelection,
                                              const QByteArray& newlyPlugged)
{
    assert(deviceSelector_ && controller_);

    const auto streamingDeviceId = controller_->activeSource().camera.deviceId;

    int index = -1;

    // 1 newly plugged camera
    if (index < 0 && !newlyPlugged.isEmpty())
        index = deviceSelector_->findData(newlyPlugged);

    // 2 user's previous selection
    if (index < 0 && !previousSelection.isEmpty())
        index = deviceSelector_->findData(previousSelection);

    // 3 active camera
    if (index < 0 && !streamingDeviceId.isEmpty())
        index = deviceSelector_->findData(streamingDeviceId);

    // 4 saved camera
    if (index < 0)
        index = deviceSelector_->findData(loadSelectedCameraId());

    // 5 fallback
    if (index < 0)
        index = 0;

    return index;
}

void CameraSourcePanel::setDeviceControlsEnabled(bool enabled)
{
    assert(deviceSelector_ && formatSelector_);

    deviceSelector_->setEnabled(enabled);
    formatSelector_->setEnabled(enabled);
}

void CameraSourcePanel::onWindowDeviceChanged(int index)
{
    QSignalBlocker blocker(fullscreenSelector_);

    fullscreenSelector_->setCurrentIndex(index);

    refreshFormatListFromSelection();

    emit configChanged();
}

void CameraSourcePanel::onFullscreenDeviceChanged(int index)
{
    QSignalBlocker blocker(deviceSelector_);

    deviceSelector_->setCurrentIndex(index);

    refreshFormatListFromSelection();

    emit applyRequested();
}

void CameraSourcePanel::onFormatChanged()
{
    if (isUpdatingUi_)
        return;

    const auto fmt = selectedFormat();
    const QByteArray deviceId = deviceSelector_->currentData().toByteArray();

    if (!fmt.isNull() && !deviceId.isEmpty())
    {
        preferredFormats_[deviceId] = fmt;
        savePreferredFormats();
    }

    emit configChanged();
}

void CameraSourcePanel::refreshFormatListFromSelection()
{
    assert(deviceSelector_ && formatSelector_ && controller_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);

    int index = deviceSelector_->currentIndex();
    if (index < 0)
    {
        formatSelector_->clear();
        return;
    }

    QByteArray deviceId = deviceSelector_->itemData(index).toByteArray();

    // Retrieve the device directly from the current device list.
    const auto devices = camera_->videoInputs();

    const QCameraDevice* device = nullptr;

    for (const auto& d : devices)
    {
        if (d.id() == deviceId)
        {
            device = &d;
            break;
        }
    }

    if (!device)
    {
        formatSelector_->clear();
        return;
    }

    updateFormatList(device->videoFormats());
}

void CameraSourcePanel::updateFormatList(const QList<QCameraFormat>& formats)
{
    assert(formatSelector_ && controller_);

    ScopedUiUpdateGuard guard(isUpdatingUi_);
    QSignalBlocker blocker(formatSelector_);

    formatSelector_->clear();

    int bestFormatIndex = camera_utils::findBestFormatIndex(formats);

    int indexToSelect = -1;
    const auto activeFormat = controller_->activeSource().camera.deviceFormat;

    for (int i = 0; i < formats.size(); ++i)
    {
        const auto& fmt = formats[i];

        bool isActive = camera_utils::isSameCameraFormat(fmt, activeFormat);
        bool isRecommended = (i == bestFormatIndex);

        QString label = camera_utils::formatToString(fmt);

        if (isRecommended)
            label += "  *";

        formatSelector_->addItem(isActive ? formatActiveIcon_ : formatAvailableIcon_, label,
                                 QVariant::fromValue(fmt));

        if (isRecommended)
            formatSelector_->setItemData(i, tr("Recommended format"), Qt::ToolTipRole);
    }

    // 1. Highest priority: the preferred format for this device.
    const QByteArray deviceId = deviceSelector_->currentData().toByteArray();

    if (!deviceId.isEmpty())
    {
        auto preferred = preferredFormats_.value(deviceId);

        if (!preferred.isNull())
        {
            for (int i = 0; i < formats.size(); ++i)
            {
                if (camera_utils::isSameCameraFormat(formats[i], preferred))
                {
                    indexToSelect = i;
                    break;
                }
            }
        }
    }

    // 2. Fall back to the recommended format.
    if (indexToSelect < 0 && !formats.isEmpty())
        indexToSelect = bestFormatIndex;

    // application
    if (indexToSelect < 0 && formatSelector_->count() > 0)
        indexToSelect = 0;

    if (indexToSelect >= 0)
        formatSelector_->setCurrentIndex(indexToSelect);
}

QCameraFormat CameraSourcePanel::selectedFormat() const
{
    assert(formatSelector_);

    int index = formatSelector_->currentIndex();

    if (index < 0)
        return QCameraFormat();

    return formatSelector_->itemData(index).value<QCameraFormat>();
}

QByteArray CameraSourcePanel::loadSelectedCameraId()
{
    QSettings settings;
    return settings.value(kCameraDeviceKey).toByteArray();
}

void CameraSourcePanel::saveSelectedCameraId()
{
    QSettings settings;
    settings.setValue(kCameraDeviceKey, deviceSelector_->currentData().toByteArray());
}

void CameraSourcePanel::savePreferredFormats()
{
    QSettings settings;

    settings.beginGroup(kCameraFormatsKey);
    settings.remove(""); // reset

    for (auto it = preferredFormats_.begin(); it != preferredFormats_.end(); ++it)
    {
        if (it.value().isNull())
            continue;

        const QString key = device::encodeDeviceId(it.key());
        const QCameraFormat& fmt = it.value();

        settings.beginGroup(key);
        settings.setValue("w", fmt.resolution().width());
        settings.setValue("h", fmt.resolution().height());
        settings.setValue("fps", fmt.maxFrameRate());
        settings.setValue("pf", static_cast<int>(fmt.pixelFormat()));
        settings.endGroup();
    }

    settings.endGroup();
}

void CameraSourcePanel::loadPreferredFormats()
{
    assert(controller_);

    QSettings settings;

    settings.beginGroup(kCameraFormatsKey);

    const auto devices = settings.childGroups();

    for (const QString& dev : devices)
    {
        settings.beginGroup(dev);

        QSize res(settings.value("w").toInt(), settings.value("h").toInt());

        float fps = settings.value("fps").toFloat();

        auto pf = static_cast<QVideoFrameFormat::PixelFormat>(settings.value("pf").toInt());

        settings.endGroup();

        // A QCameraFormat cannot be reconstructed directly.
        // Store the desired format parameters and match them later against the available formats.

        const auto inputs = camera_->videoInputs();

        for (const auto& cam : inputs)
        {
            QByteArray deviceId = device::decodeDeviceId(dev);

            if (cam.id() != deviceId)
                continue;

            const auto formats = cam.videoFormats();

            for (const auto& fmt : formats)
            {
                if (fmt.resolution() == res && fmt.pixelFormat() == pf &&
                    std::abs(fmt.maxFrameRate() - fps) < 2.0f)
                {
                    preferredFormats_[deviceId] = fmt;
                    break;
                }
            }
        }
    }

    settings.endGroup();
}

#ifdef Q_OS_ANDROID
void CameraSourcePanel::ensureCameraPermission()
{
    QCameraPermission permission;

    switch (qApp->checkPermission(permission))
    {
        case Qt::PermissionStatus::Undetermined:
            qApp->requestPermission(permission, this,
                                    [](const QPermission& p)
                                    {
                                        if (p.status() != Qt::PermissionStatus::Granted)
                                            qWarning() << "Camera permission denied";
                                    });
            break;

        case Qt::PermissionStatus::Denied:
            qWarning() << "Camera permission denied";
            break;

        case Qt::PermissionStatus::Granted:
            break;
    }
}
#endif

} // namespace fluvel
