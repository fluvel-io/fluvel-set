// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "processing_worker_types.hpp"

// Complete type: the moc code of setView() needs it.
#include "frame_view_item.hpp"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace fluvel
{

class SnapshotController;
class ImageController;

/**
 * @brief The image session as QML sees it: the QML counterpart of ImageWindow.
 *
 * The session itself is the ImageController, shared with the Qt Widgets interface. It is
 * given the settings shown on screen, those of the video session.
 *
 * QML does not create it: the application owns the single instance and gives it with
 * setInstance() before it loads the interface.
 */
class ImageSessionModel : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ImageSession)
    QML_SINGLETON

    /// An image is loaded and its contour can be run.
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    /// The contour has been run since it was initialized: the first button restarts it.
    Q_PROPERTY(bool started READ started NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool suspended READ suspended NOTIFY stateChanged)
    Q_PROPERTY(QString statsText READ statsText NOTIFY statsTextChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)

public:
    explicit ImageSessionModel(QObject* parent = nullptr);

    static void setInstance(ImageSessionModel* session);
    static ImageSessionModel* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool ready() const;
    [[nodiscard]] bool started() const;
    [[nodiscard]] bool running() const;
    [[nodiscard]] bool suspended() const;
    [[nodiscard]] QString statsText() const;
    [[nodiscard]] QString errorMessage() const;

    /// The view that shows the image and its contour.
    Q_INVOKABLE void setView(fluvel::FrameViewItem* view);

    /// Filter of the file dialog.
    Q_INVOKABLE QString imageFileFilter() const;

    /// Loads an image; false when it cannot be read, errorMessage then says why.
    Q_INVOKABLE bool open(const QUrl& url);

    Q_INVOKABLE void restart();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void step();
    Q_INVOKABLE void converge();

    /// The view is left: a running contour is suspended.
    Q_INVOKABLE void leave();

    /// Saves the image shown, with its contour, in the gallery.
    Q_INVOKABLE void saveSnapshot();
    Q_INVOKABLE void clearError();

signals:
    void stateChanged();
    void statsTextChanged();
    void errorMessageChanged();
    void snapshotSaved();
    /// A new image is shown: the page plays its opening.
    void imageOpened();

private:
    void connectController();
    void showImage(const QImage& image);
    void setErrorMessage(const QString& message);

    static inline ImageSessionModel* instance_{nullptr};

    ImageController* controller_{nullptr};
    SnapshotController* snapshotController_{nullptr};
    FrameViewItem* view_{nullptr};

    /// Last image and contour of the controller, for a view which comes after them.
    QImage image_;
    QVector<PointLayer> layers_{};

    WorkerState state_{WorkerState::Uninitialized};
    QString statsText_;
    QString errorMessage_;
};

} // namespace fluvel
