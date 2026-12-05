// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "any_volume.hpp"
#include "volume_display.hpp"

#include <QRgb>
#include <QVector>

#include <cstddef>
#include <vector>

class QComboBox;
class QWidget;

namespace fluvel
{

/// Colors that the brightness of the image goes through, from black (the bottom of the contrast
/// window) to white (its top). The palettes are relative to the window: they do not depend on the
/// scale of the values (a CT in Hounsfield units, an MRI). The MIP view and the 3D view use the
/// same ones.
enum class VolumePalette : int
{
    Gray = 0, ///< No color.
    Anatomy =
        1,    ///< The tissues in the colors of an anatomy book: CT or MRI, found from the values.
    Fire = 2, ///< Black, red, orange, yellow, white.
    Ice = 3,  ///< Black, blue, cyan, white.
    Spectrum = 4,   ///< Violet, blue, green, yellow, red.
    AnatomyCt = 5,  ///< Anatomy for a CT in Hounsfield units: the colors follow the tissues (air,
                    ///< fat, soft tissue, vessels, bone) whatever the contrast window.
    AnatomyMri = 6, ///< Anatomy for an MRI: dark red, rose, pink, ivory over the contrast window.
};

/**
 * @brief Combo box listing the palettes, each with its VolumePalette as data.
 *
 * The MIP view and the 3D view each have one, next to their rendering mode: the colors only
 * concern them (the slices stay gray).
 */
[[nodiscard]]
QComboBox* createPaletteCombo(QWidget* parent);

/// Makes @p combo show @p palette, without any signal.
void selectPalette(QComboBox* combo, VolumePalette palette);

/// The palette shown by @p combo.
[[nodiscard]]
VolumePalette selectedPalette(const QComboBox* combo);

/// A color of a palette and its place from 0 (black) to 1 (white).
struct PaletteStop
{
    float red;
    float green;
    float blue;
    float place;
};

/// Number of colors that a palette can have.
constexpr std::size_t kMaxPaletteStops = 8;

/**
 * @brief Tells whether the values of a volume look like a CT in Hounsfield units.
 *
 * A CT has air near -1000 and bone above 300, an MRI has no such range.
 */
[[nodiscard]]
bool looksLikeCt(const AnyVolume& volume);

/// Replaces Anatomy by the CT or the MRI palette that fits the volume; the others are unchanged.
[[nodiscard]]
VolumePalette resolvedPalette(VolumePalette palette, const AnyVolume& volume);

/**
 * @brief The colors of a palette over a contrast window (at most kMaxPaletteStops).
 *
 * A gray palette has none. Anatomy must have been resolved (see resolvedPalette()).
 */
[[nodiscard]]
std::vector<PaletteStop> paletteStops(VolumePalette palette, const fluvel_ip::VoxelWindow& window);

/**
 * @brief The 256 colors that the gray levels of an image take in a palette.
 *
 * The colors are joined by straight lines, as in the 3D view. An empty table is returned for a
 * gray palette (the image is shown as it is).
 */
[[nodiscard]]
QVector<QRgb> paletteColorTable(const std::vector<PaletteStop>& stops);

/**
 * @brief The 256 colors that the brightnesses of a lit surface take.
 *
 * A surface is made of brightnesses (light and distance), not of values, so the palette gives it
 * a single color: the one of the threshold that the surface reached, as the 3D view does. The
 * table goes from black to that color. An empty table is returned for a gray palette.
 *
 * @param stops Colors of the palette over the contrast window.
 * @param level The threshold, as a share of the contrast window, from 0 to 1.
 */
[[nodiscard]]
QVector<QRgb> surfaceColorTable(const std::vector<PaletteStop>& stops, double level);

} // namespace fluvel
