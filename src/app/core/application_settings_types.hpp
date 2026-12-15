// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

/**
 * @file application_settings_types.hpp
 * @brief Application-level configuration types for Fluvel.
 *
 * This module defines configuration structures used by the application layer
 * (fluvel), including display settings, processing parameters, and session
 * configurations for both image and video workflows.
 *
 * These types act as a bridge between UI controls and the core processing layer.
 */

#pragma once

#include "active_contour_types.hpp"
#include "color.hpp"
#include "color_palette.hpp"
#include "contour_types.hpp"
#include "processing_params.hpp"
#include "speed_model_types.hpp"
#include "video_export_settings.hpp"
#include "volume_filters.hpp"
#include "volume_noise.hpp"

#include <QByteArray>
#include <QImage>
#include <QString>
#include <array>
#include <string_view>

namespace fluvel
{

/**
 * @brief Application language selection.
 */
enum class Language
{
    System,             ///< Use system locale
    English,            ///< English language
    French,             ///< French language
    Spanish,            ///< Spanish language
    German,             ///< German language
    ChineseSimplified,  ///< Simplified Chinese language
    PortugueseBrazil,   ///< Brazilian Portuguese language
    PortuguesePortugal, ///< European Portuguese language
    Italian,            ///< Italian language
    Russian,            ///< Russian language
    Japanese,           ///< Japanese language
    Korean,             ///< Korean language
    Polish,             ///< Polish language
    Dutch,              ///< Dutch language
    Turkish,            ///< Turkish language
    Indonesian,         ///< Indonesian language
    Vietnamese          ///< Vietnamese language
};

/**
 * @brief What to do when a media that was left unfinished is opened again.
 */
enum class MediaResumeMode
{
    Ask,    ///< Offer to resume from the last position.
    Always, ///< Resume from the last position without asking.
    Never   ///< Start from the beginning and do not remember positions.
};

/**
 * @brief Persistent snapshot preferences.
 */
struct SnapshotPreferences
{
    QString directory;
    QString baseName{"image"};
    QByteArray preferredFormat{"png"};
    bool appendTimestamp{true};

    /// Also save the segmentation mask (8-bit PNG, "_mask" suffix) with each snapshot.
    bool saveMask{false};
};

/**
 * @brief Persistent video recording preferences.
 */
struct VideoRecordingPreferences
{
    static constexpr int kDefaultRetentionTimeMinutes{30};
    static constexpr int kDefaultSegmentCount{10};

    QString directory;
    QString baseName{"video"};

    VideoCodec preferredCodec{VideoCodec::FFV1};

    bool appendTimestamp{true};

    RecordingMode recordingMode{RecordingMode::SingleFile};

    bool convertToStandardMp4{false};

    int retentionTimeMinutes{kDefaultRetentionTimeMinutes};

    int segmentCount{kDefaultSegmentCount};
};

/**
 * @brief Convert language enum to string identifier.
 *
 * @param lang Language value.
 * @return Corresponding string ("system", "en", "fr", "es", "de", "zh_CN", "pt_BR", "pt_PT",
 *         "it", "ru", "ja", "ko", "pl", "nl", "tr", "id", "vi").
 */
inline constexpr const char* to_string(Language lang)
{
    switch (lang)
    {
        case Language::System:
            return "system";
        case Language::English:
            return "en";
        case Language::French:
            return "fr";
        case Language::Spanish:
            return "es";
        case Language::German:
            return "de";
        case Language::ChineseSimplified:
            return "zh_CN";
        case Language::PortugueseBrazil:
            return "pt_BR";
        case Language::PortuguesePortugal:
            return "pt_PT";
        case Language::Italian:
            return "it";
        case Language::Russian:
            return "ru";
        case Language::Japanese:
            return "ja";
        case Language::Korean:
            return "ko";
        case Language::Polish:
            return "pl";
        case Language::Dutch:
            return "nl";
        case Language::Turkish:
            return "tr";
        case Language::Indonesian:
            return "id";
        case Language::Vietnamese:
            return "vi";
    }
    return "system";
}

/**
 * @brief Convert string identifier to Language enum.
 *
 * @param s Input string.
 * @return Corresponding Language value (defaults to System).
 */
inline Language languageFromString(std::string_view s)
{
    if (s == "en")
        return Language::English;
    if (s == "fr")
        return Language::French;
    if (s == "es")
        return Language::Spanish;
    if (s == "de")
        return Language::German;
    if (s == "zh_CN")
        return Language::ChineseSimplified;
    if (s == "pt_BR")
        return Language::PortugueseBrazil;
    if (s == "pt_PT")
        return Language::PortuguesePortugal;
    if (s == "it")
        return Language::Italian;
    if (s == "ru")
        return Language::Russian;
    if (s == "ja")
        return Language::Japanese;
    if (s == "ko")
        return Language::Korean;
    if (s == "pl")
        return Language::Polish;
    if (s == "nl")
        return Language::Dutch;
    if (s == "tr")
        return Language::Turkish;
    if (s == "id")
        return Language::Indonesian;
    if (s == "vi")
        return Language::Vietnamese;
    return Language::System;
}

/**
 * @brief Session type.
 *
 * Defines the current processing context.
 */
enum class Session
{
    Image, ///< Static image processing
    Video, ///< Dynamic video processing
    Volume ///< 3D volume processing
};

/**
 * @brief Image drawn under the contours.
 *
 * Selects which image representation is shown in the UI and used for
 * exports (snapshots, recordings).
 */
enum class BackgroundImage
{
    Source,      ///< Original input image
    Preprocessed ///< Processed image after pipeline
};

/**
 * @brief Convert background image to string.
 */
inline constexpr const char* to_string(BackgroundImage mode)
{
    switch (mode)
    {
        case BackgroundImage::Source:
            return "source";
        case BackgroundImage::Preprocessed:
            return "preprocessed";
    }
    return "source";
}

/**
 * @brief Convert string to background image.
 */
inline BackgroundImage backgroundImageFromString(std::string_view s)
{
    if (s == "source")
        return BackgroundImage::Source;
    if (s == "preprocessed")
        return BackgroundImage::Preprocessed;
    return BackgroundImage::Source;
}

/**
 * @brief Style of the contour layers (content, also visible in exports).
 */
struct ContourStyleConfig
{
    static constexpr bool kDefaultVisible{true};
    static constexpr fluvel_ip::Rgb_uc kDefaultOuterColor{palette::kDefaultOuterContour};
    static constexpr fluvel_ip::Rgb_uc kDefaultInnerColor{palette::kDefaultInnerContour};
#ifdef FLUVEL_PLATFORM_MOBILE
    // A phone has a small screen with many pixels per millimeter: a line of one pixel is thin.
    static constexpr int kDefaultThickness{2};
#else
    static constexpr int kDefaultThickness{1};
#endif
    static constexpr int kMaxThickness{4};

    bool outerVisible = kDefaultVisible;
    fluvel_ip::Rgb_uc outerColor{kDefaultOuterColor};

    bool innerVisible = kDefaultVisible;
    fluvel_ip::Rgb_uc innerColor{kDefaultInnerColor};

    /// Width of each of the two contour lines, in pixels of the contour grid. A wider line
    /// grows away from the other one, so that the boundary between them does not move.
    int thickness = kDefaultThickness;
};

/**
 * @brief Presentation options of the image viewer (screen only, never exported).
 */
struct ViewConfig
{
    static constexpr bool kDefaultOptionDisabled{false};
    static constexpr bool kDefaultOverlayEnabled{true};
    static constexpr int kDefaultMiniMapSize{160};

#ifdef FLUVEL_PLATFORM_MOBILE
    // The images of a camera are small (for example 640x480) for a phone screen: smoothed,
    // they are less pixelated.
    static constexpr bool kDefaultSmoothDisplay{true};
#else
    static constexpr bool kDefaultSmoothDisplay{kDefaultOptionDisabled};
#endif

    /// Limit of the brightness and contrast adjustments (they go from -limit to +limit).
    static constexpr int kAdjustmentLimit{100};

#ifdef FLUVEL_PLATFORM_MOBILE
    /// A phone knows which of its cameras faces the user: the mirror can follow it.
    static constexpr bool kMirrorAutoAvailable{true};
#else
    static constexpr bool kMirrorAutoAvailable{false};
#endif

    /// By default, the mirror follows the camera where it is available (see mirrorAuto).
    static constexpr bool kDefaultMirrorAuto{kMirrorAutoAvailable};

    bool mirrorMode{kDefaultOptionDisabled};

    /// The mirror is applied to the front camera only, and mirrorMode is not used. The QML
    /// video session only: the widgets user interface does not use it.
    bool mirrorAuto{kDefaultMirrorAuto};

    bool smoothDisplay{kDefaultSmoothDisplay};

    /// Brightness added to the displayed image (0 = unchanged). Screen only, not saved.
    int brightness{0};

    /// Contrast of the displayed image (0 = unchanged). Screen only, not saved.
    int contrast{0};

    /// Stretches the intensities of the displayed image to the full scale. Screen only, not saved.
    bool autoContrast{kDefaultOptionDisabled};

    bool algorithmOverlayEnabled{kDefaultOverlayEnabled};
    bool miniMapEnabled{kDefaultOverlayEnabled};

    /// Largest side of the (square) mini-map in pixels. The viewer makes it smaller in a small
    /// view (a share of the view, see ImageViewerWidget). Not saved in the user settings.
    int miniMapSize{kDefaultMiniMapSize};
};

/**
 * @brief Display configuration for rendering images and contours.
 *
 * Content options (background, contour) decide what is shown and also
 * apply to exports. View options only change how the viewer presents it.
 */
struct DisplayConfig
{
    static constexpr BackgroundImage kDefaultBackground{BackgroundImage::Preprocessed};

    BackgroundImage background = kDefaultBackground;

    ContourStyleConfig contour{};
    ViewConfig view{};
};

/**
 * @brief Parameters controlling optional image downscaling.
 *
 * Used to reduce computation cost by processing a lower-resolution image.
 */
struct DownscaleParams
{
    static constexpr bool kDefaultDownscaleEnabled{false};
    static constexpr int kDefaultDownscaleFactor{2};

    bool downscaleEnabled = kDefaultDownscaleEnabled;
    int downscaleFactor = kDefaultDownscaleFactor;
};

/**
 * @brief Parameters controlling optional image downscaling.
 *
 * Used to reduce computation cost by processing a lower-resolution image.
 */
struct ActiveContourConfig
{
    static constexpr fluvel_ip::Connectivity kDefaultConnectivity{fluvel_ip::Connectivity::Four};

    fluvel_ip::Connectivity connectivity = kDefaultConnectivity;
    fluvel_ip::ActiveContourParams contourParams{};
    fluvel_ip::RegionColorParams regionParams{};
};

/**
 * @brief Configuration for image processing pipeline.
 *
 * Combines active contour parameters, preprocessing, and optional downscaling.
 */
struct ImageComputeConfig
{
    ActiveContourConfig contourConfig{};

    QImage initialPhi;

    DownscaleParams downscale{};
    fluvel_ip::ProcessingParams processing{};
};

/**
 * @brief Complete settings for an image session.
 *
 * Includes both computation and display configuration.
 */
struct ImageSessionSettings
{
    ImageComputeConfig compute{};
    DisplayConfig display{};
};

/**
 * @brief Complete settings for an image session.
 *
 * Includes both computation and display configuration.
 */
struct VideoComputeConfig
{
    static constexpr bool kDefaultSpatialFilteringEnabled{true};
    static constexpr bool kDefaultTemporalFilteringEnabled{true};

    DownscaleParams downscale{};
    bool spatialFilteringEnabled = kDefaultSpatialFilteringEnabled;
    bool temporalFilteringEnabled = kDefaultTemporalFilteringEnabled;

    ActiveContourConfig contourConfig{};

    VideoComputeConfig()
    {
        // Video mode: prefer robustness over strict failure stopping
        contourConfig.contourParams.failureMode = fluvel_ip::FailureHandlingMode::RecoverOnFailure;
    }
};

/**
 * @brief Where the segmentation of a volume starts from.
 *
 * By default, an ellipsoid that fills the volume, centered. The user may place it, and size it.
 */
struct VolumeStartParams
{
    /// Diameter of the default ellipsoid, as a percentage of the size of the volume.
    static constexpr int kDefaultSizePercent{80};
    static constexpr int kMinSizePercent{1};
    static constexpr int kMaxSizePercent{100};

    /// The ellipsoid is the one of the user (otherwise the default one).
    bool custom = false;

    /// Center of the ellipsoid, in voxels of the loaded volume. A negative value is the middle.
    std::array<int, 3> center{-1, -1, -1};

    /// Diameter of the ellipsoid along each axis, as a percentage of the size of the volume.
    int sizePercent = kDefaultSizePercent;
};

/**
 * @brief Computation settings of a volume session.
 *
 * Volumes use the 3D connectivities (Six, Eighteen, TwentySix) and the gray speed model.
 */
struct VolumeComputeConfig
{
    static constexpr fluvel_ip::Connectivity kDefaultConnectivity{fluvel_ip::Connectivity::Six};

    fluvel_ip::Connectivity connectivity = kDefaultConnectivity;
    fluvel_ip::ActiveContourParams contourParams{};
    fluvel_ip::RegionParams regionParams{};

    /// The surface that the segmentation starts from.
    VolumeStartParams start{};

    /// The segmentation runs on a smaller volume when enabled.
    DownscaleParams downscale{};

    /// Noises added to the volume (after the downscale), to test the segmentation.
    fluvel_ip::VolumeNoiseParams noise{};

    /// Filters applied to the volume (after the noises).
    fluvel_ip::VolumeFilterParams filter{};
};

/**
 * @brief Complete settings for a volume session.
 *
 * Includes both computation and display configuration. The display configuration is the one
 * of the other sessions: the contour style is used by the slice views and the projection view.
 */
struct VolumeSessionSettings
{
    VolumeComputeConfig compute{};
    DisplayConfig display{};
};

/**
 * @brief Complete settings for a video session.
 *
 * Includes both computation and display configuration.
 */
struct VideoSessionSettings
{
    VideoComputeConfig compute{};
    DisplayConfig display{};
};

} // namespace fluvel
