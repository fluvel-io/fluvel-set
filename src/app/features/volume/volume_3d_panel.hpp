// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "volume_3d_view.hpp"

#include <QImage>
#include <QWidget>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QRadioButton;
class QSlider;

namespace fluvel
{

class VolumeCursor;

/**
 * @brief The 3D view of a volume with its controls: the rendering mode, its strength and the
 *        opacity of the segmentation.
 *
 * The strength has the meaning that goes with the mode (the fade of the Depth mode, the threshold
 * of the Local and Surface modes, the opacity of the Transparent mode) and each keeps its own
 * value, remembered between two runs. The functions of the view that are not about the controls
 * are passed on to it.
 */
class Volume3DPanel final : public QWidget
{
    Q_OBJECT

public:
    explicit Volume3DPanel(QWidget* parent = nullptr);

    /// The widget that shows the image, without the buttons around it: what the controls of a
    /// maximized view are drawn over.
    [[nodiscard]]
    QWidget* displayWidget() const;

    /// The rows of widgets under the image (what the maximized view moves to its own panel).
    [[nodiscard]]
    QWidget* controlsWidget() const;

    /// See Volume3DView::setVolume().
    void setVolume(std::shared_ptr<const AnyVolume> volume, const VolumeOrientation& orientation);

    /// See Volume3DView::setOrientation().
    void setOrientation(const VolumeOrientation& orientation);

    /// See Volume3DView::setWindow().
    void setWindow(const fluvel_ip::VoxelWindow& window);

    /// See Volume3DView::setLevelSet().
    void setLevelSet(std::shared_ptr<const fluvel_ip::DiscreteLevelSetND<3>> phi);

    /// See Volume3DView::setContourStyle().
    void setContourStyle(const ContourStyleConfig& style);

    /// The 3D view drawn again in a square of @p side pixels, whatever the size of the view
    /// (null if it cannot be read).
    [[nodiscard]]
    QImage renderedImage(int side) const;

    /// See Volume3DView::setPalette().
    void setPalette(VolumePalette palette);

    /// Makes the planes follow the cursor of the slice views.
    void setCursor(VolumeCursor* cursor);

signals:
    /// See Volume3DView::unavailable().
    void unavailable();

    /// See Volume3DView::toggleFullscreenRequested().
    void toggleFullscreenRequested();

    /// Emitted when the user chooses other colors with the combo of the view.
    void paletteChanged(fluvel::VolumePalette palette);

private:
    Render3DMode mode() const;

    /// Checks the button of a direction of the view (none: the volume was turned by hand).
    void checkDirection(QRadioButton* checked);

    /// The strength of the current mode (its own value).
    int& strength();

    /// Shows the controls of the current mode and gives the view its rendering.
    void applyMode();

    Volume3DView* view_{nullptr};
    QComboBox* modeCombo_{nullptr};
    QComboBox* paletteCombo_{nullptr};
    QWidget* controls_{nullptr};
    QSlider* strengthSlider_{nullptr};
    QLabel* strengthLabel_{nullptr};
    QSlider* shellSlider_{nullptr};
    QLabel* shellLabel_{nullptr};
    QCheckBox* planesCheck_{nullptr};
    QCheckBox* imageCheck_{nullptr};
    QCheckBox* contourCheck_{nullptr};
    QComboBox* layerCombo_{nullptr};
    QRadioButton* obliqueButton_{nullptr};
    std::array<QRadioButton*, 3> axisButtons_{}; // axial, coronal, sagittal

    int depthPercent_{60};
    int thresholdPercent_{50};
    int opacityPercent_{30};
};

} // namespace fluvel
