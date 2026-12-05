// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "volume_palette.hpp"

#include <QComboBox>
#include <QCoreApplication>
#include <QSignalBlocker>

#include <algorithm>
#include <cmath>

namespace fluvel
{

QComboBox* createPaletteCombo(QWidget* parent)
{
    // The texts keep the context they had when the combo was in the window.
    const auto text = [](const char* source)
    {
        return QCoreApplication::translate("fluvel::VolumeWindow", source);
    };

    auto* combo = new QComboBox(parent);
    combo->addItem(text("Gray"), static_cast<int>(VolumePalette::Gray));
    combo->addItem(text("Anatomy"), static_cast<int>(VolumePalette::Anatomy));
    combo->addItem(text("Anatomy CT"), static_cast<int>(VolumePalette::AnatomyCt));
    combo->addItem(text("Anatomy MRI"), static_cast<int>(VolumePalette::AnatomyMri));
    combo->addItem(text("Fire"), static_cast<int>(VolumePalette::Fire));
    combo->addItem(text("Ice"), static_cast<int>(VolumePalette::Ice));
    combo->addItem(text("Spectrum"), static_cast<int>(VolumePalette::Spectrum));
    combo->setToolTip(
        text("Colors of the image, in the MIP and the 3D view. Anatomy looks at the values to "
             "choose between CT (the colors follow the tissues) and MRI (the colors follow the "
             "intensity window)."));

    return combo;
}

void selectPalette(QComboBox* combo, VolumePalette palette)
{
    const QSignalBlocker blocker(combo);
    combo->setCurrentIndex(std::max(0, combo->findData(static_cast<int>(palette))));
}

VolumePalette selectedPalette(const QComboBox* combo)
{
    return static_cast<VolumePalette>(combo->currentData().toInt());
}

bool looksLikeCt(const AnyVolume& volume)
{
    const auto [lowest, highest] = volume.displayRange();

    return lowest <= -300.0 && highest >= 400.0;
}

VolumePalette resolvedPalette(VolumePalette palette, const AnyVolume& volume)
{
    if (palette != VolumePalette::Anatomy)
        return palette;

    return looksLikeCt(volume) ? VolumePalette::AnatomyCt : VolumePalette::AnatomyMri;
}

std::vector<PaletteStop> paletteStops(VolumePalette palette, const fluvel_ip::VoxelWindow& window)
{
    switch (palette)
    {
        case VolumePalette::AnatomyCt:
        {
            // The tissues of a CT are at known values (Hounsfield units): air and lung, fat, soft
            // tissue, vessels with contrast, bone. The places are those of the values in the
            // contrast window, so the colors stay on their tissue when the window moves.
            struct Tissue
            {
                double value;
                float red;
                float green;
                float blue;
            };

            static constexpr Tissue kTissues[] = {
                {-1000.0, 0.00f, 0.00f, 0.10f}, {-600.0, 0.30f, 0.35f, 0.60f},
                {-100.0, 0.95f, 0.82f, 0.40f},  {30.0, 0.88f, 0.45f, 0.42f},
                {200.0, 0.80f, 0.15f, 0.15f},   {350.0, 0.93f, 0.90f, 0.80f},
                {1000.0, 1.00f, 1.00f, 1.00f}};

            const double width = window.high - window.low;

            if (!(width > 0.0))
                return {};

            std::vector<PaletteStop> stops;

            for (const Tissue& tissue : kTissues)
            {
                stops.push_back({tissue.red, tissue.green, tissue.blue,
                                 static_cast<float>((tissue.value - window.low) / width)});
            }

            return stops;
        }
        case VolumePalette::Anatomy:
        case VolumePalette::AnatomyMri:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.35f, 0.12f, 0.14f, 0.20f},
                    {0.78f, 0.43f, 0.43f, 0.45f},
                    {0.92f, 0.69f, 0.63f, 0.70f},
                    {1.00f, 0.98f, 0.94f, 1.00f}};
        case VolumePalette::Fire:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.51f, 0.00f, 0.00f, 0.30f},
                    {1.00f, 0.47f, 0.00f, 0.60f},
                    {1.00f, 0.86f, 0.16f, 0.85f},
                    {1.00f, 1.00f, 1.00f, 1.00f}};
        case VolumePalette::Ice:
            return {{0.00f, 0.00f, 0.00f, 0.00f},
                    {0.00f, 0.16f, 0.55f, 0.35f},
                    {0.00f, 0.63f, 0.86f, 0.70f},
                    {1.00f, 1.00f, 1.00f, 1.00f}};
        case VolumePalette::Spectrum:
            return {{0.08f, 0.00f, 0.24f, 0.00f},
                    {0.00f, 0.31f, 1.00f, 0.25f},
                    {0.00f, 0.86f, 0.47f, 0.50f},
                    {1.00f, 0.86f, 0.00f, 0.75f},
                    {1.00f, 0.24f, 0.24f, 1.00f}};
        case VolumePalette::Gray:
            break;
    }

    return {};
}

QVector<QRgb> paletteColorTable(const std::vector<PaletteStop>& stops)
{
    if (stops.size() < 2)
        return {};

    QVector<QRgb> table(256);

    for (int level = 0; level < 256; ++level)
    {
        const float place = static_cast<float>(level) / 255.f;

        // Same rule as the 3D view: the first color below the first place, the last one above the
        // last place, straight lines between the colors.
        PaletteStop previous = stops.front();
        float red = previous.red;
        float green = previous.green;
        float blue = previous.blue;

        if (place > previous.place)
        {
            red = stops.back().red;
            green = stops.back().green;
            blue = stops.back().blue;

            for (std::size_t i = 1; i < stops.size(); ++i)
            {
                const PaletteStop& next = stops[i];

                if (place <= next.place)
                {
                    const float t =
                        (place - previous.place) / std::max(next.place - previous.place, 1e-5f);

                    red = previous.red + (next.red - previous.red) * t;
                    green = previous.green + (next.green - previous.green) * t;
                    blue = previous.blue + (next.blue - previous.blue) * t;
                    break;
                }

                previous = next;
            }
        }

        const auto byte = [](float v)
        {
            return static_cast<int>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
        };

        table[level] = qRgb(byte(red), byte(green), byte(blue));
    }

    return table;
}

QVector<QRgb> surfaceColorTable(const std::vector<PaletteStop>& stops, double level)
{
    const QVector<QRgb> colors = paletteColorTable(stops);

    if (colors.isEmpty())
        return {};

    const QRgb base = colors[std::clamp(static_cast<int>(std::lround(level * 255.0)), 0, 255)];

    QVector<QRgb> table(256);

    for (int brightness = 0; brightness < 256; ++brightness)
        table[brightness] = qRgb(qRed(base) * brightness / 255, qGreen(base) * brightness / 255,
                                 qBlue(base) * brightness / 255);

    return table;
}

} // namespace fluvel
