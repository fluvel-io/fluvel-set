// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "video_types.hpp"
#endif

// Complete type: the moc code of setView() needs it.
#include "frame_view_item.hpp"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace fluvel
{

class VideoController;

/**
 * @brief Presenter of the video session for the QML user interface.
 *
 * It exposes to QML, as properties and invokable methods, what the widget video window
 * does with VideoController: choose and start a source, follow its state, and edit the
 * main settings of the algorithm. The controller is not changed: it does not know QML.
 *
 * The settings are written to ApplicationSettings at once, which applies them to the
 * controller, as the widget settings dialog does.
 *
 * QML sees it as the singleton VideoSession of the module FluvelSet: the application
 * creates it (it needs the answer of the camera permission), then gives it with
 * setInstance() before it loads the interface.
 */
class VideoSessionModel : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoSession)
    QML_SINGLETON

    Q_PROPERTY(bool cameraAvailable READ cameraAvailable CONSTANT)
    Q_PROPERTY(bool mediaAvailable READ mediaAvailable CONSTANT)

    Q_PROPERTY(fluvel::VideoSessionModel::Source source READ source WRITE setSource NOTIFY
                   sourceChanged)
    Q_PROPERTY(QStringList cameraNames READ cameraNames NOTIFY camerasChanged)
    Q_PROPERTY(int cameraIndex READ cameraIndex WRITE setCameraIndex NOTIFY cameraIndexChanged)
    Q_PROPERTY(QString cameraName READ cameraName NOTIFY cameraIndexChanged)
    Q_PROPERTY(QUrl mediaUrl READ mediaUrl WRITE setMediaUrl NOTIFY mediaUrlChanged)

    Q_PROPERTY(fluvel::VideoSessionModel::State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY canStartChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString statsText READ statsText NOTIFY statsTextChanged)

    Q_PROPERTY(int na READ na WRITE setNa NOTIFY settingsChanged)
    Q_PROPERTY(int ns READ ns WRITE setNs NOTIFY settingsChanged)
    Q_PROPERTY(bool smoothing READ smoothing WRITE setSmoothing NOTIFY settingsChanged)
    Q_PROPERTY(int diskRadius READ diskRadius WRITE setDiskRadius NOTIFY settingsChanged)
    Q_PROPERTY(int colorSpace READ colorSpace WRITE setColorSpace NOTIFY settingsChanged)

public:
    /// Kind of source, as the source selector of the page shows it.
    enum class Source
    {
        Camera,
        Media
    };
    Q_ENUM(Source)

    /// State of the stream.
    enum class State
    {
        Stopped,
        Starting,
        Streaming
    };
    Q_ENUM(State)

    /**
     * @param cameraAllowed false when the user refused the access to the camera
     *        (Android, iOS): the camera is then not offered.
     */
    explicit VideoSessionModel(bool cameraAllowed, QObject* parent = nullptr);
    ~VideoSessionModel() override;

    /// The session that QML gets as the VideoSession singleton.
    static void setInstance(VideoSessionModel* session);

    /// Called by the QML engine the first time VideoSession is used.
    static VideoSessionModel* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool cameraAvailable() const;
    [[nodiscard]] bool mediaAvailable() const;

    [[nodiscard]] Source source() const;
    void setSource(Source source);

    [[nodiscard]] QStringList cameraNames() const;
    [[nodiscard]] int cameraIndex() const;
    void setCameraIndex(int index);
    [[nodiscard]] QString cameraName() const;

    [[nodiscard]] QUrl mediaUrl() const;
    void setMediaUrl(const QUrl& url);

    [[nodiscard]] State state() const;
    [[nodiscard]] bool paused() const;
    [[nodiscard]] bool canStart() const;
    [[nodiscard]] QString errorMessage() const;
    [[nodiscard]] QString statsText() const;

    [[nodiscard]] int na() const;
    void setNa(int na);
    [[nodiscard]] int ns() const;
    void setNs(int ns);
    [[nodiscard]] bool smoothing() const;
    void setSmoothing(bool enabled);
    [[nodiscard]] int diskRadius() const;
    void setDiskRadius(int radius);

    /// Index in colorSpaceNames(): RGB, YUV, Lab, Luv.
    [[nodiscard]] int colorSpace() const;
    void setColorSpace(int index);

    /// Names of the color spaces, in the order of colorSpace.
    Q_INVOKABLE QStringList colorSpaceNames() const;

    /// Name filter of the file dialog that opens a video.
    Q_INVOKABLE QString videoFileFilter() const;

    /// Connect the view that shows the frames (called once by the page).
    Q_INVOKABLE void setView(fluvel::FrameViewItem* view);

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    /// Use the next camera; a running stream goes on with it.
    Q_INVOKABLE void nextCamera();

    /// Use the camera again after a video file or a stream, and start it.
    Q_INVOKABLE void useCamera();

    /// Play a video file chosen in the file dialog.
    Q_INVOKABLE void openMedia(const QUrl& url);

    /**
     * @brief Play a network stream (HTTP, HLS, RTSP) typed by the user.
     * @return false when the text is not a valid URL; nothing is changed then.
     */
    Q_INVOKABLE bool openStream(const QString& text);

    /**
     * @brief Start the camera at the launch of the application, on Android and iOS only.
     *
     * A phone is expected to show the camera at once; a desktop does not switch a webcam
     * on unasked. Called once the interface is shown.
     */
    void startAutomatically();

    /// Pause or resume a video file; does nothing for a camera.
    Q_INVOKABLE void togglePause();

    Q_INVOKABLE void clearError();

signals:
    void sourceChanged();
    void camerasChanged();
    void cameraIndexChanged();
    void mediaUrlChanged();
    void stateChanged();
    void pausedChanged();
    void canStartChanged();
    void errorMessageChanged();
    void statsTextChanged();
    void settingsChanged();

private:
    void connectController();
    void refreshCameras();
    void setState(State state);
    void setErrorMessage(const QString& message);
    void setPaused(bool paused);
    [[nodiscard]] SourceConfig sourceConfig() const;

    /// Write a change of the compute settings to ApplicationSettings.
    template <typename Edit>
    void editCompute(Edit edit);

    static inline VideoSessionModel* instance_{nullptr};

    VideoController* controller_{nullptr};
    FrameViewItem* view_{nullptr};

    bool cameraAllowed_{false};
    Source source_{Source::Camera};
    QList<QByteArray> cameraIds_;
    QStringList cameraNames_;
    int cameraIndex_{-1};
    QUrl mediaUrl_;

    State state_{State::Stopped};

    // A running stream restarts on another source: the view keeps the last frame until the
    // first frame of the new one.
    bool restarting_{false};
    bool paused_{false};
    QString errorMessage_;
    QString statsText_;
};

} // namespace fluvel
