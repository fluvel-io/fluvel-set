// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QColor>
#include <QMargins>

namespace fluvel
{

// ============================================================================
// Default timeline slider metrics
// ============================================================================

constexpr int kSliderHeight{62};

constexpr int kSliderSideMargin{16};
constexpr int kSliderTopMargin{0};
constexpr int kSliderBottomMargin{0};

constexpr int kSliderGrooveHeight{8};
constexpr int kSliderGrooveHoverHeight{11};

constexpr int kSliderHandleRadius{11};
constexpr int kSliderHandleHoverRadius{13};

constexpr double kSliderHoverFontScale{1.0};
constexpr int kSliderHoverBubbleRadius{6};
constexpr int kSliderHoverBubbleOffset{16};

inline const QMargins kSliderHoverBubbleMargins{6, 2, 6, 2};

// ============================================================================
// Volume slider metrics
// ============================================================================

constexpr int kVolumeSliderHeight{58};

constexpr int kVolumeSliderTopMargin{0};
constexpr int kVolumeSliderBottomMargin{0};

constexpr int kVolumeSliderGrooveHeight{4};
constexpr int kVolumeSliderGrooveHoverHeight{6};

constexpr int kVolumeSliderHandleRadius{7};
constexpr int kVolumeSliderHandleHoverRadius{9};

constexpr double kVolumeSliderHoverFontScale{0.8};
constexpr int kVolumeSliderHoverBubbleRadius{6};
constexpr int kVolumeSliderHoverBubbleOffset{14};

inline const QMargins kVolumeSliderHoverBubbleMargins{6, 2, 6, 2};

/**
 * @brief Visual parameters of a StyledSlider.
 *
 * SliderStyle stores all geometry and rendering parameters used by
 * StyledSlider. It allows different slider variants to share the same
 * painting code while customizing only their appearance.
 *
 * The default constructor creates the standard timeline style.
 */
struct SliderStyle
{
    /**
     * @brief Constructs the default timeline slider style.
     */
    SliderStyle() = default;

    /**
     * @brief Creates the default timeline slider style.
     *
     * @return Timeline slider style.
     */
    static SliderStyle timeline()
    {
        return {};
    }

    /**
     * @brief Creates the compact style used by AudioVolumeSlider.
     *
     * @return Volume slider style.
     */
    static SliderStyle volume()
    {
        SliderStyle style;

        style.sliderHeight = kVolumeSliderHeight;

        style.topMargin = kVolumeSliderTopMargin;
        style.bottomMargin = kVolumeSliderBottomMargin;

        style.grooveHeight = kVolumeSliderGrooveHeight;
        style.grooveHoverHeight = kVolumeSliderGrooveHoverHeight;

        style.handleRadius = kVolumeSliderHandleRadius;
        style.handleHoverRadius = kVolumeSliderHandleHoverRadius;

        style.hoverFontScale = kVolumeSliderHoverFontScale;
        style.hoverBubbleMargins = kVolumeSliderHoverBubbleMargins;
        style.hoverBubbleRadius = kVolumeSliderHoverBubbleRadius;
        style.hoverBubbleOffset = kVolumeSliderHoverBubbleOffset;

        return style;
    }

    int sliderHeight{kSliderHeight};

    int topMargin{kSliderTopMargin};
    int bottomMargin{kSliderBottomMargin};
    int sideMargin{kSliderSideMargin};

    int grooveHeight{kSliderGrooveHeight};
    int grooveHoverHeight{kSliderGrooveHoverHeight};

    int handleRadius{kSliderHandleRadius};
    int handleHoverRadius{kSliderHandleHoverRadius};

    /// Size of the text of the bubble, as a factor of the font of the application.
    double hoverFontScale{kSliderHoverFontScale};

    QMargins hoverBubbleMargins{kSliderHoverBubbleMargins};

    int hoverBubbleRadius{kSliderHoverBubbleRadius};
    int hoverBubbleOffset{kSliderHoverBubbleOffset};
};

} // namespace fluvel