// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include "recording_buffer_settings.hpp"

#include <QDir>
#include <QImage>
#include <QObject>

namespace fluvel
{

/**
 * @brief Singleton managing persistent application settings.
 *
 * ApplicationSettings centralizes all configuration used by the application,
 * including:
 * - image session settings
 * - video session settings
 * - display configuration
 * - application language
 *
 * Settings are loaded from persistent storage at startup, can be updated
 * at runtime, and are saved back to disk when required.
 *
 * Changes are propagated to the user interface through Qt signals,
 * allowing widgets and controllers to react automatically to configuration
 * updates.
 *
 * @note Intended to be accessed through ApplicationSettings::instance().
 * @note This class is expected to live in the Qt main thread.
 */
class ApplicationSettings : public QObject
{
    Q_OBJECT

public:
    /// The initial contour used when the user has not drawn one: a centered ellipse.
    [[nodiscard]]
    static QImage defaultInitialPhi();

    /**
     * @brief Access the global ApplicationSettings instance.
     *
     * @return Singleton instance.
     */
    static ApplicationSettings& instance();

    /**
     * @brief Construct the settings manager.
     *
     * Typically initializes settings from persistent storage.
     */
    ApplicationSettings();
    ~ApplicationSettings() override = default;

    /**
     * @brief Save all settings to persistent storage.
     */
    void save();

    /**
     * @brief Save settings without emitting signals or UI updates.
     */
    void saveQuiet();

    /**
     * @brief Get image session settings.
     */
    const ImageSessionSettings& imageSettings() const;

    /**
     * @brief Get video session settings.
     */
    const VideoSessionSettings& videoSettings() const;

    /**
     * @brief Get volume session settings.
     */
    const VolumeSessionSettings& volumeSettings() const;

    /**
     * @brief Get current application language.
     */
    Language appLanguage() const;

    /**
     * @brief Set application language.
     */
    void setAppLanguage(Language language);

    /**
     * @brief Update full image session settings.
     */
    void setImageComputeSettings(const ImageComputeConfig& config);

    /**
     * @brief Update full video session settings.
     */
    void setVideoComputeSettings(const VideoComputeConfig& config);

    /**
     * @brief Update full video session settings.
     */
    void setImageDisplayConfig(const DisplayConfig& displayConfig);

    /**
     * @brief Update video display configuration only.
     */
    void setVideoDisplayConfig(const DisplayConfig& displayConfig);

    /**
     * @brief Update volume compute settings (3D active contour).
     *
     * Persists the settings and emits volumeSettingsChanged(), which makes the volume window
     * restart its segmentation.
     */
    void setVolumeComputeSettings(const VolumeComputeConfig& config);

    /**
     * @brief Update volume display configuration only.
     */
    void setVolumeDisplayConfig(const DisplayConfig& displayConfig);

    /**
     * @brief Factory snapshot preferences.
     *
     * The directory is the platform's standard pictures location, resolved
     * through Qt, so it depends on the platform.
     */
    static SnapshotPreferences defaultSnapshotPreferences();

    /**
     * @brief Factory video recording preferences.
     *
     * The directory is the platform's standard movies location, resolved
     * through Qt, so it depends on the platform.
     */
    static VideoRecordingPreferences defaultVideoRecordingPreferences();

    /**
     * @brief Get persistent snapshot preferences.
     *
     * @return Current snapshot preferences.
     */
    const SnapshotPreferences& snapshotPreferences() const;

    /**
     * @brief Get persistent video recording preferences.
     *
     * @return Current video recording preferences.
     */
    const VideoRecordingPreferences& videoRecordingPreferences() const;

    /**
     * @brief Set persistent snapshot preferences.
     *
     * @param preferences Snapshot preferences to apply.
     */
    void setSnapshotPreferences(const SnapshotPreferences& preferences);

    /**
     * @brief Set persistent video recording preferences.
     *
     * @param preferences Video recording preferences to apply.
     */
    void setVideoRecordingPreferences(const VideoRecordingPreferences& preferences);

    /**
     * @brief Returns what to do when an unfinished media is opened again.
     */
    MediaResumeMode mediaResumeMode() const;

    /**
     * @brief Sets what to do when an unfinished media is opened again.
     */
    void setMediaResumeMode(MediaResumeMode mode);

    /**
     * @brief Returns the recording buffer settings.
     *
     * These settings control the amount of RAM and temporary disk space used
     * for video recording, as well as the behavior when the recording buffer
     * becomes full.
     *
     * @return The current recording buffer settings.
     */
    RecordingBufferSettings recordingBufferSettings() const;

    /**
     * @brief Updates the recording buffer settings.
     *
     * Stores the recording buffer configuration used for subsequent recording
     * sessions.
     *
     * @param settings New recording buffer settings.
     */
    void setRecordingBufferSettings(const RecordingBufferSettings& settings);

    /**
     * @brief Load persistent user preferences from storage.
     */
    void loadUserPreferences();

    /**
     * @brief Save persistent user preferences to storage.
     */
    void saveUserPreferences();

signals:
    /**
     * @brief Emitted when image session settings change.
     */
    void imgSettingsChanged(const fluvel::ImageSessionSettings& conf);

    /**
     * @brief Emitted when image display settings change.
     */
    void imgDisplaySettingsChanged(const fluvel::DisplayConfig& conf);

    /**
     * @brief Emitted when video session settings change.
     */
    void videoSettingsChanged(const fluvel::VideoSessionSettings& conf);

    /**
     * @brief Emitted when video display settings change.
     */
    void videoDisplaySettingsChanged(const fluvel::DisplayConfig& conf);

    /**
     * @brief Emitted when the volume compute settings are changed with setVolumeComputeSettings().
     */
    void volumeSettingsChanged(const fluvel::VolumeComputeConfig& conf);

    /**
     * @brief Emitted when volume display settings change.
     */
    void volumeDisplaySettingsChanged(const fluvel::DisplayConfig& conf);

    /**
     * @brief Emitted when the snapshot preferences change.
     */
    void snapshotPreferencesChanged(const fluvel::SnapshotPreferences& preferences);

    /**
     * @brief Emitted when the video recording preferences change.
     */
    void videoRecordingPreferencesChanged(const fluvel::VideoRecordingPreferences& preferences);

    /**
     * @brief Emitted when the media resume mode changes.
     */
    void mediaResumeModeChanged(fluvel::MediaResumeMode mode);

    /**
     * @brief Emitted when the recording buffer settings change.
     */
    void recordingBufferSettingsChanged(const fluvel::RecordingBufferSettings& settings);

private:
    /// Load image session settings from storage.
    void loadImageSessionSettings();

    /// Load video session settings from storage.
    void loadVideoSessionSettings();

    /// Save image session settings to storage.
    void saveImageSessionSettings();

    /// Save video session settings to storage.
    void saveVideoSessionSettings();

    /// Load volume session settings from storage.
    void loadVolumeSessionSettings();

    /// Save volume session settings to storage.
    void saveVolumeSessionSettings();

    /// Load the algorithm configuration of the volume session (3D connectivities, gray speed).
    void loadVolumeAlgo(VolumeComputeConfig& algoConfig);

    /// Save the algorithm configuration of the volume session.
    void saveVolumeAlgo(const VolumeComputeConfig& algoConfig);

    /// Load algorithm configuration for a given session.
    void loadAlgo(Session session, ActiveContourConfig& algoConfig);

    /// Load downscale parameters for a given session.
    void loadDownscale(Session session, DownscaleParams& downscaleParams);

    /// Load display configuration for a given session.
    void loadDisplay(Session session, DisplayConfig& displayConfig);

    /// Save algorithm configuration for a given session.
    void saveAlgo(Session session, const ActiveContourConfig& algoConfig);

    /// Save downscale parameters for a given session.
    void saveDownscale(Session session, const DownscaleParams& downscaleParams);

    /// Save display configuration for a given session.
    void saveDisplay(Session session, const DisplayConfig& displayConfig);

    /**
     * @brief Get the directory where settings are stored.
     */
    QDir settingsDirectory();

    /// Load default initial level-set function.
    void loadDefaultInitialPhi();

    /// Load initial level-set from storage.
    bool loadInitialPhi();

    /// Save initial level-set to storage.
    bool saveInitialPhi();

    /// Current image session settings.
    ImageSessionSettings imageSettings_{};

    /// Current video session settings.
    VideoSessionSettings videoSettings_{};

    /// Current volume session settings.
    VolumeSessionSettings volumeSettings_{};

    /// Current application language.
    Language appLanguage_{Language::System};

    /// Current persistent snapshot preferences.
    SnapshotPreferences snapshotPreferences_{};

    /// Current persistent video recording preferences.
    VideoRecordingPreferences videoRecordingPreferences_{};

    /**
     * @brief Current persistent recording buffer settings.
     *
     * Stores the user-configurable recording buffer preferences, including
     * memory limits, temporary storage limits, overflow policy, and circular
     * buffer duration.
     */
    RecordingBufferSettings recordingBufferSettings_{};

    MediaResumeMode mediaResumeMode_{MediaResumeMode::Ask};
};

} // namespace fluvel
