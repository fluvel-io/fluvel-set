// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "mask_comparison.hpp"
#include "volume_view.hpp"

#include <QMainWindow>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class QCloseEvent;
class QLabel;
class QThread;
class QMenu;

namespace fluvel
{

class AnimatedPushButton;
class RecentFilesMenu;

/**
 * @brief Window comparing two masks (binary volumes) with overlap and distance measures.
 *
 * The user opens two volume files (NRRD, MetaImage or NIfTI), for example the segmentation
 * exported by the application and a reference. A voxel is inside a mask when its value is not 0.
 * The masks must have the same grid (sizes, spacing, orientation and origin when the files
 * give it), since a measure on masks that do not cover the same voxels would not be exact.
 *
 * The measures are computed in a separate thread, so the window stays responsive.
 */
class MaskComparisonWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MaskComparisonWindow(QWidget* parent = nullptr);
    ~MaskComparisonWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    /// A mask read from a file: its voxels (1 inside, 0 outside) and its geometry.
    struct Mask
    {
        QString name;
        int width{0};
        int height{0};
        int depth{0};
        fluvel_ip::VoxelSpacing spacing;
        std::array<bool, 3> orientation{};
        std::optional<std::array<double, 3>> origin;
        std::size_t inside{0};
        std::shared_ptr<const std::vector<std::uint8_t>> voxels;
    };

    struct Slot
    {
        QLabel* nameLabel{nullptr};
        QLabel* infoLabel{nullptr};
        RecentFilesMenu* recent{nullptr};
        std::optional<Mask> mask;
    };

    /// Asks for a file and reads it in the slot @p index (0 or 1).
    void openMask(int index);

    /// Reads the file @p path in the slot @p index. Returns false when it was not loaded.
    bool loadMask(int index, const QString& path);

    /// Why the two masks cannot be compared (empty when they can).
    static QString incompatibility(const Mask& first, const Mask& second);

    void showSlot(int index);
    void updateCompareButton();
    void compute();
    void showResults(const fluvel_ip::MaskComparison& measures, double elapsedSec);
    void showPlaceholders(const QString& mark);

    /// A distance (given in the unit of the spacing) with its unit.
    QString distanceText(double value) const;

    /// A volume with its unit, and the number of voxels.
    QString volumeText(double volume, std::size_t voxels) const;

    bool spacingIsKnown() const;

    Slot slots_[2];
    AnimatedPushButton* compareButton_{nullptr};

    QLabel* diceLabel_{nullptr};
    QLabel* jaccardLabel_{nullptr};
    QLabel* volume1Label_{nullptr};
    QLabel* volume2Label_{nullptr};
    QLabel* hausdorffLabel_{nullptr};
    QLabel* quantileLabel_{nullptr};
    QLabel* meanLabel_{nullptr};
    QLabel* timeLabel_{nullptr};

    QThread* thread_{nullptr};
    std::atomic<bool> cancel_{false};
    quint64 requestId_{0};
};

} // namespace fluvel
