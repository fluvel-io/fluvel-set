// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace fluvel
{

/**
 * @brief Presenter of the about panel of the QML user interface: what QML cannot know by
 * itself, the version and the text of the license.
 *
 * QML sees it as the singleton AboutInfo of the module FluvelSet.
 */
class AboutModel : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(AboutInfo)
    QML_SINGLETON

    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString commit READ commit CONSTANT)
    Q_PROPERTY(QString licenseText READ licenseText CONSTANT)
    Q_PROPERTY(QString lgplText READ lgplText CONSTANT)

public:
    explicit AboutModel(QObject* parent = nullptr);

    [[nodiscard]] QString version() const;

    /// Commit of a development build; empty for a release.
    [[nodiscard]] QString commit() const;

    /// Text of the CeCILL license, in French for a French interface, in English otherwise.
    [[nodiscard]] QString licenseText() const;

    /// Text of the LGPL 3, with the GPL 3 it completes: the license under which the
    /// application uses Qt and FFmpeg.
    [[nodiscard]] QString lgplText() const;
};

} // namespace fluvel
