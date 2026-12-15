// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "application_settings.hpp"

#include <QPainter>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

#ifdef FLUVEL_DEBUG
#include "image_debug.hpp"
#endif

namespace fluvel
{

namespace
{

static constexpr auto kPhiInitFilename = "initial_phi.png";

QSettings userSettings()
{
    return QSettings();
}

QSettings imgSessionSettings()
{
    QSettings base;
    QFileInfo info(base.fileName());
    QString dir = info.dir().absolutePath();

    return QSettings(dir + "/image_session.ini", QSettings::IniFormat);
}

QSettings camSessionSettings()
{
    QSettings base;
    QFileInfo info(base.fileName());
    QString dir = info.dir().absolutePath();

    return QSettings(dir + "/video_session.ini", QSettings::IniFormat);
}

QSettings volumeSessionSettings()
{
    QSettings base;
    QFileInfo info(base.fileName());
    QString dir = info.dir().absolutePath();

    return QSettings(dir + "/volume_session.ini", QSettings::IniFormat);
}

QSettings sessionSettings(fluvel::Session session)
{
    switch (session)
    {
        case fluvel::Session::Image:
            return imgSessionSettings();
        case fluvel::Session::Video:
            return camSessionSettings();
        case fluvel::Session::Volume:
            return volumeSessionSettings();
    }
    Q_UNREACHABLE();
}

QString rgbToString(const fluvel_ip::Rgb_uc& c)
{
    return QString("%1,%2,%3").arg(c.red).arg(c.green).arg(c.blue);
}

fluvel_ip::Rgb_uc rgbFromString(const QString& s, const fluvel_ip::Rgb_uc& defaultColor)
{
    auto clampToByte = [](int v) -> uint8_t
    {
        if (v < 0)
            return 0;
        if (v > 255)
            return 255;
        return static_cast<uint8_t>(v);
    };

    QStringList rgb = s.split(',');

    if (rgb.size() != 3)
        return defaultColor;

    fluvel_ip::Rgb_uc c;
    c.red = clampToByte(rgb[0].toInt());
    c.green = clampToByte(rgb[1].toInt());
    c.blue = clampToByte(rgb[2].toInt());

    return c;
}

} // namespace

ApplicationSettings& ApplicationSettings::instance()
{
    static ApplicationSettings instance;
    return instance;
}

ApplicationSettings::ApplicationSettings()
{
    loadUserPreferences();
    loadImageSessionSettings();
    loadVideoSessionSettings();
    loadVolumeSessionSettings();
}

void ApplicationSettings::save()
{
    saveUserPreferences();
    saveImageSessionSettings();
    saveVideoSessionSettings();
    saveVolumeSessionSettings();
}

void ApplicationSettings::saveQuiet()
{
    QSignalBlocker blocker(this);
    save();
}

void ApplicationSettings::saveImageSessionSettings()
{
    QSettings settings = imgSessionSettings();

    // algo

    saveAlgo(Session::Image, imageSettings_.compute.contourConfig);

    // phi init used only for image session
    saveInitialPhi();

    saveDownscale(Session::Image, imageSettings_.compute.downscale);

    settings.setValue("preprocess/processing_enabled",
                      imageSettings_.compute.processing.processingEnabled);

    settings.setValue("preprocess/gaussian_noise_enabled",
                      imageSettings_.compute.processing.gaussianNoiseEnabled);
    settings.setValue("preprocess/noise_std_dev", imageSettings_.compute.processing.noiseStdDev);
    settings.setValue("preprocess/salt_noise_enabled",
                      imageSettings_.compute.processing.saltNoiseEnabled);
    settings.setValue("preprocess/salt_noise_probability",
                      imageSettings_.compute.processing.saltNoiseProbability);
    settings.setValue("preprocess/speckle_noise_enabled",
                      imageSettings_.compute.processing.speckleNoiseEnabled);
    settings.setValue("preprocess/speckle_noise_std_dev",
                      imageSettings_.compute.processing.speckleNoiseStdDev);

    settings.setValue("preprocess/median_filter_enabled",
                      imageSettings_.compute.processing.medianFilterEnabled);
    settings.setValue("preprocess/median_kernel_size",
                      imageSettings_.compute.processing.medianKernelSize);

    settings.setValue("preprocess/mean_filter_enabled",
                      imageSettings_.compute.processing.meanFilterEnabled);
    settings.setValue("preprocess/mean_kernel_size",
                      imageSettings_.compute.processing.meanKernelSize);

    settings.setValue("preprocess/anisotropic_diffusion_enabled",
                      imageSettings_.compute.processing.anisotropicDiffusionEnabled);
    settings.setValue("preprocess/conduction_function",
                      static_cast<int>(imageSettings_.compute.processing.aniso.conduction));
    settings.setValue("preprocess/iterations", imageSettings_.compute.processing.aniso.iterations);
    settings.setValue("preprocess/lambda", imageSettings_.compute.processing.aniso.lambda);
    settings.setValue("preprocess/kappa", imageSettings_.compute.processing.aniso.kappa);

    settings.setValue("preprocess/opening_enabled",
                      imageSettings_.compute.processing.openingEnabled);
    settings.setValue("preprocess/opening_kernel_size",
                      imageSettings_.compute.processing.openingKernelSize);

    settings.setValue("preprocess/closing_enabled",
                      imageSettings_.compute.processing.closingEnabled);
    settings.setValue("preprocess/closing_kernel_size",
                      imageSettings_.compute.processing.closingKernelSize);

    settings.setValue("preprocess/top_hat_enabled",
                      imageSettings_.compute.processing.topHatEnabled);
    settings.setValue("preprocess/use_white_top_hat",
                      imageSettings_.compute.processing.useWhiteTopHat);
    settings.setValue("preprocess/top_hat_kernel_size",
                      imageSettings_.compute.processing.topHatKernelSize);

    // display

    saveDisplay(Session::Image, imageSettings_.display);

    emit imgSettingsChanged(imageSettings_);
}

void ApplicationSettings::setImageComputeSettings(const ImageComputeConfig& config)
{
#ifdef FLUVEL_DEBUG
    qDebug() << __FILE__ << ":" << __LINE__ << __func__
             << "phi:" << image_debug::describeImage(config.initialPhi);
#endif

    imageSettings_.compute = config;

#ifdef FLUVEL_DEBUG
    qDebug() << __FILE__ << ":" << __LINE__ << __func__
             << "phi:" << image_debug::describeImage(imageSettings_.compute.initialPhi);
#endif

    saveImageSessionSettings();
}

void ApplicationSettings::saveVideoSessionSettings()
{
    QSettings settings = camSessionSettings();

    // preprocess

    saveDownscale(Session::Video, videoSettings_.compute.downscale);

    settings.setValue("preprocess/spatial_filtering_enabled",
                      videoSettings_.compute.spatialFilteringEnabled);

    settings.setValue("preprocess/temporal_filtering_enabled",
                      videoSettings_.compute.temporalFilteringEnabled);

    // algo

    saveAlgo(Session::Video, videoSettings_.compute.contourConfig);

    // display

    saveDisplay(Session::Video, videoSettings_.display);

    emit videoSettingsChanged(videoSettings_);
}

void ApplicationSettings::setVideoComputeSettings(const VideoComputeConfig& config)
{
    videoSettings_.compute = config;

    saveVideoSessionSettings();
}

void ApplicationSettings::loadVolumeSessionSettings()
{
    loadVolumeAlgo(volumeSettings_.compute);
    loadDownscale(Session::Volume, volumeSettings_.compute.downscale);
    loadDisplay(Session::Volume, volumeSettings_.display);
}

void ApplicationSettings::saveVolumeSessionSettings()
{
    saveVolumeAlgo(volumeSettings_.compute);
    saveDownscale(Session::Volume, volumeSettings_.compute.downscale);
    saveDisplay(Session::Volume, volumeSettings_.display);
}

void ApplicationSettings::loadVolumeAlgo(VolumeComputeConfig& algoConfig)
{
    QSettings settings = sessionSettings(Session::Volume);

    const QString s = settings
                          .value("algo/connectivity",
                                 fluvel_ip::to_string(VolumeComputeConfig::kDefaultConnectivity))
                          .toString();

    const auto connectivity = fluvel_ip::connectivityFromString(s.toStdString());

    // A 2D connectivity (a file edited by hand) cannot be used on a volume.
    algoConfig.connectivity = (connectivity == fluvel_ip::Connectivity::Six ||
                               connectivity == fluvel_ip::Connectivity::Eighteen ||
                               connectivity == fluvel_ip::Connectivity::TwentySix)
                                  ? connectivity
                                  : VolumeComputeConfig::kDefaultConnectivity;

    algoConfig.contourParams.Na =
        settings.value("algo/cycle1_iterations", fluvel_ip::ActiveContourParams::kDefaultNa)
            .toInt();
    algoConfig.contourParams.cycle2Enabled =
        settings
            .value("algo/cycle2_smoothing_enabled",
                   fluvel_ip::ActiveContourParams::kDefaultCycle2Enabled)
            .toBool();
    algoConfig.contourParams.Ns =
        settings.value("algo/cycle2_iterations", fluvel_ip::ActiveContourParams::kDefaultNs)
            .toInt();
    algoConfig.contourParams.diskRadius =
        settings.value("algo/disk_radius", fluvel_ip::ActiveContourParams::kDefaultDiskRadius)
            .toInt();

    algoConfig.regionParams.lambdaOut =
        settings.value("algo/lambda_out", fluvel_ip::RegionParams::kDefaultLambdaOut).toInt();
    algoConfig.regionParams.lambdaIn =
        settings.value("algo/lambda_in", fluvel_ip::RegionParams::kDefaultLambdaIn).toInt();

    auto& start = algoConfig.start;

    start.custom = settings.value("algo/custom_start", false).toBool();
    start.center[0] = settings.value("algo/start_center_x", -1).toInt();
    start.center[1] = settings.value("algo/start_center_y", -1).toInt();
    start.center[2] = settings.value("algo/start_center_z", -1).toInt();
    start.sizePercent = std::clamp(
        settings.value("algo/start_size_percent", VolumeStartParams::kDefaultSizePercent).toInt(),
        VolumeStartParams::kMinSizePercent, VolumeStartParams::kMaxSizePercent);

    using Noise = fluvel_ip::VolumeNoiseParams;

    auto& noise = algoConfig.noise;

    noise.gaussianEnabled =
        settings.value("preprocess/gaussian_noise_enabled", Noise::kDefaultDisabled).toBool();
    noise.gaussianSigma =
        settings.value("preprocess/gaussian_noise_sigma", Noise::kDefaultSigmaPercent).toFloat();
    noise.saltEnabled =
        settings.value("preprocess/salt_noise_enabled", Noise::kDefaultDisabled).toBool();
    noise.saltProbability =
        settings.value("preprocess/salt_noise_probability", Noise::kDefaultSaltProbability)
            .toFloat();
    noise.speckleEnabled =
        settings.value("preprocess/speckle_noise_enabled", Noise::kDefaultDisabled).toBool();
    noise.speckleStdDev =
        settings.value("preprocess/speckle_noise_std", Noise::kDefaultSpeckleStdDev).toFloat();
    noise.ricianEnabled =
        settings.value("preprocess/rician_noise_enabled", Noise::kDefaultDisabled).toBool();
    noise.ricianSigma =
        settings.value("preprocess/rician_noise_sigma", Noise::kDefaultSigmaPercent).toFloat();

    using Filter = fluvel_ip::VolumeFilterParams;

    algoConfig.filter.gaussianEnabled =
        settings.value("preprocess/gaussian_filter_enabled", Filter::kDefaultDisabled).toBool();
    algoConfig.filter.gaussianSigma =
        settings.value("preprocess/gaussian_filter_sigma", Filter::kDefaultGaussianSigma).toFloat();
    algoConfig.filter.medianEnabled =
        settings.value("preprocess/median_filter_enabled", Filter::kDefaultDisabled).toBool();
    algoConfig.filter.medianRadius =
        settings.value("preprocess/median_filter_radius", Filter::kDefaultMedianRadius).toInt();
    algoConfig.filter.anisoEnabled =
        settings.value("preprocess/aniso_filter_enabled", Filter::kDefaultDisabled).toBool();
    algoConfig.filter.anisoIterations =
        settings.value("preprocess/aniso_filter_iterations", Filter::kDefaultAnisoIterations)
            .toInt();
    algoConfig.filter.anisoKappaPercent =
        settings.value("preprocess/aniso_filter_kappa", Filter::kDefaultAnisoKappaPercent)
            .toFloat();
}

void ApplicationSettings::saveVolumeAlgo(const VolumeComputeConfig& algoConfig)
{
    QSettings settings = sessionSettings(Session::Volume);

    settings.setValue("algo/connectivity", fluvel_ip::to_string(algoConfig.connectivity));
    settings.setValue("algo/cycle1_iterations", algoConfig.contourParams.Na);
    settings.setValue("algo/cycle2_smoothing_enabled", algoConfig.contourParams.cycle2Enabled);
    settings.setValue("algo/cycle2_iterations", algoConfig.contourParams.Ns);
    settings.setValue("algo/disk_radius", algoConfig.contourParams.diskRadius);
    settings.setValue("algo/lambda_out", algoConfig.regionParams.lambdaOut);
    settings.setValue("algo/lambda_in", algoConfig.regionParams.lambdaIn);

    settings.setValue("algo/custom_start", algoConfig.start.custom);
    settings.setValue("algo/start_center_x", algoConfig.start.center[0]);
    settings.setValue("algo/start_center_y", algoConfig.start.center[1]);
    settings.setValue("algo/start_center_z", algoConfig.start.center[2]);
    settings.setValue("algo/start_size_percent", algoConfig.start.sizePercent);

    const auto& noise = algoConfig.noise;

    settings.setValue("preprocess/gaussian_noise_enabled", noise.gaussianEnabled);
    settings.setValue("preprocess/gaussian_noise_sigma", noise.gaussianSigma);
    settings.setValue("preprocess/salt_noise_enabled", noise.saltEnabled);
    settings.setValue("preprocess/salt_noise_probability", noise.saltProbability);
    settings.setValue("preprocess/speckle_noise_enabled", noise.speckleEnabled);
    settings.setValue("preprocess/speckle_noise_std", noise.speckleStdDev);
    settings.setValue("preprocess/rician_noise_enabled", noise.ricianEnabled);
    settings.setValue("preprocess/rician_noise_sigma", noise.ricianSigma);

    settings.setValue("preprocess/gaussian_filter_enabled", algoConfig.filter.gaussianEnabled);
    settings.setValue("preprocess/gaussian_filter_sigma", algoConfig.filter.gaussianSigma);
    settings.setValue("preprocess/median_filter_enabled", algoConfig.filter.medianEnabled);
    settings.setValue("preprocess/median_filter_radius", algoConfig.filter.medianRadius);
    settings.setValue("preprocess/aniso_filter_enabled", algoConfig.filter.anisoEnabled);
    settings.setValue("preprocess/aniso_filter_iterations", algoConfig.filter.anisoIterations);
    settings.setValue("preprocess/aniso_filter_kappa", algoConfig.filter.anisoKappaPercent);
}

void ApplicationSettings::saveAlgo(Session session, const ActiveContourConfig& algoConfig)
{
    QSettings settings = sessionSettings(session);

    settings.setValue("algo/connectivity", fluvel_ip::to_string(algoConfig.connectivity));

    settings.setValue("algo/cycle1_iterations", algoConfig.contourParams.Na);

    settings.setValue("algo/cycle2_smoothing_enabled", algoConfig.contourParams.cycle2Enabled);

    settings.setValue("algo/cycle2_iterations", algoConfig.contourParams.Ns);

    settings.setValue("algo/disk_radius", algoConfig.contourParams.diskRadius);

    settings.setValue("algo/lambda_out", algoConfig.regionParams.lambdaOut);

    settings.setValue("algo/lambda_in", algoConfig.regionParams.lambdaIn);

    settings.setValue("algo/color_space", fluvel_ip::to_string(algoConfig.regionParams.colorSpace));

    settings.setValue("algo/color_weight_w1", algoConfig.regionParams.weights.c1);

    settings.setValue("algo/color_weight_w2", algoConfig.regionParams.weights.c2);

    settings.setValue("algo/color_weight_w3", algoConfig.regionParams.weights.c3);
}

void ApplicationSettings::saveDownscale(Session session, const DownscaleParams& downscaleParams)
{
    QSettings settings = sessionSettings(session);

    settings.setValue("preprocess/downscale_enabled", downscaleParams.downscaleEnabled);

    settings.setValue("preprocess/downscale_factor", downscaleParams.downscaleFactor);
}

void ApplicationSettings::setImageDisplayConfig(const DisplayConfig& displayConfig)
{
    imageSettings_.display = displayConfig;
    emit imgDisplaySettingsChanged(imageSettings_.display);
}

void ApplicationSettings::setVideoDisplayConfig(const DisplayConfig& displayConfig)
{
    videoSettings_.display = displayConfig;
    emit videoDisplaySettingsChanged(videoSettings_.display);
}

void ApplicationSettings::setVolumeComputeSettings(const VolumeComputeConfig& config)
{
    volumeSettings_.compute = config;

    saveVolumeSessionSettings();

    emit volumeSettingsChanged(volumeSettings_.compute);
}

void ApplicationSettings::setVolumeDisplayConfig(const DisplayConfig& displayConfig)
{
    volumeSettings_.display = displayConfig;
    emit volumeDisplaySettingsChanged(volumeSettings_.display);
}

void ApplicationSettings::saveDisplay(Session session, const DisplayConfig& displayConfig)
{
    QSettings settings = sessionSettings(session);

    settings.setValue("display/outer_contour/visible", displayConfig.contour.outerVisible);
    settings.setValue("display/outer_contour/rgb", rgbToString(displayConfig.contour.outerColor));

    settings.setValue("display/inner_contour/visible", displayConfig.contour.innerVisible);
    settings.setValue("display/inner_contour/rgb", rgbToString(displayConfig.contour.innerColor));

    settings.setValue("display/contour/thickness", displayConfig.contour.thickness);

    settings.setValue("display/algorithm_overlay/enabled",
                      displayConfig.view.algorithmOverlayEnabled);
    settings.setValue("display/mini_map/enabled", displayConfig.view.miniMapEnabled);

    settings.setValue("display/background", to_string(displayConfig.background));

    settings.setValue("display/mirror_mode", displayConfig.view.mirrorMode);

    settings.setValue("display/mirror_auto", displayConfig.view.mirrorAuto);

    settings.setValue("display/smooth_display", displayConfig.view.smoothDisplay);
}

void ApplicationSettings::loadImageSessionSettings()
{
    QSettings settings = imgSessionSettings();

    loadAlgo(Session::Image, imageSettings_.compute.contourConfig);

    bool isOk = loadInitialPhi();

    if (!isOk)
    {
        loadDefaultInitialPhi();
    }

    // preprocess
    loadDownscale(Session::Image, imageSettings_.compute.downscale);

    auto& fc = imageSettings_.compute.processing;

    fc.processingEnabled = settings.value("preprocess/processing_enabled", false).toBool();

    fc.gaussianNoiseEnabled = settings
                                  .value("preprocess/gaussian_noise_enabled",
                                         fluvel_ip::ProcessingParams::kDefaultDisabled)
                                  .toBool();
    fc.noiseStdDev =
        settings.value("preprocess/noise_std_dev", fluvel_ip::ProcessingParams::kDefaultStdNoise)
            .toFloat();
    fc.saltNoiseEnabled =
        settings
            .value("preprocess/salt_noise_enabled", fluvel_ip::ProcessingParams::kDefaultDisabled)
            .toBool();
    fc.saltNoiseProbability = settings
                                  .value("preprocess/salt_noise_probability",
                                         fluvel_ip::ProcessingParams::kDefaultSaltNoise)
                                  .toFloat();
    fc.speckleNoiseEnabled = settings
                                 .value("preprocess/speckle_noise_enabled",
                                        fluvel_ip::ProcessingParams::kDefaultDisabled)
                                 .toBool();
    fc.speckleNoiseStdDev = settings
                                .value("preprocess/speckle_noise_std_dev",
                                       fluvel_ip::ProcessingParams::kDefaultSpeckleNoise)
                                .toFloat();

    fc.medianFilterEnabled = settings
                                 .value("preprocess/median_filter_enabled",
                                        fluvel_ip::ProcessingParams::kDefaultDisabled)
                                 .toBool();
    fc.medianKernelSize =
        settings
            .value("preprocess/median_kernel_size", fluvel_ip::ProcessingParams::kDefaultKernelSize)
            .toInt();

    fc.meanFilterEnabled =
        settings
            .value("preprocess/mean_filter_enabled", fluvel_ip::ProcessingParams::kDefaultDisabled)
            .toBool();
    fc.meanKernelSize =
        settings
            .value("preprocess/mean_kernel_size", fluvel_ip::ProcessingParams::kDefaultKernelSize)
            .toInt();

    fc.anisotropicDiffusionEnabled = settings
                                         .value("preprocess/anisotropic_diffusion_enabled",
                                                fluvel_ip::ProcessingParams::kDefaultDisabled)
                                         .toBool();

    fc.aniso.conduction = static_cast<fluvel_ip::filter::ConductionFunction>(
        settings
            .value("preprocess/conduction_function",
                   static_cast<int>(fluvel_ip::filter::AnisoParams::kDefaultConduction))
            .toInt());

    fc.aniso.iterations =
        settings.value("preprocess/iterations", fluvel_ip::filter::AnisoParams::kDefaultIterations)
            .toInt();
    fc.aniso.lambda =
        settings.value("preprocess/lambda", fluvel_ip::filter::AnisoParams::kDefaultLambda)
            .toDouble();
    fc.aniso.kappa =
        settings.value("preprocess/kappa", fluvel_ip::filter::AnisoParams::kDefaultKappa)
            .toDouble();

    fc.openingEnabled =
        settings.value("preprocess/opening_enabled", fluvel_ip::ProcessingParams::kDefaultDisabled)
            .toBool();
    fc.openingKernelSize = settings
                               .value("preprocess/opening_kernel_size",
                                      fluvel_ip::ProcessingParams::kDefaultKernelSize)
                               .toInt();
    fc.closingEnabled =
        settings.value("preprocess/closing_enabled", fluvel_ip::ProcessingParams::kDefaultDisabled)
            .toBool();
    fc.closingKernelSize = settings
                               .value("preprocess/closing_kernel_size",
                                      fluvel_ip::ProcessingParams::kDefaultKernelSize)
                               .toInt();
    fc.topHatEnabled =
        settings.value("preprocess/top_hat_enabled", fluvel_ip::ProcessingParams::kDefaultDisabled)
            .toBool();
    fc.useWhiteTopHat =
        settings
            .value("preprocess/use_white_top_hat", fluvel_ip::ProcessingParams::kDefaultWhiteTopHat)
            .toBool();
    fc.topHatKernelSize = settings
                              .value("preprocess/top_hat_kernel_size",
                                     fluvel_ip::ProcessingParams::kDefaultKernelSize)
                              .toInt();

    // display
    loadDisplay(Session::Image, imageSettings_.display);
}

void ApplicationSettings::loadVideoSessionSettings()
{
    QSettings settings = camSessionSettings();

    // preprocess tab

    loadDownscale(Session::Video, videoSettings_.compute.downscale);

    videoSettings_.compute.spatialFilteringEnabled =
        settings
            .value("preprocess/spatial_filtering_enabled",
                   VideoComputeConfig::kDefaultSpatialFilteringEnabled)
            .toBool();

    videoSettings_.compute.temporalFilteringEnabled =
        settings
            .value("preprocess/temporal_filtering_enabled",
                   VideoComputeConfig::kDefaultTemporalFilteringEnabled)
            .toBool();

    loadAlgo(Session::Video, videoSettings_.compute.contourConfig);

    // display
    loadDisplay(Session::Video, videoSettings_.display);
}

void ApplicationSettings::loadAlgo(Session session, ActiveContourConfig& algoConfig)
{
    QSettings settings = sessionSettings(session);

    const QString s = settings
                          .value("algo/connectivity",
                                 fluvel_ip::to_string(ActiveContourConfig::kDefaultConnectivity))
                          .toString();

    algoConfig.connectivity = fluvel_ip::connectivityFromString(s.toStdString());

    algoConfig.contourParams.Na =
        settings.value("algo/cycle1_iterations", fluvel_ip::ActiveContourParams::kDefaultNa)
            .toInt();
    algoConfig.contourParams.cycle2Enabled =
        settings
            .value("algo/cycle2_smoothing_enabled",
                   fluvel_ip::ActiveContourParams::kDefaultCycle2Enabled)
            .toBool();
    algoConfig.contourParams.Ns =
        settings.value("algo/cycle2_iterations", fluvel_ip::ActiveContourParams::kDefaultNs)
            .toInt();
    algoConfig.contourParams.diskRadius =
        settings.value("algo/disk_radius", fluvel_ip::ActiveContourParams::kDefaultDiskRadius)
            .toInt();

    switch (session)
    {
        case Session::Video:
            algoConfig.contourParams.failureMode = fluvel_ip::FailureHandlingMode::RecoverOnFailure;
            break;

        case Session::Image:
        default:
            algoConfig.contourParams.failureMode = fluvel_ip::FailureHandlingMode::StopOnFailure;
            break;
    }

    algoConfig.regionParams.lambdaOut =
        settings.value("algo/lambda_out", fluvel_ip::RegionParams::kDefaultLambdaOut).toInt();
    algoConfig.regionParams.lambdaIn =
        settings.value("algo/lambda_in", fluvel_ip::RegionParams::kDefaultLambdaIn).toInt();

    const QString sCs =
        settings
            .value("algo/color_space",
                   fluvel_ip::to_string(fluvel_ip::RegionColorParams::kDefaultColorSpace))
            .toString();

    algoConfig.regionParams.colorSpace = fluvel_ip::colorSpaceFromString(sCs.toStdString());

    algoConfig.regionParams.weights.c1 =
        settings.value("algo/color_weight_w1", fluvel_ip::RegionColorParams::kDefaultWeights.c1)
            .toInt();
    algoConfig.regionParams.weights.c2 =
        settings.value("algo/color_weight_w2", fluvel_ip::RegionColorParams::kDefaultWeights.c2)
            .toInt();
    algoConfig.regionParams.weights.c3 =
        settings.value("algo/color_weight_w3", fluvel_ip::RegionColorParams::kDefaultWeights.c3)
            .toInt();
}

void ApplicationSettings::loadDownscale(Session session, DownscaleParams& downscaleParams)
{
    QSettings settings = sessionSettings(session);

    bool defaultIsDownscale = (session == Session::Video);

    downscaleParams.downscaleEnabled =
        settings.value("preprocess/downscale_enabled", defaultIsDownscale).toBool();

    downscaleParams.downscaleFactor =
        settings.value("preprocess/downscale_factor", DownscaleParams::kDefaultDownscaleFactor)
            .toInt();
}
void ApplicationSettings::loadDisplay(Session session, DisplayConfig& displayConfig)
{
    QSettings settings = sessionSettings(session);

    displayConfig.contour.outerVisible =
        settings.value("display/outer_contour/visible", ContourStyleConfig::kDefaultVisible)
            .toBool();
    displayConfig.contour.outerColor = rgbFromString(
        settings
            .value("display/outer_contour/rgb", rgbToString(ContourStyleConfig::kDefaultOuterColor))
            .toString(),
        ContourStyleConfig::kDefaultOuterColor);

    displayConfig.contour.innerVisible =
        settings.value("display/inner_contour/visible", ContourStyleConfig::kDefaultVisible)
            .toBool();
    displayConfig.contour.innerColor = rgbFromString(
        settings
            .value("display/inner_contour/rgb", rgbToString(ContourStyleConfig::kDefaultInnerColor))
            .toString(),
        ContourStyleConfig::kDefaultInnerColor);

    displayConfig.contour.thickness = std::clamp(
        settings.value("display/contour/thickness", ContourStyleConfig::kDefaultThickness).toInt(),
        1, ContourStyleConfig::kMaxThickness);

    displayConfig.view.algorithmOverlayEnabled =
        settings.value("display/algorithm_overlay/enabled", ViewConfig::kDefaultOverlayEnabled)
            .toBool();

    displayConfig.view.miniMapEnabled =
        settings.value("display/mini_map/enabled", ViewConfig::kDefaultOverlayEnabled).toBool();

    BackgroundImage defaultBackground = DisplayConfig::kDefaultBackground;

#ifdef FLUVEL_PLATFORM_MOBILE
    // A phone is expected to show what its camera sees.
    if (session == Session::Video)
        defaultBackground = BackgroundImage::Source;
#endif

    const QString s =
        settings
            .value("display/background",
                   QString::fromStdString(to_string(defaultBackground)))
            .toString();

    displayConfig.background = backgroundImageFromString(s.toStdString());

    displayConfig.view.mirrorMode =
        settings.value("display/mirror_mode", ViewConfig::kDefaultOptionDisabled).toBool();

    displayConfig.view.mirrorAuto =
        settings.value("display/mirror_auto", ViewConfig::kDefaultMirrorAuto).toBool();

    displayConfig.view.smoothDisplay =
        settings.value("display/smooth_display", ViewConfig::kDefaultSmoothDisplay).toBool();
}

QDir ApplicationSettings::settingsDirectory()
{
    QSettings settings;
    QFileInfo info(settings.fileName());
    return info.dir();
}

bool ApplicationSettings::loadInitialPhi()
{
    bool isOk = false;

    QDir dir = settingsDirectory();
    QString phiPath = dir.filePath(kPhiInitFilename);

    QImage& img = imageSettings_.compute.initialPhi;

    if (QFile::exists(phiPath))
    {
        img.load(phiPath);
    }

    if (!img.isNull() && img.format() != QImage::Format_Grayscale8)
    {
        img = img.convertToFormat(QImage::Format_Grayscale8);
    }

    if (!img.isNull() && img.format() == QImage::Format_Grayscale8)
    {
        isOk = true;
    }

    return isOk;
}

void ApplicationSettings::loadDefaultInitialPhi()
{
    imageSettings_.compute.initialPhi = defaultInitialPhi();
}

QImage ApplicationSettings::defaultInitialPhi()
{
    const int width = 1280;
    const int height = 720;

    QImage phi(width, height, QImage::Format_Grayscale8);
    phi.fill(Qt::black);

    QPainter painter(&phi);

    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::white);
    painter.setPen(Qt::NoPen);

    const int ellipseWidth = static_cast<int>(0.85 * width);
    const int ellipseHeight = static_cast<int>(0.85 * height);

    QRect boundingBox(width / 2 - ellipseWidth / 2, height / 2 - ellipseHeight / 2, ellipseWidth,
                      ellipseHeight);

    painter.drawEllipse(boundingBox);
    painter.end();

    return phi;
}

bool ApplicationSettings::saveInitialPhi()
{
    bool isOk = false;

    QImage img = imageSettings_.compute.initialPhi;

    if (!img.isNull() && img.format() == QImage::Format_Grayscale8)
    {
        QDir dir = settingsDirectory();
        QString phiPath = dir.filePath(kPhiInitFilename);

        isOk = img.save(phiPath, "PNG");
    }

    return isOk;
}

const ImageSessionSettings& ApplicationSettings::imageSettings() const
{
    return imageSettings_;
}

const VideoSessionSettings& ApplicationSettings::videoSettings() const
{
    return videoSettings_;
}

const VolumeSessionSettings& ApplicationSettings::volumeSettings() const
{
    return volumeSettings_;
}

Language ApplicationSettings::appLanguage() const
{
    return appLanguage_;
}

void ApplicationSettings::setAppLanguage(Language language)
{
    appLanguage_ = language;
}

SnapshotPreferences ApplicationSettings::defaultSnapshotPreferences()
{
    SnapshotPreferences preferences;

    preferences.directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);

    return preferences;
}

VideoRecordingPreferences ApplicationSettings::defaultVideoRecordingPreferences()
{
    VideoRecordingPreferences preferences;

    preferences.directory = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);

    return preferences;
}

void ApplicationSettings::loadUserPreferences()
{
    QSettings settings = userSettings();

    const QString language = settings.value("ui/language", "system").toString();
    appLanguage_ = languageFromString(language.toStdString());

    mediaResumeMode_ = static_cast<MediaResumeMode>(
        settings.value("preferences/media/resume_mode", int(MediaResumeMode::Ask)).toInt());

    if (mediaResumeMode_ != MediaResumeMode::Ask && mediaResumeMode_ != MediaResumeMode::Always &&
        mediaResumeMode_ != MediaResumeMode::Never)
    {
        mediaResumeMode_ = MediaResumeMode::Ask;
    }

    snapshotPreferences_.directory =
        settings.value("preferences/snapshot/directory", defaultSnapshotPreferences().directory)
            .toString();

    snapshotPreferences_.baseName =
        settings.value("preferences/snapshot/base_name", "image").toString();

    snapshotPreferences_.preferredFormat =
        settings.value("preferences/snapshot/format", QByteArray("png")).toByteArray();

    snapshotPreferences_.appendTimestamp =
        settings.value("preferences/snapshot/append_timestamp", true).toBool();

    snapshotPreferences_.saveMask =
        settings.value("preferences/snapshot/save_mask", false).toBool();

    videoRecordingPreferences_.recordingMode = static_cast<RecordingMode>(
        settings.value("preferences/video_recording/recording_mode", int(RecordingMode::SingleFile))
            .toInt());

    videoRecordingPreferences_.convertToStandardMp4 =
        settings.value("preferences/video_recording/convert_to_standard_mp4", false).toBool();

    videoRecordingPreferences_.retentionTimeMinutes =
        settings
            .value("preferences/video_recording/retention_time_minutes",
                   VideoRecordingPreferences::kDefaultRetentionTimeMinutes)
            .toInt();

    videoRecordingPreferences_.segmentCount =
        settings
            .value("preferences/video_recording/segment_count",
                   VideoRecordingPreferences::kDefaultSegmentCount)
            .toInt();

    videoRecordingPreferences_.directory = settings
                                               .value("preferences/video_recording/directory",
                                                      defaultVideoRecordingPreferences().directory)
                                               .toString();

    videoRecordingPreferences_.baseName =
        settings.value("preferences/video_recording/base_name", "video").toString();

    videoRecordingPreferences_.preferredCodec = static_cast<VideoCodec>(
        settings.value("preferences/video_recording/codec", int(VideoCodec::FFV1)).toInt());

    videoRecordingPreferences_.appendTimestamp =
        settings.value("preferences/video_recording/append_timestamp", true).toBool();

    recordingBufferSettings_.maxRamUsage =
        settings
            .value("preferences/recording_buffer/max_ram_usage",
                   static_cast<qulonglong>(recordingBufferSettings_.maxRamUsage))
            .toULongLong();

    recordingBufferSettings_.maxDiskUsage =
        settings
            .value("preferences/recording_buffer/max_disk_usage",
                   static_cast<qulonglong>(recordingBufferSettings_.maxDiskUsage))
            .toULongLong();

    recordingBufferSettings_.overflowPolicy =
        static_cast<BufferOverflowPolicy>(settings
                                              .value("preferences/recording_buffer/overflow_policy",
                                                     int(BufferOverflowPolicy::StopRecording))
                                              .toInt());
}

void ApplicationSettings::saveUserPreferences()
{
    QSettings settings = userSettings();

    settings.setValue("ui/language", to_string(appLanguage_));

    settings.setValue("preferences/media/resume_mode", int(mediaResumeMode_));

    settings.setValue("preferences/snapshot/directory", snapshotPreferences_.directory);
    settings.setValue("preferences/snapshot/base_name", snapshotPreferences_.baseName);
    settings.setValue("preferences/snapshot/format", snapshotPreferences_.preferredFormat);
    settings.setValue("preferences/snapshot/append_timestamp",
                      snapshotPreferences_.appendTimestamp);
    settings.setValue("preferences/snapshot/save_mask", snapshotPreferences_.saveMask);

    settings.setValue("preferences/video_recording/directory",
                      videoRecordingPreferences_.directory);
    settings.setValue("preferences/video_recording/base_name", videoRecordingPreferences_.baseName);
    settings.setValue("preferences/video_recording/codec",
                      int(videoRecordingPreferences_.preferredCodec));
    settings.setValue("preferences/video_recording/append_timestamp",
                      videoRecordingPreferences_.appendTimestamp);
    settings.setValue("preferences/video_recording/recording_mode",
                      int(videoRecordingPreferences_.recordingMode));
    settings.setValue("preferences/video_recording/convert_to_standard_mp4",
                      videoRecordingPreferences_.convertToStandardMp4);
    settings.setValue("preferences/video_recording/retention_time_minutes",
                      videoRecordingPreferences_.retentionTimeMinutes);
    settings.setValue("preferences/video_recording/segment_count",
                      videoRecordingPreferences_.segmentCount);

    settings.setValue("preferences/recording_buffer/max_ram_usage",
                      static_cast<qulonglong>(recordingBufferSettings_.maxRamUsage));

    settings.setValue("preferences/recording_buffer/max_disk_usage",
                      static_cast<qulonglong>(recordingBufferSettings_.maxDiskUsage));

    settings.setValue("preferences/recording_buffer/overflow_policy",
                      int(recordingBufferSettings_.overflowPolicy));
}

const SnapshotPreferences& ApplicationSettings::snapshotPreferences() const
{
    return snapshotPreferences_;
}

const VideoRecordingPreferences& ApplicationSettings::videoRecordingPreferences() const
{
    return videoRecordingPreferences_;
}

void ApplicationSettings::setSnapshotPreferences(const SnapshotPreferences& preferences)
{
    snapshotPreferences_ = preferences;
    emit snapshotPreferencesChanged(snapshotPreferences_);
}

void ApplicationSettings::setVideoRecordingPreferences(const VideoRecordingPreferences& preferences)
{
    videoRecordingPreferences_ = preferences;
    emit videoRecordingPreferencesChanged(videoRecordingPreferences_);
}

MediaResumeMode ApplicationSettings::mediaResumeMode() const
{
    return mediaResumeMode_;
}

void ApplicationSettings::setMediaResumeMode(MediaResumeMode mode)
{
    if (mediaResumeMode_ == mode)
        return;

    mediaResumeMode_ = mode;
    emit mediaResumeModeChanged(mediaResumeMode_);
}

RecordingBufferSettings ApplicationSettings::recordingBufferSettings() const
{
    return recordingBufferSettings_;
}

void ApplicationSettings::setRecordingBufferSettings(const RecordingBufferSettings& settings)
{
    recordingBufferSettings_ = settings;
    emit recordingBufferSettingsChanged(recordingBufferSettings_);
}

} // namespace fluvel
