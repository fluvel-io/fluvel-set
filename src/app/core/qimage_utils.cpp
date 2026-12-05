// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "qimage_utils.hpp"

#include <QCryptographicHash>
#include <QPainter>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace fluvel::qimage_utils
{

QImage darkenImage(const QImage& image)
{
    QImage dark = image.convertToFormat(QImage::Format_ARGB32);

    QPainter p(&dark);
    p.setCompositionMode(QPainter::CompositionMode_Multiply);

    // dark gray rather than pure black
    p.fillRect(dark.rect(), QColor(100, 100, 100));
    p.end();

    return dark;
}

QByteArray imageHash(const QImage& image)
{
    QImage normalized = image.convertToFormat(QImage::Format_RGBA8888);

    QCryptographicHash hash(QCryptographicHash::Sha256);

    hash.addData(QByteArrayView(reinterpret_cast<const char*>(normalized.constBits()),
                                normalized.sizeInBytes()));

    return hash.result();
}

QImage maskFromPhi(const fluvel_ip::DiscreteLevelSet& phi)
{
    const int width = phi.width();
    const int height = phi.height();

    const std::vector<std::uint8_t> pixels = fluvel_ip::maskFromPhi(phi);

    QImage mask(width, height, QImage::Format_Grayscale8);

    for (int y = 0; y < height; ++y)
    {
        std::copy_n(pixels.data() + static_cast<std::size_t>(y) * width, width, mask.scanLine(y));
    }

    return mask;
}

std::string hexHash(const QImage& image)
{
    return imageHash(image).toHex().toStdString();
}

} // namespace qimage_utils
