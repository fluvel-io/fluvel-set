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

class SnapshotController;
class VideoController;

/**
 * @brief Presenter of the video session for the QML user interface.
 *
 * It exposes to QML, as properties and invokable methods, what the widget video window
 * does with VideoController: choose and start a source, and follow its state. The
 * controller is not changed: it does not know QML.
 *
 * The settings have their own presenters (VideoSettingsModel, VideoDisplayModel): they write
 * to ApplicationSettings, which this class connects to the controller.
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

    Q_PROPERTY(
        fluvel::VideoSessionModel::Source source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QStringList cameraNames READ cameraNames NOTIFY camerasChanged)
    Q_PROPERTY(QStringList streamHistory READ streamHistory NOTIFY streamHistoryChanged)
    Q_PROPERTY(int cameraIndex READ cameraIndex WRITE setCameraIndex NOTIFY cameraIndexChanged)
    Q_PROPERTY(QString cameraName READ cameraName NOTIFY cameraIndexChanged)
    Q_PROPERTY(QUrl mediaUrl READ mediaUrl WRITE setMediaUrl NOTIFY mediaUrlChanged)
    // The file name, or the address of a stream without its password.
    Q_PROPERTY(QString mediaName READ mediaName NOTIFY mediaUrlChanged)

    Q_PROPERTY(fluvel::VideoSessionModel::State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool seekable READ seekable NOTIFY mediaTimelineChanged)
    Q_PROPERTY(qint64 duration READ duration NOTIFY mediaTimelineChanged)
    Q_PROPERTY(qint64 position READ position NOTIFY positionChanged)
    Q_PROPERTY(qint64 resumeOffer READ resumeOffer NOTIFY resumeOfferChanged)
    Q_PROPERTY(bool canStart READ canStart NOTIFY canStartChanged)
    Q_PROPERTY(bool automaticStart READ automaticStart NOTIFY stateChanged)
    Q_PROPERTY(bool frontCamera READ frontCamera NOTIFY frontCameraChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QString statsText READ statsText NOTIFY statsTextChanged)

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
     * @param parent Owner of the model.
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

    /// The addresses of the network streams already played, the last one first.
    [[nodiscard]] QStringList streamHistory() const;
    Q_INVOKABLE void clearStreamHistory();
    [[nodiscard]] int cameraIndex() const;
    void setCameraIndex(int index);
    [[nodiscard]] QString cameraName() const;

    [[nodiscard]] QUrl mediaUrl() const;
    [[nodiscard]] QString mediaName() const;
    void setMediaUrl(const QUrl& url);

    [[nodiscard]] State state() const;
    [[nodiscard]] bool paused() const;
    /// True when the current media has a timeline: false for a camera or a live stream.
    [[nodiscard]] bool seekable() const;
    /// Duration of the current media, in milliseconds.
    [[nodiscard]] qint64 duration() const;
    /// Playback position in the current media, in milliseconds.
    [[nodiscard]] qint64 position() const;
    /// Position, in milliseconds, at which the current media may be resumed; -1 when no
    /// resume is offered.
    [[nodiscard]] qint64 resumeOffer() const;
    [[nodiscard]] bool canStart() const;
    /// True when the current start was not asked by the user (see returnToCamera()).
    [[nodiscard]] bool automaticStart() const noexcept
    {
        return automaticStart_;
    }

    /// True when the stream shown comes from a camera that faces the user (a phone's front camera).
    [[nodiscard]] bool frontCamera() const noexcept
    {
        return frontCamera_;
    }
    [[nodiscard]] QString errorMessage() const;
    [[nodiscard]] QString statsText() const;

    /// Name filter of the file dialog that opens a video.
    Q_INVOKABLE QString videoFileFilter() const;

    /// Connect the view that shows the frames (called once by the page).
    Q_INVOKABLE void setView(fluvel::FrameViewItem* view);

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

    /// True when the source was stopped by the application going to the background, and starts
    /// again once it is active: it is not stopped for the user.
    Q_INVOKABLE bool isRestartPending() const noexcept
    {
        return restartOnActive_;
    }

    /// Use the next camera; a running stream goes on with it.
    Q_INVOKABLE void nextCamera();

    /// Use the camera again after a video file or a stream, and start it.
    Q_INVOKABLE void useCamera();

    /// Use the camera again when the user comes back to the main view, as after an image: the
    /// start is not asked by the user, so the view does not play the opening of a source.
    Q_INVOKABLE void returnToCamera();

    /// Start the source again on a return to the main view, like returnToCamera().
    Q_INVOKABLE void resume();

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

    /// Go to a position of a seekable media, in milliseconds.
    Q_INVOKABLE void seek(qint64 positionMs);

    /// Answers to the resume offer: go to the offered position, or play from the start.
    Q_INVOKABLE void acceptResume();
    Q_INVOKABLE void declineResume();

    /// Time as the labels of the timeline show it.
    Q_INVOKABLE QString formatTime(qint64 ms) const;

    Q_INVOKABLE void clearError();

    /// Saves the image shown, with its contours, in the gallery.
    Q_INVOKABLE void saveSnapshot();

signals:
    void snapshotSaved();
    /// The stream stopped while it was running: the work on it is interrupted.
    void streamLost(const QString& message);
    void sourceChanged();
    void camerasChanged();
    void streamHistoryChanged();
    void cameraIndexChanged();
    void mediaUrlChanged();
    void stateChanged();
    void frontCameraChanged();
    void pausedChanged();
    void mediaTimelineChanged();
    void positionChanged();
    void resumeOfferChanged();
    void canStartChanged();
    void errorMessageChanged();
    /// The video file or the stream asked for could not be opened.
    void mediaOpenFailed();
    void statsTextChanged();

private:
    void connectController();
    /// Size, format and frame rate of the stream, then the downscaling: "640x480 NV21 @30 (/2)".
    [[nodiscard]] QString streamText() const;
    /// A phone takes the camera from an application in the background, and no frame comes:
    /// the live sources are stopped and started again, a video is paused.
    void onApplicationStateChanged(Qt::ApplicationState state);
    void refreshCameras();
    void setState(State state);
    void startSource(bool automatic);
    void updateFrontCamera();
    void addToStreamHistory(const QUrl& url);
    void saveStreamHistory() const;
    void setErrorMessage(const QString& message);
    void setPaused(bool paused);
    void setTimeline(bool seekable, qint64 durationMs);
    void setPosition(qint64 positionMs);
    void setResumeOffer(qint64 positionMs);
    [[nodiscard]] SourceConfig sourceConfig() const;

    static inline VideoSessionModel* instance_{nullptr};

    VideoController* controller_{nullptr};
    FrameViewItem* view_{nullptr};
    SnapshotController* snapshotController_{nullptr};

    bool cameraAllowed_{false};
    Source source_{Source::Camera};
    QList<QByteArray> cameraIds_;
    QStringList cameraNames_;
    QList<bool> cameraFront_; ///< For each camera, whether it faces the user.
    int cameraIndex_{-1};
    bool frontCamera_{false};
    QUrl mediaUrl_;
    QUrl typedStream_;       ///< Typed by the user, added to the history once it plays.
    QStringList streamHistory_;

    State state_{State::Stopped};

    // True while the running stream is stopped to be replaced: the new source is started
    // as soon as it is, and the view keeps the last frame until the first one of the new.
    bool restarting_{false};
    bool automaticStart_{false};
    // True when the application left the foreground with a stream to start again.
    bool restartOnActive_{false};
    bool paused_{false};
    bool seekable_{false};
    qint64 durationMs_{0};
    qint64 positionMs_{0};
    qint64 resumeOfferMs_{-1};
    QString errorMessage_;
    QString statsText_;
    // Running stream and downscaling, described on the first line of the statistics.
    StreamingInfo streamingInfo_;
    DownscaleParams downscale_{};
    // Frame rate of a media which does not give it with its frames.
    double mediaFrameRate_{0.0};
};

} // namespace fluvel
