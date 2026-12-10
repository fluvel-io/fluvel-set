// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_window_base.hpp"

#include "animated_push_button.hpp"
#include "elapsed_timer.hpp"
#include "file_utils.hpp"
#include "icon_loader.hpp"
#include "recent_files_menu.hpp"
#include "run_in_pool.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDropEvent>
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
#include <QMimeData>
#include <QProgressDialog>
#include <QPromise>
#include <QSettings>
#include <QShowEvent>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <utility>

namespace fluvel
{

namespace
{

constexpr double kQuantile = 0.95;

/// Masks kept in the list of the recent ones (shared by the two slots of the window).
constexpr qsizetype kMaxRecentMasks = 10;

bool nearlyEqual(double a, double b)
{
    return std::abs(a - b) <= 1e-3 * std::max(std::abs(a), std::abs(b));
}

} // namespace

MaskComparisonWindowBase::MaskComparisonWindowBase(QWidget* parent)
    : QMainWindow(parent)
{
}

void MaskComparisonWindowBase::initialize(const MaskComparisonConfig& config)
{
    config_ = config;

    setWindowTitle(tr("Compare masks"));

    QSettings settings;

    if (settings.contains(config_.geometryKey))
        restoreGeometry(settings.value(config_.geometryKey).toByteArray());
    else
        resize(config_.defaultSize);

    auto* central = new QWidget(this);
    setCentralWidget(central);

    auto* slotsLayout = new QHBoxLayout;

    for (int index = 0; index < 2; ++index)
    {
        Slot& slot = slots_[index];

        slot.nameLabel = new QLabel(tr("No file. Drop one here or click Open..."), this);
        slot.nameLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        slot.nameLabel->setWordWrap(true);

        slot.infoLabel = new QLabel(this);
        slot.infoLabel->setWordWrap(true);

        auto* openButton = new AnimatedPushButton(tr("Open..."));
        openButton->setIcon(il::loadIcon(QIcon::ThemeIcon::DocumentOpen,
                                         ":/icons/file/document-open-symbolic.svg"));
        openButton->setToolTip(config_.openToolTip);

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

        slot.recent = new RecentFilesMenu(recentMenu, config_.recentKey, kMaxRecentMasks,
                                          tr("Clear recent files"), this);

        // The other slot shares the list and may have changed it.
        connect(recentMenu, &QMenu::aboutToShow, this,
                [this, index, emptyAct]
                {
                    slots_[index].recent->refresh();
                    emptyAct->setVisible(
                        QSettings().value(config_.recentKey).toStringList().isEmpty());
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

        // A file can be dropped on the group box (see eventFilter()).
        group->setAcceptDrops(true);
        group->installEventFilter(this);
        slot.group = group;

        slotsLayout->addWidget(group);
    }

    compareButton_ = new AnimatedPushButton(tr("Compare"));
    compareButton_->setIcon(il::loadIcon(":/icons/actions/measure-symbolic.svg"));
    compareButton_->setEnabled(false);
    connect(compareButton_, &QPushButton::clicked, this, &MaskComparisonWindowBase::compute);

    const auto makeLabel = [this](const QString& toolTip)
    {
        auto* label = new QLabel(this);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setToolTip(toolTip);
        return label;
    };

    diceLabel_ = makeLabel(config_.diceToolTip);
    jaccardLabel_ = makeLabel(config_.jaccardToolTip);
    size1Label_ = makeLabel(config_.size1ToolTip);
    size2Label_ = makeLabel(config_.size2ToolTip);
    hausdorffLabel_ = makeLabel(config_.hausdorffToolTip);
    quantileLabel_ = makeLabel(config_.quantileToolTip);
    meanLabel_ = makeLabel(config_.meanToolTip);
    timeLabel_ = makeLabel(tr("Duration of the computation."));

    auto* overlapLayout = new QFormLayout;
    overlapLayout->addRow(tr("Dice coefficient:"), diceLabel_);
    overlapLayout->addRow(tr("Jaccard index:"), jaccardLabel_);
    overlapLayout->addRow(config_.size1Label, size1Label_);
    overlapLayout->addRow(config_.size2Label, size2Label_);

    auto* overlapGroup = new QGroupBox(tr("Overlap"), this);
    overlapGroup->setLayout(overlapLayout);

    auto* distanceLayout = new QFormLayout;
    distanceLayout->addRow(tr("Hausdorff distance:"), hausdorffLabel_);
    distanceLayout->addRow(tr("Hausdorff distance (95 %):"), quantileLabel_);
    distanceLayout->addRow(config_.meanLabel, meanLabel_);
    distanceLayout->addRow(tr("Time:"), timeLabel_);

    auto* distanceGroup = new QGroupBox(config_.distanceGroupTitle, this);
    distanceGroup->setLayout(distanceLayout);

    auto* measuresWidget = new QWidget(this);
    auto* measuresLayout = new QVBoxLayout(measuresWidget);
    measuresLayout->setContentsMargins(0, 0, 0, 0);
    measuresLayout->addWidget(overlapGroup);
    measuresLayout->addWidget(distanceGroup);

    auto* lowerLayout = new QHBoxLayout;
    lowerLayout->addWidget(measuresWidget);

    if (QWidget* preview = createPreview())
        lowerLayout->addWidget(preview, 1);

    auto* layout = new QVBoxLayout(central);
    layout->addLayout(slotsLayout);
    layout->addWidget(compareButton_);
    layout->addLayout(lowerLayout);

    // Keep the room of long values: the column of the measures, and so the preview next to it,
    // does not change its width when the results replace the placeholders.
    const QString longSize = sizeText(99999999.99, 99999999);
    const QString longDistance = distanceText(99999.99);

    diceLabel_->setText(QStringLiteral("100.00 %"));
    jaccardLabel_->setText(QStringLiteral("100.00 %"));
    size1Label_->setText(longSize);
    size2Label_->setText(longSize);
    hausdorffLabel_->setText(longDistance);
    quantileLabel_->setText(longDistance);
    meanLabel_->setText(longDistance);
    timeLabel_->setText(tr("%1 s").arg(QStringLiteral("9999.99")));

    measuresWidget->setMinimumWidth(measuresWidget->sizeHint().width());

    showPlaceholders(QStringLiteral("--"));
    showSlot(0);
    showSlot(1);
}

MaskComparisonWindowBase::~MaskComparisonWindowBase()
{
    // A reading in progress stops at its next step; its thread does not use the window.
    readWatcher_.cancel();

    cancel_ = true;

    if (thread_)
        thread_->wait();
}

QWidget* MaskComparisonWindowBase::createPreview()
{
    return nullptr;
}

void MaskComparisonWindowBase::masksChanged()
{
}

const ComparableMask* MaskComparisonWindowBase::mask(int index) const
{
    const auto& mask = slots_[index].mask;

    return mask ? &*mask : nullptr;
}

void MaskComparisonWindowBase::closeEvent(QCloseEvent* event)
{
    QSettings().setValue(config_.geometryKey, saveGeometry());

    QMainWindow::closeEvent(event);
}

void MaskComparisonWindowBase::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);

    il::applyWindowIcon(this);
}

bool MaskComparisonWindowBase::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type type = event->type();

    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop)
        return QMainWindow::eventFilter(watched, event);

    int index = -1;

    for (int i = 0; i < 2; ++i)
    {
        if (watched == slots_[i].group)
            index = i;
    }

    if (index < 0)
        return QMainWindow::eventFilter(watched, event);

    auto* dropEvent = static_cast<QDropEvent*>(event);

    // One local file only.
    const QList<QUrl> urls = dropEvent->mimeData()->urls();
    const bool accepted = urls.size() == 1 && urls.first().isLocalFile() &&
                          QFileInfo(urls.first().toLocalFile()).isFile();

    if (!accepted)
    {
        dropEvent->ignore();
        return true;
    }

    dropEvent->acceptProposedAction();

    if (type == QEvent::Drop)
    {
        const QString path = urls.first().toLocalFile();

        // The loading may show a dialog: leave the drop first, so that the file manager is not
        // kept waiting.
        QTimer::singleShot(0, this,
                           [this, index, path]
                           {
                               loadMask(index, path);
                           });
    }

    return true;
}

void MaskComparisonWindowBase::openMask(int index)
{
    QSettings settings;
    const QString start = settings.value(config_.directoryKey, QDir::homePath()).toString();

    const QString path = QFileDialog::getOpenFileName(this, tr("Open mask %1").arg(index + 1),
                                                      start, config_.fileFilter);

    if (path.isEmpty())
        return;

    settings.setValue(config_.directoryKey, QFileInfo(path).absolutePath());

    loadMask(index, path);
}

void MaskComparisonWindowBase::loadMask(int index, const QString& path)
{
    if (readingIndex_ >= 0)
        return;

    if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
    {
        QMessageBox::warning(this, tr("Error"), problem);
        return;
    }

    readingIndex_ = index;
    readingPath_ = path;

    // One dialog for all the readings: a progress reported during the processing of the events
    // of the dialog (see QProgressDialog::setValue()) never finds it deleted.
    if (!readProgress_)
    {
        readProgress_ = new QProgressDialog(config_.loadingText, config_.cancelText, 0, 0, this);
        readProgress_->setWindowModality(Qt::WindowModal);
        readProgress_->setMinimumDuration(400);

        connect(readProgress_, &QProgressDialog::canceled, &readWatcher_,
                &QFutureWatcherBase::cancel);

        connect(&readWatcher_, &QFutureWatcherBase::progressValueChanged, this,
                [this](int done)
                {
                    if (readProgress_->wasCanceled())
                        return;

                    readProgress_->setRange(0, readWatcher_.progressMaximum());
                    readProgress_->setValue(done);
                });

        connect(&readWatcher_, &QFutureWatcherBase::finished, this,
                &MaskComparisonWindowBase::onMaskRead);
    }

    // Shown only if the reading lasts: a busy bar until the first step.
    readProgress_->reset();
    readProgress_->setRange(0, 0);
    readProgress_->setValue(0);

    readWatcher_.setFuture(runInPool<MaskReadResult>(
        [reader = maskReader(), path](QPromise<MaskReadResult>& promise)
        {
            const MaskReadProgress progress = [&promise](int done, int total)
            {
                promise.setProgressRange(0, total);
                promise.setProgressValue(done);

                return !promise.isCanceled();
            };

            promise.addResult(reader(path, progress));
        }));
}

void MaskComparisonWindowBase::onMaskRead()
{
    const int index = std::exchange(readingIndex_, -1);
    const QString path = std::exchange(readingPath_, {});

    readProgress_->reset();
    readProgress_->hide();

    const QFuture<MaskReadResult> future = readWatcher_.future();

    // Cancelled: the result, if any, is not wanted.
    if (index < 0 || future.isCanceled() || future.resultCount() == 0)
        return;

    MaskReadResult result = future.result();

    if (result.cancelled)
        return;

    if (!result.mask)
    {
        QMessageBox::warning(this, tr("Error"), result.error);
        return;
    }

    ComparableMask loaded = std::move(*result.mask);

    const Slot& other = slots_[1 - index];

    if (other.mask)
    {
        const QString problem = index == 0 ? incompatibility(loaded, *other.mask)
                                           : incompatibility(*other.mask, loaded);

        if (!problem.isEmpty())
        {
            QMessageBox::warning(
                this, tr("The masks do not match"),
                tr("%1 cannot be compared with the other mask:\n%2").arg(loaded.name, problem));
            return;
        }
    }

    slots_[index].mask = std::move(loaded);

    // The measures shown were those of the previous masks.
    ++requestId_;
    showPlaceholders(QStringLiteral("--"));

    showSlot(index);
    updateCompareButton();
    masksChanged();

    slots_[index].recent->add(path);
}

QString MaskComparisonWindowBase::incompatibility(const ComparableMask& first,
                                                  const ComparableMask& second) const
{
    if (first.width != second.width || first.height != second.height || first.depth != second.depth)
    {
        return sizeProblem(first, second);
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

void MaskComparisonWindowBase::showSlot(int index)
{
    Slot& slot = slots_[index];

    if (!slot.mask)
    {
        slot.nameLabel->setText(tr("No file. Drop one here or click Open..."));
        slot.infoLabel->clear();
        return;
    }

    slot.nameLabel->setText(slot.mask->name);
    slot.infoLabel->setText(slotInfoText(*slot.mask));
}

void MaskComparisonWindowBase::updateCompareButton()
{
    compareButton_->setEnabled(slots_[0].mask && slots_[1].mask && !thread_);
}

void MaskComparisonWindowBase::showPlaceholders(const QString& mark)
{
    for (QLabel* label : {diceLabel_, jaccardLabel_, size1Label_, size2Label_, hausdorffLabel_,
                          quantileLabel_, meanLabel_, timeLabel_})
        label->setText(mark);
}

void MaskComparisonWindowBase::compute()
{
    const auto& firstMask = slots_[0].mask;
    const auto& secondMask = slots_[1].mask;

    if (!firstMask || !secondMask || thread_)
        return;

    const ComparableMask first = *firstMask;
    const ComparableMask second = *secondMask;

    const quint64 id = ++requestId_;

    showPlaceholders(QStringLiteral("..."));
    compareButton_->setText(tr("Computing..."));

    // A disabled button gives its focus to the next widget of the window (here the first button
    // to open a mask, which would be highlighted): the focus is taken back when the button is
    // enabled again.
    const bool hadFocus = compareButton_->hasFocus();

    compareButton_->setEnabled(false);

    if (hadFocus)
    {
        if (QWidget* focused = QApplication::focusWidget())
            focused->clearFocus();
    }

    cancel_ = false;

    thread_ = QThread::create(
        [this, first, second, id]
        {
            fluvel_ip::ElapsedTimer timer;
            timer.start();

            const auto result =
                fluvel_ip::compareMasks(first.voxels->data(), second.voxels->data(), first.width,
                                        first.height, first.depth, first.spacing, kQuantile,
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
            [this, hadFocus]
            {
                thread_->deleteLater();
                thread_ = nullptr;

                compareButton_->setText(tr("Compare"));
                updateCompareButton();

                if (hadFocus && compareButton_->isEnabled() && !QApplication::focusWidget())
                    compareButton_->setFocus();
            });

    thread_->start();
}

void MaskComparisonWindowBase::showResults(const fluvel_ip::MaskComparison& m, double elapsedSec)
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
    size1Label_->setText(sizeText(m.volumeA, m.voxelsA));
    size2Label_->setText(sizeText(m.volumeB, m.voxelsB));
    hausdorffLabel_->setText(distance(m.hausdorff));
    quantileLabel_->setText(distance(m.hausdorffQuantile));
    meanLabel_->setText(distance(m.meanSurfaceDistance));
    timeLabel_->setText(tr("%1 s").arg(QString::number(elapsedSec, 'f', 2)));
}

} // namespace fluvel
