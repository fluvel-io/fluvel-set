// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_overlay_widget.hpp"

#include <QFontMetrics>
#include <QPainter>

#include <algorithm>

namespace fluvel
{

namespace
{

// Colors of the Okabe-Ito palette, which stay distinct for most kinds of color blindness.
const QColor kFirstOnly(213, 94, 0);
const QColor kSecondOnly(0, 114, 178);
const QColor kBoth(240, 240, 240);
const QColor kBackground(32, 32, 32);

constexpr int kMargin = 6;
constexpr int kSwatch = 12;
constexpr int kLegendSpacing = 16;

} // namespace

MaskOverlayWidget::MaskOverlayWidget(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void MaskOverlayWidget::setMasks(int width, int height,
                                 const std::shared_ptr<const std::vector<std::uint8_t>>& first,
                                 const std::shared_ptr<const std::vector<std::uint8_t>>& second)
{
    if (width <= 0 || height <= 0 || (!first && !second))
    {
        clear();
        return;
    }

    QImage image(width, height, QImage::Format_RGB32);

    for (int y = 0; y < height; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        const std::size_t row = static_cast<std::size_t>(y) * width;

        for (int x = 0; x < width; ++x)
        {
            const bool inFirst = first && (*first)[row + x] != 0;
            const bool inSecond = second && (*second)[row + x] != 0;

            if (inFirst && inSecond)
                line[x] = kBoth.rgb();
            else if (inFirst)
                line[x] = kFirstOnly.rgb();
            else if (inSecond)
                line[x] = kSecondOnly.rgb();
            else
                line[x] = kBackground.rgb();
        }
    }

    image_ = std::move(image);
    update();
}

void MaskOverlayWidget::clear()
{
    image_ = QImage();
    update();
}

QSize MaskOverlayWidget::sizeHint() const
{
    return {360, 360};
}

QSize MaskOverlayWidget::minimumSizeHint() const
{
    return {220, 220};
}

void MaskOverlayWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);

    // Legend, under the picture.
    const QString labels[3] = {tr("Mask 1 only"), tr("Mask 2 only"), tr("Both masks")};
    const QColor colors[3] = {kFirstOnly, kSecondOnly, kBoth};

    const QFontMetrics metrics(font());
    const int legendHeight = std::max(kSwatch, metrics.height());

    int legendWidth = 0;
    for (const QString& label : labels)
        legendWidth += kSwatch + 4 + metrics.horizontalAdvance(label);
    legendWidth += 2 * kLegendSpacing;

    const QRect legend(std::max(kMargin, (width() - legendWidth) / 2),
                       height() - kMargin - legendHeight, legendWidth, legendHeight);

    int x = legend.left();

    for (int i = 0; i < 3; ++i)
    {
        // An outline, so that the light color stays visible on a light theme.
        const QRect swatch(x, legend.top() + (legendHeight - kSwatch) / 2, kSwatch - 1,
                           kSwatch - 1);
        painter.setPen(palette().color(QPalette::Mid));
        painter.setBrush(colors[i]);
        painter.drawRect(swatch);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(QRect(x + kSwatch + 4, legend.top(), width(), legendHeight),
                         Qt::AlignVCenter | Qt::AlignLeft, labels[i]);

        x += kSwatch + 4 + metrics.horizontalAdvance(labels[i]) + kLegendSpacing;
    }

    // The picture takes the rest, with its proportions.
    const QRect area(kMargin, kMargin, width() - 2 * kMargin,
                     height() - 3 * kMargin - legendHeight);

    painter.fillRect(area, kBackground);

    if (image_.isNull() || area.width() <= 0 || area.height() <= 0)
        return;

    const double scale = std::min(static_cast<double>(area.width()) / image_.width(),
                                  static_cast<double>(area.height()) / image_.height());

    const int w = std::max(1, static_cast<int>(image_.width() * scale));
    const int h = std::max(1, static_cast<int>(image_.height() * scale));

    const QRect target(area.left() + (area.width() - w) / 2, area.top() + (area.height() - h) / 2,
                       w, h);

    // Enlarged, the pixels stay square and sharp; reduced, they are averaged.
    painter.setRenderHint(QPainter::SmoothPixmapTransform, scale < 1.0);
    painter.drawImage(target, image_);
}

} // namespace fluvel
