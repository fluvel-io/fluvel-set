// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QApplication>
#include <QFont>
#include <QFontInfo>
#include <QString>

/**
 * @file font_scale.hpp
 * @brief Text sizes that follow the font of the application.
 *
 * A fixed size in points ignores the text size that the user chose for the system (large text,
 * poor sight...), and differs from one platform to another (the default font is 9 points on
 * Windows, 10 on Linux and 13 on macOS). A size given as a factor of the application font keeps
 * the same proportions as the menus and the labels everywhere.
 */
namespace fluvel::font_scale
{

/**
 * @brief Point size of the font of the application (menus, labels...).
 *
 * @pre The QApplication exists.
 */
inline qreal basePointSize()
{
    return QFontInfo(QApplication::font()).pointSizeF();
}

/**
 * @brief Point size that is @p factor times the one of the font of the application.
 */
inline qreal pointSize(qreal factor)
{
    return basePointSize() * factor;
}

/**
 * @brief Gives @p font a size of @p factor times the one of the font of the application.
 */
inline void apply(QFont& font, qreal factor)
{
    font.setPointSizeF(pointSize(factor));
}

/**
 * @brief The same size as a length in points for rich text and style sheets, e.g. "12.5pt".
 */
inline QString css(qreal factor)
{
    return QString::number(pointSize(factor), 'f', 1) + QStringLiteral("pt");
}

} // namespace fluvel::font_scale
