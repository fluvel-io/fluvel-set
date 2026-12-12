// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace fluvel
{

/**
 * @brief Presenter of the video session settings for the QML user interface.
 *
 * The QML counterpart of VideoSettingsDialog. Each change is written to
 * ApplicationSettings at once, which applies it to the running session.
 *
 * QML sees it as the singleton VideoSettings of the module FluvelSet.
 */
class VideoSettingsModel : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoSettings)
    QML_SINGLETON

    Q_PROPERTY(bool downscale READ downscale WRITE setDownscale NOTIFY changed)
    Q_PROPERTY(int downscaleFactor READ downscaleFactor WRITE setDownscaleFactor NOTIFY changed)
    Q_PROPERTY(bool spatialSmoothing READ spatialSmoothing WRITE setSpatialSmoothing NOTIFY changed)
    Q_PROPERTY(
        bool temporalSmoothing READ temporalSmoothing WRITE setTemporalSmoothing NOTIFY changed)

    Q_PROPERTY(int connectivity READ connectivity WRITE setConnectivity NOTIFY changed)
    Q_PROPERTY(int na READ na WRITE setNa NOTIFY changed)
    Q_PROPERTY(int lambdaOut READ lambdaOut WRITE setLambdaOut NOTIFY changed)
    Q_PROPERTY(int lambdaIn READ lambdaIn WRITE setLambdaIn NOTIFY changed)
    Q_PROPERTY(int colorSpace READ colorSpace WRITE setColorSpace NOTIFY changed)
    Q_PROPERTY(int weight1 READ weight1 WRITE setWeight1 NOTIFY changed)
    Q_PROPERTY(int weight2 READ weight2 WRITE setWeight2 NOTIFY changed)
    Q_PROPERTY(int weight3 READ weight3 WRITE setWeight3 NOTIFY changed)

    Q_PROPERTY(bool smoothing READ smoothing WRITE setSmoothing NOTIFY changed)
    Q_PROPERTY(int ns READ ns WRITE setNs NOTIFY changed)
    Q_PROPERTY(int diskRadius READ diskRadius WRITE setDiskRadius NOTIFY changed)

    Q_PROPERTY(int maxWeight READ maxWeight CONSTANT)

public:
    explicit VideoSettingsModel(QObject* parent = nullptr);

    [[nodiscard]] bool downscale() const;
    void setDownscale(bool enabled);
    [[nodiscard]] int downscaleFactor() const;
    void setDownscaleFactor(int factor);
    [[nodiscard]] bool spatialSmoothing() const;
    void setSpatialSmoothing(bool enabled);
    [[nodiscard]] bool temporalSmoothing() const;
    void setTemporalSmoothing(bool enabled);

    /// Neighborhood of the contour: 4 or 8.
    [[nodiscard]] int connectivity() const;
    void setConnectivity(int neighbors);

    [[nodiscard]] int na() const;
    void setNa(int na);
    [[nodiscard]] int lambdaOut() const;
    void setLambdaOut(int weight);
    [[nodiscard]] int lambdaIn() const;
    void setLambdaIn(int weight);

    /// Index in colorSpaceNames(): RGB, YUV, Lab, Luv.
    [[nodiscard]] int colorSpace() const;
    void setColorSpace(int index);

    [[nodiscard]] int weight1() const;
    void setWeight1(int weight);
    [[nodiscard]] int weight2() const;
    void setWeight2(int weight);
    [[nodiscard]] int weight3() const;
    void setWeight3(int weight);

    [[nodiscard]] bool smoothing() const;
    void setSmoothing(bool enabled);
    [[nodiscard]] int ns() const;
    void setNs(int ns);
    [[nodiscard]] int diskRadius() const;
    void setDiskRadius(int radius);

    /// Largest value of lambdaOut, lambdaIn and of the component weights.
    [[nodiscard]] static int maxWeight();

    /// Names of the color spaces, in the order of colorSpace.
    Q_INVOKABLE QStringList colorSpaceNames() const;

    Q_INVOKABLE void restoreDefaults();

signals:
    void changed();

private:
    /// Write a change of the compute settings to ApplicationSettings.
    template <typename Edit>
    void editCompute(Edit edit);
};

} // namespace fluvel
