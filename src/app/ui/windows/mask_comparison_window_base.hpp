// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#pragma once

#include "mask_comparison_controller.hpp"

#include <QMainWindow>
#include <QSize>
#include <QString>

#include <cstddef>

class QCloseEvent;
class QEvent;
class QGroupBox;
class QLabel;
class QObject;
class QProgressDialog;
class QShowEvent;
class QWidget;

namespace fluvel
{

class AnimatedPushButton;
class RecentFilesMenu;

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
 * The window is the view: the masks, their reading and the measures belong to its
 * MaskComparisonController, which reads the files and computes the measures in other threads, so
 * the window stays responsive. The window shows what the controller sends and calls it on the
 * actions of the user.
 *
 * This class holds what the windows that compare volumes and images have in common. A derived
 * class gives the texts (see MaskComparisonConfig), the reader of its files and the way to write
 * the numbers, and can add a preview next to the measures.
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
     * @brief How a mask file is read, given to the controller.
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
    };

    /// Connects the signals of the controller to the view.
    void setupController();

    /// Asks for a file and has the controller read it in the slot @p index (0 or 1).
    void openMask(int index);

    /// A reading starts: the progress dialog, shown if it lasts.
    void onLoadingStarted();

    /// Shows the progress of the reading.
    void onLoadingProgress(int done, int total);

    /// A mask is in the slot @p index: shows it and remembers its file.
    void onMaskLoaded(int index, const QString& path);

    /// Tells why the mask read cannot be compared with the other one.
    void onMasksMismatch(const ComparableMask& first, const ComparableMask& second, int readIndex,
                         MaskMismatch reason);

    /// A computation starts or ends: the button and the placeholders.
    void onComparingChanged(bool comparing);

    void showSlot(int index);
    void updateCompareButton();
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

    MaskComparisonController* controller_{nullptr};

    /// The progress of a reading: one dialog, shown again for each reading.
    QProgressDialog* readProgress_{nullptr};

    /// The compare button had the focus when the computation started (see onComparingChanged()).
    bool compareHadFocus_{false};
};

} // namespace fluvel
