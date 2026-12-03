// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "video_source_panel.hpp"

#include <QByteArray>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QSet>

class QComboBox;
class QLabel;
class QWidget;

namespace fluvel
{

class CameraVideoSource;
class VideoController;

/**
 * @brief Streaming status of a camera device, shown by the icon of the device selector.
 */
enum class DeviceStreamingStatus
{
    Idle,
    Streaming,
    Error
};

/**
 * @brief Sets a flag while it is alive, to ignore the signals of widgets updated by the code.
 */
class ScopedUiUpdateGuard
{
public:
    explicit ScopedUiUpdateGuard(bool& flag)
        : flag_(flag)
    {
        flag_ = true;
    }

    ~ScopedUiUpdateGuard()
    {
        flag_ = false;
    }

    ScopedUiUpdateGuard(const ScopedUiUpdateGuard&) = delete;
    ScopedUiUpdateGuard& operator=(const ScopedUiUpdateGuard&) = delete;

private:
    bool& flag_;
};

/**
 * @brief Camera source of the video window: device and format selection.
 *
 * Lists the camera devices of the controller, remembers the selected device and the preferred
 * format of each device, and keeps the camera selector of the fullscreen bar in sync.
 */
class CameraSourcePanel : public VideoSourcePanel
{
    Q_OBJECT

public:
    explicit CameraSourcePanel(QObject* parent = nullptr);

    /**
     * @brief Connects the panel to the controller.
     *
     * Must be called once, before the first refresh().
     */
    void bind(VideoController* controller);

    [[nodiscard]] SourceType type() const override;
    [[nodiscard]] QString label() const override;
    [[nodiscard]] QIcon icon() const override;
    [[nodiscard]] QWidget* configWidget() override;
    [[nodiscard]] FullscreenControls fullscreenControls() override;
    [[nodiscard]] bool hasOpenPopup() const override;
    [[nodiscard]] bool canStart() const override;
    [[nodiscard]] SourceConfig config() const override;
    [[nodiscard]] QString title(const StreamingInfo& info) const override;
    [[nodiscard]] QString startedMessage(const StreamingInfo& info) const override;

    void refresh() override;
    void updateControls(bool active) override;
    void onStreamingStarted(const StreamingInfo& info) override;
    void onStreamingStopped() override;
    void onSourceFailed(const SourceInfo& info) override;

    [[nodiscard]] QString errorTitle() const override;
    void save() override;

private:
    void updateDeviceList(const QList<QCameraDevice>& devices);
    int computeBestDeviceIndex(const QByteArray& previousSelection, const QByteArray& newlyPlugged);
    void setDeviceControlsEnabled(bool enabled);

    void onWindowDeviceChanged(int index);
    void onFullscreenDeviceChanged(int index);
    void onFormatChanged();

    void refreshFormatListFromSelection();
    void updateFormatList(const QList<QCameraFormat>& formats);
    QCameraFormat selectedFormat() const;

    void loadPreferredFormats();
    void savePreferredFormats();
    static QByteArray loadSelectedCameraId();
    void saveSelectedCameraId();

#ifdef Q_OS_ANDROID
    void ensureCameraPermission();
#endif

    VideoController* controller_{nullptr};
    CameraVideoSource* camera_{nullptr};
    QComboBox* fullscreenSelector_{nullptr};

    QWidget* configWidget_{nullptr};

    QLabel* deviceLabel_{nullptr};
    QComboBox* deviceSelector_{nullptr};
    QWidget* deviceWidget_{nullptr};

    QLabel* formatLabel_{nullptr};
    QComboBox* formatSelector_{nullptr};
    QWidget* formatWidget_{nullptr};

    QIcon deviceActiveIcon_;
    QIcon deviceIdleIcon_;
    QIcon deviceErrorIcon_;

    QIcon formatActiveIcon_;
    QIcon formatAvailableIcon_;

    QSet<QByteArray> lastKnownDeviceIds_;
    QHash<QByteArray, DeviceStreamingStatus> deviceStreamingStatus_;
    QHash<QByteArray, QCameraFormat> preferredFormats_;

    bool isUpdatingUi_{false};
};

} // namespace fluvel
