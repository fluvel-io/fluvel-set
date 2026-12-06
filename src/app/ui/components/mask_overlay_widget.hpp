// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include <QImage>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <vector>

namespace fluvel
{

/**
 * @brief Shows two masks of the same size one over the other, in three colors.
 *
 * A pixel is drawn in one color when it is inside the first mask only, in another when it is
 * inside the second mask only, and in a third one when it is inside both. A legend under the
 * picture gives the colors. The colors do not depend on the theme of the application, and are
 * chosen to be told apart by people who see colors differently.
 */
class MaskOverlayWidget : public QWidget
{
    Q_OBJECT

public:
    explicit MaskOverlayWidget(QWidget* parent = nullptr);

    /**
     * @brief Sets the masks to show.
     *
     * @param width Width of the masks.
     * @param height Height of the masks.
     * @param first Pixels of the first mask (1 inside, 0 outside), or null.
     * @param second Pixels of the second mask, or null.
     */
    void setMasks(int width, int height,
                  const std::shared_ptr<const std::vector<std::uint8_t>>& first,
                  const std::shared_ptr<const std::vector<std::uint8_t>>& second);

    /// Shows nothing.
    void clear();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage image_;
};

} // namespace fluvel
