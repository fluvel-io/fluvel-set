// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#ifndef Q_MOC_RUN
#include "color.hpp"
#include "color_selector_widget.hpp"
#endif

#include "image_viewer_listener.hpp"
#include "shape.hpp"

#include <QDialog>
#include <QImage>
#include <QString>
#include <QWidget>

#include <random>

class QSpinBox;
class QLabel;
class QGroupBox;
class QMenu;

namespace fluvel
{

class ImageViewerWidget;
class AnimatedPushButton;
class RecentFilesMenu;

/**
 * @brief Widget for shape extraction (one side of the Hausdorff comparison).
 *
 * This widget provides tools to:
 * - load and display images
 * - select the shape color
 * - generate and update shapes based on the selected color
 * - optionally apply noise for testing
 *
 * It integrates an ImageViewerWidget and reacts to user interactions
 * (e.g. color picking) via the ImageViewerListener interface.
 *
 * The widget maintains the current image, selected color, and resulting shape.
 */
class HausdorffWidget : public QWidget, public ImageViewerListener
{
    Q_OBJECT

public:
    HausdorffWidget(QWidget* parent = nullptr);

    /**
     * @name Accessors
     * @brief Read-only access to current shape data.
     * @{
     */

    [[nodiscard]]
    int imageWidth() const
    {
        return image_.width();
    }

    [[nodiscard]]
    int imageHeight() const
    {
        return image_.height();
    }

    const fluvel_ip::Shape& shape() const
    {
        return shape_;
    }
    const QImage& image() const
    {
        return image_;
    }
    const fluvel_ip::Rgb_uc& rgb() const
    {
        return selectedColor_;
    }

    /** @} */

    /**
     * @brief Saves current widget settings.
     */
    void saveSettings() const;

signals:
    /**
     * @brief Emitted when the internal list or shape changes.
     */
    void listChanged();

private:
    /**
     * @brief Handles color picking events from the image viewer.
     *
     * Updates the selected color and refreshes the shape.
     */
    void onColorPicked(const QColor& color, const QPoint& imagePos) override;

    /// Opens a file dialog to select an image.
    void openFilename();

    /// Opens an image from a drag-and-drop operation.
    void openDroppedImage(const QString& fileName);

    /// Loads the currently selected image.
    void openImage();

    /// Refreshes the analysis.
    void refresh();

    /// Refreshes the analysis with noise applied.
    void refreshWithNoise(int noisePercent);

    /// Handles color selection from the UI widget.
    void onColorSelected(const QColor& c);

    void createList();

    QLabel* textListLength_{nullptr};
    QString absoluteName_;
    QLabel* nameLabel_{nullptr};
    ImageViewerWidget* imageViewer_{nullptr};
    AnimatedPushButton* openButton_{nullptr};

    /// The images opened in this window (the list is shared by its two widgets).
    QMenu* recentMenu_{nullptr};
    RecentFilesMenu* recentImages_{nullptr};

    ColorSelectorWidget* colorSelector_{nullptr};
    fluvel_ip::Rgb_uc selectedColor_;

    QGroupBox* noiseGroup_{nullptr};
    QSpinBox* noiseSp_{nullptr};
    std::mt19937 rng_{std::random_device{}()};
    QImage noiseImage_;

    QImage image_;
    fluvel_ip::Shape shape_;

    QString lastDirectoryUsed_;

    static int countThis_;
    int idThis_;
};

} // namespace fluvel
