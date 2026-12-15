// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "application_settings_types.hpp"
#endif

#include <QColor>
#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace fluvel
{

/**
 * @brief Presenter of the display settings of the video session for the QML user interface.
 *
 * The QML counterpart of DisplaySettingsWidget. Each change is written to
 * ApplicationSettings at once: the controller applies the content (background, contour),
 * and the page binds the view options to its FrameView.
 *
 * QML sees it as the singleton VideoDisplay of the module FluvelSet.
 */
class VideoDisplayModel : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoDisplay)
    QML_SINGLETON

    Q_PROPERTY(bool hasPreprocessing READ hasPreprocessing NOTIFY preprocessingChanged)
    Q_PROPERTY(bool preprocessed READ preprocessed WRITE setPreprocessed NOTIFY changed)

    Q_PROPERTY(bool outerVisible READ outerVisible WRITE setOuterVisible NOTIFY changed)
    Q_PROPERTY(QColor outerColor READ outerColor WRITE setOuterColor NOTIFY changed)
    Q_PROPERTY(bool innerVisible READ innerVisible WRITE setInnerVisible NOTIFY changed)
    Q_PROPERTY(QColor innerColor READ innerColor WRITE setInnerColor NOTIFY changed)
    Q_PROPERTY(int contourThickness READ contourThickness WRITE setContourThickness NOTIFY changed)
    Q_PROPERTY(int contourThicknessLimit READ contourThicknessLimit CONSTANT)

    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY changed)
    Q_PROPERTY(bool mirrorAuto READ mirrorAuto WRITE setMirrorAuto NOTIFY changed)
    Q_PROPERTY(bool mirrorAutoAvailable READ mirrorAutoAvailable CONSTANT)
    Q_PROPERTY(bool smoothDisplay READ smoothDisplay WRITE setSmoothDisplay NOTIFY changed)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY changed)
    Q_PROPERTY(int contrast READ contrast WRITE setContrast NOTIFY changed)
    Q_PROPERTY(bool autoContrast READ autoContrast WRITE setAutoContrast NOTIFY changed)
    Q_PROPERTY(bool overlay READ overlay WRITE setOverlay NOTIFY changed)

    Q_PROPERTY(int adjustmentLimit READ adjustmentLimit CONSTANT)

public:
    explicit VideoDisplayModel(QObject* parent = nullptr);

    /// False when the preprocessed image is the source one: there is nothing to choose.
    [[nodiscard]] bool hasPreprocessing() const;

    /// Show the preprocessed image (otherwise the source one).
    [[nodiscard]] bool preprocessed() const;
    void setPreprocessed(bool preprocessed);

    [[nodiscard]] bool outerVisible() const;
    void setOuterVisible(bool visible);
    [[nodiscard]] QColor outerColor() const;
    void setOuterColor(const QColor& color);
    [[nodiscard]] bool innerVisible() const;
    void setInnerVisible(bool visible);
    [[nodiscard]] QColor innerColor() const;
    void setInnerColor(const QColor& color);

    [[nodiscard]] int contourThickness() const;
    void setContourThickness(int thickness);
    [[nodiscard]] int contourThicknessLimit() const;

    [[nodiscard]] bool mirrored() const;
    void setMirrored(bool mirrored);

    /// The mirror follows the camera: only the front camera of a phone is mirrored.
    [[nodiscard]] bool mirrorAuto() const;
    void setMirrorAuto(bool automatic);

    /// False where the cameras have no known side (a computer): the choice is on or off.
    [[nodiscard]] bool mirrorAutoAvailable() const;
    [[nodiscard]] bool smoothDisplay() const;
    void setSmoothDisplay(bool enabled);
    [[nodiscard]] int brightness() const;
    void setBrightness(int brightness);
    [[nodiscard]] int contrast() const;
    void setContrast(int contrast);
    [[nodiscard]] bool autoContrast() const;
    void setAutoContrast(bool enabled);

    /// Information written over the video.
    [[nodiscard]] bool overlay() const;
    void setOverlay(bool enabled);

    /// Brightness and contrast go from -adjustmentLimit to +adjustmentLimit.
    [[nodiscard]] static int adjustmentLimit();

    Q_INVOKABLE void resetAdjustments();

signals:
    void changed();
    void preprocessingChanged();

private:
    /// Write a change of the display settings to ApplicationSettings.
    template <typename Edit>
    void editDisplay(Edit edit);
};

} // namespace fluvel
