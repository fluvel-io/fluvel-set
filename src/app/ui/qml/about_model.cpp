// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "about_model.hpp"

#include "application_settings.hpp"

#include <QFile>
#include <QLocale>

namespace fluvel
{

AboutModel::AboutModel(QObject* parent)
    : QObject(parent)
{
}

QString AboutModel::version() const
{
    QString version = FLUVEL_VERSION;

#ifdef FLUVEL_BUILD_VERSION
    if (QString(FLUVEL_BUILD_VERSION).startsWith("dev-"))
        version += "-dev";
#endif

    return version;
}

QString AboutModel::commit() const
{
#ifdef FLUVEL_BUILD_VERSION
    if (QString(FLUVEL_BUILD_VERSION).startsWith("dev-"))
        return FLUVEL_GIT_COMMIT;
#endif

    return {};
}

QString AboutModel::licenseText() const
{
    const Language language = ApplicationSettings::instance().appLanguage();

    const bool french =
        language == Language::French ||
        (language == Language::System && QLocale::system().language() == QLocale::French);

    QFile file(french ? QStringLiteral(":/licenses/Licence_CeCILL_V2.1-fr.txt")
                      : QStringLiteral(":/licenses/Licence_CeCILL_V2.1-en.txt"));

    if (!file.open(QIODevice::ReadOnly))
        return {};

    return QString::fromUtf8(file.readAll());
}

QString AboutModel::lgplText() const
{
    QFile file(QStringLiteral(":/licenses/LGPL-3.0.txt"));

    if (!file.open(QIODevice::ReadOnly))
        return {};

    return QString::fromUtf8(file.readAll());
}

} // namespace fluvel
