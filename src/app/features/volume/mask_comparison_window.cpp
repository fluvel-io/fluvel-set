// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_window.hpp"

#include "animated_push_button.hpp"
#include "any_volume.hpp"
#include "elapsed_timer.hpp"
#include "file_utils.hpp"
#include "icon_loader.hpp"
#include "recent_files_menu.hpp"
#include "volume_loader.hpp"

#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMetaObject>
#include <QProgressDialog>
#include <QSettings>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <cmath>
#include <utility>

namespace fluvel
{

namespace
{

constexpr double kQuantile = 0.95;

/// Masks kept in the list of the recent ones (shared by the two slots of the window).
constexpr qsizetype kMaxRecentMasks = 10;

/// Copies the voxels of a volume as a mask: 1 for a voxel that is not 0, else 0.
std::vector<std::uint8_t> binarize(const AnyVolume& volume, std::size_t& inside)
{
    inside = 0;

    return volume.visit(
        [&inside](const auto& owner)
        {
            const auto view = owner.view();

            std::vector<std::uint8_t> voxels(static_cast<std::size_t>(view.width()) *
                                             view.height() * view.depth());

            std::size_t out = 0;

            for (int z = 0; z < view.depth(); ++z)
                for (int y = 0; y < view.height(); ++y)
                {
                    const auto* row = view.data() + z * view.sliceStride() + y * view.rowStride();

                    for (int x = 0; x < view.width(); ++x, ++out)
                    {
                        const bool set = row[x] != 0;
                        voxels[out] = set ? 1 : 0;
                        inside += set;
                    }
                }

            return voxels;
        });
}

bool nearlyEqual(double a, double b)
{
    return std::abs(a - b) <= 1e-3 * std::max(std::abs(a), std::abs(b));
}

} // namespace

MaskComparisonWindow::MaskComparisonWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Compare masks"));

    QSettings settings;

    if (settings.contains("ui_geometry/mask_comparison_window"))
        restoreGeometry(settings.value("ui_geometry/mask_comparison_window").toByteArray());
    else
        resize(720, 520);

    auto* central = new QWidget(this);
    setCentralWidget(central);

    auto* slotsLayout = new QHBoxLayout;

    for (int index = 0; index < 2; ++index)
    {
        Slot& slot = slots_[index];

        slot.nameLabel = new QLabel(tr("No file"), this);
        slot.nameLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        slot.nameLabel->setWordWrap(true);

        slot.infoLabel = new QLabel(this);
        slot.infoLabel->setWordWrap(true);

        auto* openButton = new AnimatedPushButton(tr("Open..."));
        openButton->setIcon(il::loadIcon(QIcon::ThemeIcon::DocumentOpen,
                                         ":/icons/file/document-open-symbolic.svg"));
        openButton->setToolTip(
            tr("Open a NRRD, MetaImage or NIfTI file. A voxel is inside the mask when its value "
               "is not 0."));

        connect(openButton, &QPushButton::clicked, this,
                [this, index]
                {
                    openMask(index);
                });

        // Next to the button: the masks already opened in this window.
        auto* recentButton = new QToolButton(this);
        recentButton->setIcon(il::loadIcon(QIcon::ThemeIcon::DocumentOpenRecent,
                                           ":/icons/file/document-open-recent-symbolic.svg"));
        recentButton->setToolTip(tr("Recent masks"));
        recentButton->setPopupMode(QToolButton::InstantPopup);

        auto* recentMenu = new QMenu(recentButton);
        recentButton->setMenu(recentMenu);

        // Shown only while the list is empty.
        QAction* emptyAct = recentMenu->addAction(tr("No recent mask"));
        emptyAct->setEnabled(false);

        slot.recent = new RecentFilesMenu(recentMenu, "history/recent_masks", kMaxRecentMasks,
                                          tr("Clear recent files"), this);

        // The other slot shares the list and may have changed it.
        connect(recentMenu, &QMenu::aboutToShow, this,
                [this, index, emptyAct]
                {
                    slots_[index].recent->refresh();
                    emptyAct->setVisible(
                        QSettings().value("history/recent_masks").toStringList().isEmpty());
                });

        connect(slot.recent, &RecentFilesMenu::entryChosen, this,
                [this, index](const QString& path)
                {
                    loadMask(index, path);
                });

        auto* openRow = new QHBoxLayout;
        openRow->addWidget(openButton, 1);
        openRow->addWidget(recentButton);

        auto* layout = new QVBoxLayout;
        layout->addLayout(openRow);
        layout->addWidget(slot.nameLabel);
        layout->addWidget(slot.infoLabel);
        layout->addStretch();

        auto* group = new QGroupBox(tr("Mask %1").arg(index + 1), this);
        group->setLayout(layout);

        slotsLayout->addWidget(group);
    }

    compareButton_ = new AnimatedPushButton(tr("Compare"));
    compareButton_->setEnabled(false);
    connect(compareButton_, &QPushButton::clicked, this, &MaskComparisonWindow::compute);

    const auto makeLabel = [this](const QString& toolTip)
    {
        auto* label = new QLabel(this);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setToolTip(toolTip);
        return label;
    };

    diceLabel_ = makeLabel(tr("Twice the common voxels divided by the voxels of both masks "
                              "(1 = identical masks, 0 = nothing in common)."));
    jaccardLabel_ = makeLabel(tr("Common voxels divided by the voxels of at least one mask."));
    volume1Label_ = makeLabel(tr("Volume of the first mask."));
    volume2Label_ = makeLabel(tr("Volume of the second mask."));
    hausdorffLabel_ = makeLabel(tr("Largest distance from a point of the surface of a mask to "
                                   "the surface of the other one, in both directions."));
    quantileLabel_ =
        makeLabel(tr("The distance under which 95 % of the points of a surface are from the "
                     "other surface, in the worse direction: less sensitive to isolated points "
                     "than the Hausdorff distance."));
    meanLabel_ = makeLabel(tr("Mean distance between the surfaces, in both directions."));
    timeLabel_ = makeLabel(tr("Duration of the computation."));

    auto* overlapLayout = new QFormLayout;
    overlapLayout->addRow(tr("Dice coefficient:"), diceLabel_);
    overlapLayout->addRow(tr("Jaccard index:"), jaccardLabel_);
    overlapLayout->addRow(tr("Volume of mask 1:"), volume1Label_);
    overlapLayout->addRow(tr("Volume of mask 2:"), volume2Label_);

    auto* overlapGroup = new QGroupBox(tr("Overlap"), this);
    overlapGroup->setLayout(overlapLayout);

    auto* distanceLayout = new QFormLayout;
    distanceLayout->addRow(tr("Hausdorff distance:"), hausdorffLabel_);
    distanceLayout->addRow(tr("Hausdorff distance (95 %):"), quantileLabel_);
    distanceLayout->addRow(tr("Mean surface distance:"), meanLabel_);
    distanceLayout->addRow(tr("Time:"), timeLabel_);

    auto* distanceGroup = new QGroupBox(tr("Distance between the surfaces"), this);
    distanceGroup->setLayout(distanceLayout);

    auto* layout = new QVBoxLayout(central);
    layout->addLayout(slotsLayout);
    layout->addWidget(compareButton_);
    layout->addWidget(overlapGroup);
    layout->addWidget(distanceGroup);

    showPlaceholders(QStringLiteral("--"));
    showSlot(0);
    showSlot(1);
}

MaskComparisonWindow::~MaskComparisonWindow()
{
    cancel_ = true;

    if (thread_)
        thread_->wait();
}

void MaskComparisonWindow::closeEvent(QCloseEvent* event)
{
    QSettings().setValue("ui_geometry/mask_comparison_window", saveGeometry());

    QMainWindow::closeEvent(event);
}

void MaskComparisonWindow::openMask(int index)
{
    QSettings settings;
    const QString start =
        settings.value("history/last_volume_directory", QDir::homePath()).toString();

    const QString filter = tr("Volumes: NRRD, MetaImage, NIfTI "
                              "(*.nrrd *.nhdr *.mha *.mhd *.nii *.nii.gz);;All files (*)");

    const QString path =
        QFileDialog::getOpenFileName(this, tr("Open mask %1").arg(index + 1), start, filter);

    if (path.isEmpty())
        return;

    settings.setValue("history/last_volume_directory", QFileInfo(path).absolutePath());

    loadMask(index, path);
}

bool MaskComparisonWindow::loadMask(int index, const QString& path)
{
    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), problem);
        return false;
    }

    QProgressDialog progress(tr("Loading the mask..."), tr("Cancel"), 0, 100, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(400);

    const auto result = volume_loader::loadVolumeFile(
        path,
        [&progress](int done, int total)
        {
            progress.setMaximum(total);
            progress.setValue(done);

            return !progress.wasCanceled();
        });

    progress.close();

    if (result.cancelled)
        return false;

    if (!result.ok())
    {
        QMessageBox::warning(this, tr("Error"), result.error);
        return false;
    }

    const AnyVolume& volume = *result.volume;

    Mask mask;
    mask.name = QFileInfo(path).fileName();
    mask.width = volume.width();
    mask.height = volume.height();
    mask.depth = volume.depth();
    mask.spacing = volume.spacing();
    mask.orientation = {volume.orientation().xToRight, volume.orientation().yToAnterior,
                        volume.orientation().zToSuperior};
    mask.origin = result.origin;
    mask.voxels = std::make_shared<const std::vector<std::uint8_t>>(
        binarize(volume, mask.inside));

    const Slot& other = slots_[1 - index];

    if (other.mask)
    {
        const QString problem = index == 0 ? incompatibility(mask, *other.mask)
                                           : incompatibility(*other.mask, mask);

        if (!problem.isEmpty())
        {
            QMessageBox::warning(
                this, tr("The masks do not match"),
                tr("%1 cannot be compared with the other mask:\n%2").arg(mask.name, problem));
            return false;
        }
    }

    slots_[index].mask = std::move(mask);

    // The measures shown were those of the previous masks.
    ++requestId_;
    showPlaceholders(QStringLiteral("--"));

    showSlot(index);
    updateCompareButton();

    slots_[index].recent->add(path);

    return true;
}

QString MaskComparisonWindow::incompatibility(const Mask& first, const Mask& second)
{
    if (first.width != second.width || first.height != second.height ||
        first.depth != second.depth)
    {
        return tr("The masks must have the same size: %1 x %2 x %3 and %4 x %5 x %6.")
            .arg(first.width)
            .arg(first.height)
            .arg(first.depth)
            .arg(second.width)
            .arg(second.height)
            .arg(second.depth);
    }

    if (!nearlyEqual(first.spacing.x, second.spacing.x) ||
        !nearlyEqual(first.spacing.y, second.spacing.y) ||
        !nearlyEqual(first.spacing.z, second.spacing.z))
    {
        return tr("The masks must have the same voxel spacing.");
    }

    if (first.orientation != second.orientation)
        return tr("The masks must have the same orientation.");

    if (first.origin && second.origin)
    {
        const double tolerance =
            0.5 * std::min({first.spacing.x, first.spacing.y, first.spacing.z});

        for (std::size_t i = 0; i < 3; ++i)
            if (std::abs((*first.origin)[i] - (*second.origin)[i]) > tolerance)
                return tr("The masks do not start at the same position in space.");
    }

    return {};
}

void MaskComparisonWindow::showSlot(int index)
{
    Slot& slot = slots_[index];

    if (!slot.mask)
    {
        slot.nameLabel->setText(tr("No file"));
        slot.infoLabel->clear();
        return;
    }

    const Mask& mask = *slot.mask;

    slot.nameLabel->setText(mask.name);
    slot.infoLabel->setText(tr("%1 x %2 x %3 voxels, %4 voxels inside")
                                .arg(mask.width)
                                .arg(mask.height)
                                .arg(mask.depth)
                                .arg(mask.inside));
}

void MaskComparisonWindow::updateCompareButton()
{
    compareButton_->setEnabled(slots_[0].mask && slots_[1].mask && !thread_);
}

bool MaskComparisonWindow::spacingIsKnown() const
{
    const Slot& slot = slots_[0];

    return slot.mask && !(slot.mask->spacing == fluvel_ip::VoxelSpacing{});
}

QString MaskComparisonWindow::distanceText(double value) const
{
    const QString number = QString::number(value, 'f', 2);

    return spacingIsKnown() ? tr("%1 mm").arg(number) : tr("%1 voxels").arg(number);
}

QString MaskComparisonWindow::volumeText(double volume, std::size_t voxels) const
{
    if (!spacingIsKnown())
        return tr("%1 voxels").arg(voxels);

    return tr("%1 mm³ (%2 voxels)").arg(QString::number(volume, 'f', 1)).arg(voxels);
}

void MaskComparisonWindow::showPlaceholders(const QString& mark)
{
    for (QLabel* label : {diceLabel_, jaccardLabel_, volume1Label_, volume2Label_,
                          hausdorffLabel_, quantileLabel_, meanLabel_, timeLabel_})
        label->setText(mark);
}

void MaskComparisonWindow::compute()
{
    if (!slots_[0].mask || !slots_[1].mask || thread_)
        return;

    const Mask first = *slots_[0].mask;
    const Mask second = *slots_[1].mask;

    const quint64 id = ++requestId_;

    showPlaceholders(QStringLiteral("..."));
    compareButton_->setText(tr("Computing..."));
    compareButton_->setEnabled(false);

    cancel_ = false;

    thread_ = QThread::create(
        [this, first, second, id]
        {
            fluvel_ip::ElapsedTimer timer;
            timer.start();

            const auto result = fluvel_ip::compareMasks(
                first.voxels->data(), second.voxels->data(), first.width, first.height,
                first.depth, first.spacing, kQuantile,
                [this]
                {
                    return !cancel_.load();
                });

            const double elapsed = timer.elapsedSec();

            if (!result.completed)
                return;

            QMetaObject::invokeMethod(
                this,
                [this, measures = result.measures, elapsed, id]
                {
                    if (id == requestId_)
                        showResults(measures, elapsed);
                },
                Qt::QueuedConnection);
        });

    connect(thread_, &QThread::finished, this,
            [this]
            {
                thread_->deleteLater();
                thread_ = nullptr;

                compareButton_->setText(tr("Compare"));
                updateCompareButton();
            });

    thread_->start();
}

void MaskComparisonWindow::showResults(const fluvel_ip::MaskComparison& m, double elapsedSec)
{
    const auto ratio = [](double value)
    {
        return std::isnan(value) ? QStringLiteral("--") : QString::number(value, 'f', 4);
    };

    const auto distance = [this](double value)
    {
        return std::isnan(value) ? QStringLiteral("--") : distanceText(value);
    };

    diceLabel_->setText(ratio(m.dice));
    jaccardLabel_->setText(ratio(m.jaccard));
    volume1Label_->setText(volumeText(m.volumeA, m.voxelsA));
    volume2Label_->setText(volumeText(m.volumeB, m.voxelsB));
    hausdorffLabel_->setText(distance(m.hausdorff));
    quantileLabel_->setText(distance(m.hausdorffQuantile));
    meanLabel_->setText(distance(m.meanSurfaceDistance));
    timeLabel_->setText(tr("%1 s").arg(QString::number(elapsedSec, 'f', 2)));
}

} // namespace fluvel
