// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "mask_comparison.hpp"
#include "volume_view.hpp"

#include <QFutureWatcher>
#include <QMainWindow>
#include <QSize>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QCloseEvent;
class QEvent;
class QGroupBox;
class QLabel;
class QObject;
class QProgressDialog;
class QShowEvent;
class QThread;
class QWidget;

namespace fluvel
{

class AnimatedPushButton;
class RecentFilesMenu;

/**
 * @brief A mask read from a file: its voxels (1 inside, 0 outside) and its geometry.
 *
 * A 2D mask is a mask of depth 1.
 */
struct ComparableMask
{
    QString name;
    int width{0};
    int height{0};
    int depth{1};
    fluvel_ip::VoxelSpacing spacing;
    std::array<bool, 3> orientation{};
    std::optional<std::array<double, 3>> origin;
    std::size_t inside{0};
    std::shared_ptr<const std::vector<std::uint8_t>> voxels;
};

/**
 * @brief Result of reading a mask file: a mask, or why there is none.
 */
struct MaskReadResult
{
    std::optional<ComparableMask> mask;
    QString error;
    bool cancelled{false}; ///< The user cancelled: no error to show.
};

/**
 * @brief Progress of the reading of a mask: @p done steps out of @p total.
 *
 * @return false to stop the reading (the user cancelled it).
 */
using MaskReadProgress = std::function<bool(int done, int total)>;

/**
 * @brief Reads a mask file (see MaskComparisonWindowBase::maskReader()).
 *
 * Called in a thread of the pool: it must not use a window or a widget.
 */
using MaskReader = std::function<MaskReadResult(const QString& path, const MaskReadProgress&)>;

/**
 * @brief What differs between the windows that compare masks: the texts, which speak of
 *        voxels and surfaces or of pixels and contours, and the keys of the settings.
 *
 * The texts are translated by the window that gives them.
 */
struct MaskComparisonConfig
{
    QSize defaultSize;

    /// Settings: geometry of the window.
    QString geometryKey;
    /// Settings: list of the recent masks (shared by the two slots of the window).
    QString recentKey;
    /// Settings: directory of the last file opened.
    QString directoryKey;

    QString openToolTip;
    QString fileFilter;

    /// Progress dialog shown while a large mask is read.
    QString loadingText;
    QString cancelText;

    QString diceToolTip;
    QString jaccardToolTip;
    QString size1Label; ///< For example "Volume of mask 1:".
    QString size2Label;
    QString size1ToolTip;
    QString size2ToolTip;

    QString distanceGroupTitle;
    QString hausdorffToolTip;
    QString quantileToolTip;
    QString meanLabel;
    QString meanToolTip;
};

/**
 * @brief Window comparing two masks with overlap and distance measures.
 *
 * The user opens two files, for example the segmentation exported by the application and a
 * reference. A voxel is inside a mask when its value is not 0. The masks must have the same grid
 * (sizes, spacing, orientation and origin when the files give it), since a measure on masks that
 * do not cover the same voxels would not be exact.
 *
 * The files are read and the measures computed in other threads, so the window stays responsive.
 *
 * This class holds what the windows that compare volumes and images have in common. A derived
 * class gives the texts (see MaskComparisonConfig), reads the files and writes the numbers, and
 * can add a preview next to the measures.
 */
class MaskComparisonWindowBase : public QMainWindow
{
    Q_OBJECT

public:
    ~MaskComparisonWindowBase() override;

protected:
    explicit MaskComparisonWindowBase(QWidget* parent = nullptr);

    /**
     * @brief Builds the window. To be called by the constructor of the derived class, which
     *        must be complete: the virtual functions below are called.
     */
    void initialize(const MaskComparisonConfig& config);

    /**
     * @brief How a mask file is read.
     *
     * The reader runs in a thread of the pool, while the window shows the progress: it uses its
     * arguments only, never the window, which may even be closed before it ends.
     */
    virtual MaskReader maskReader() const = 0;

    /// What is said about a mask under its name (its size and its number of voxels inside).
    virtual QString slotInfoText(const ComparableMask& mask) const = 0;

    /// Why two masks do not have the same size (a message that gives both sizes).
    virtual QString sizeProblem(const ComparableMask& first,
                                const ComparableMask& second) const = 0;

    /// A distance (given in the unit of the spacing) with its unit.
    virtual QString distanceText(double value) const = 0;

    /// A volume (or an area) with its unit, and the number of voxels.
    virtual QString sizeText(double size, std::size_t voxels) const = 0;

    /// A widget shown next to the measures, or nullptr. It is built once, by initialize().
    virtual QWidget* createPreview();

    /// Called when a mask has been loaded (the preview can be updated).
    virtual void masksChanged();

    /// The mask in the slot @p index (0 or 1), or nullptr.
    const ComparableMask* mask(int index) const;

    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;

    /// Lets a mask file be dropped on the group box of each mask.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Slot
    {
        QLabel* nameLabel{nullptr};
        QLabel* infoLabel{nullptr};
        QGroupBox* group{nullptr};
        RecentFilesMenu* recent{nullptr};
        std::optional<ComparableMask> mask;
    };

    /// Asks for a file and reads it in the slot @p index (0 or 1).
    void openMask(int index);

    /// Starts reading the file @p path for the slot @p index (nothing during another reading).
    void loadMask(int index, const QString& path);

    /// The file of loadMask() is read: it goes in its slot, if it fits with the other mask.
    void onMaskRead();

    /// Why the two masks cannot be compared (empty when they can).
    QString incompatibility(const ComparableMask& first, const ComparableMask& second) const;

    void showSlot(int index);
    void updateCompareButton();
    void compute();
    void showResults(const fluvel_ip::MaskComparison& measures, double elapsedSec);
    void showPlaceholders(const QString& mark);

    MaskComparisonConfig config_;

    Slot slots_[2];
    AnimatedPushButton* compareButton_{nullptr};

    QLabel* diceLabel_{nullptr};
    QLabel* jaccardLabel_{nullptr};
    QLabel* size1Label_{nullptr};
    QLabel* size2Label_{nullptr};
    QLabel* hausdorffLabel_{nullptr};
    QLabel* quantileLabel_{nullptr};
    QLabel* meanLabel_{nullptr};
    QLabel* timeLabel_{nullptr};

    // The reading of a mask (see loadMask()): one at a time, one progress dialog for all.
    QFutureWatcher<MaskReadResult> readWatcher_;
    QProgressDialog* readProgress_{nullptr};
    int readingIndex_{-1};
    QString readingPath_;

    QThread* thread_{nullptr};
    std::atomic<bool> cancel_{false};
    quint64 requestId_{0};
};

} // namespace fluvel
