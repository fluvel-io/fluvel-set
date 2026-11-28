// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "compass_overlay.hpp"

#include "volume_plane_style.hpp"

#include <QEvent>
#include <QPainter>
#include <QPen>

#include <cmath>

namespace fluvel
{

namespace
{
constexpr double kRadius = 28.0;
constexpr int kMargin = 8;
constexpr int kSide = static_cast<int>(2 * (kRadius + 16.0));
} // namespace

CompassOverlay::CompassOverlay(QWidget* target)
    : QWidget(target)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFixedSize(kSide, kSide);

    target->installEventFilter(this);
    place();
    hide();
}

void CompassOverlay::setAxes(const std::optional<std::array<QPointF, 3>>& axes)
{
    axes_ = axes;
    setVisible(axes_.has_value());
    update();
}

bool CompassOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::Resize)
        place();

    return QWidget::eventFilter(watched, event);
}

void CompassOverlay::place()
{
    move(kMargin, parentWidget()->height() - height() - kMargin);
    raise();
}

void CompassOverlay::paintEvent(QPaintEvent*)
{
    if (!axes_)
        return;

    static const char* const kNegative[3] = {"R", "S", "A"};
    static const char* const kPositive[3] = {"L", "I", "P"};

    // Each axis has the color of the plane it is perpendicular to: left-right for the sagittal
    // plane, feet-head for the axial one and back-front for the coronal one.
    static const fluvel_ip::VolumeAxis kPlanes[3] = {fluvel_ip::VolumeAxis::Sagittal,
                                                     fluvel_ip::VolumeAxis::Axial,
                                                     fluvel_ip::VolumeAxis::Coronal};

    const QPointF center(width() / 2.0, height() / 2.0);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    for (int k = 0; k < 3; ++k)
    {
        painter.setPen(QPen(planeColor(kPlanes[k]), 1.5));

        const QPointF tip((*axes_)[k].x() * kRadius, (*axes_)[k].y() * kRadius);
        const double length = std::hypot(tip.x(), tip.y());

        // An axis that points mostly toward or away from the viewer has no length to draw.
        if (length < 6.0)
            continue;

        painter.drawLine(center - tip, center + tip);

        const QPointF out = tip / length * 9.0;

        painter.drawText(QRectF(center + tip + out - QPointF(6, 6), QSizeF(12, 12)),
                         Qt::AlignCenter, QString::fromLatin1(kPositive[k]));
        painter.drawText(QRectF(center - tip - out - QPointF(6, 6), QSizeF(12, 12)),
                         Qt::AlignCenter, QString::fromLatin1(kNegative[k]));
    }
}

} // namespace fluvel
