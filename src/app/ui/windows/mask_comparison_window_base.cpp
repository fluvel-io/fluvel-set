// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "mask_comparison_window_base.hpp"

#include "animated_push_button.hpp"
#include "file_utils.hpp"
#include "icon_loader.hpp"
#include "recent_files_menu.hpp"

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
#include <QMimeData>
#include <QProgressDialog>
#include <QSettings>
#include <QShowEvent>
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

/// Masks kept in the list of the recent ones (shared by the two slots of the window).
constexpr qsizetype kMaxRecentMasks = 10;

} // namespace

MaskComparisonWindowBase::MaskComparisonWindowBase(QWidget* parent)
    : QMainWindow(parent)
{
}

void MaskComparisonWindowBase::initialize(const MaskComparisonConfig& config)
{
    config_ = config;

    // The reader of the derived window, behind a check that the file can be read at all: the
    // controller only knows the reader it is given.
    MaskReader reader = [read = maskReader()](const QString& path, const MaskReadProgress& progress)
    {
        if (const QString problem = file_utils::readableFileError(path); !problem.isEmpty())
            return MaskReadResult{std::nullopt, problem, false};

        return read(path, progress);
    };

    controller_ = new MaskComparisonController(std::move(reader), this);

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
        openButton->setClickAnimation(ClickAnimation::None);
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
                    controller_->loadMask(index, path);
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
    compareButton_->setClickAnimation(ClickAnimation::None);
    compareButton_->setIcon(il::loadIcon(":/icons/actions/measure-symbolic.svg"));
    compareButton_->setEnabled(false);
    connect(compareButton_, &QPushButton::clicked, controller_, &MaskComparisonController::compare);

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

    setupController();
}

void MaskComparisonWindowBase::setupController()
{
    // One dialog for all the readings: a progress reported during the processing of the events
    // of the dialog (see QProgressDialog::setValue()) never finds it deleted.
    readProgress_ = new QProgressDialog(config_.loadingText, config_.cancelText, 0, 0, this);
    readProgress_->setWindowModality(Qt::WindowModal);
    readProgress_->setMinimumDuration(400);
    readProgress_->reset();

    connect(readProgress_, &QProgressDialog::canceled, controller_,
            &MaskComparisonController::cancelLoading);

    connect(controller_, &MaskComparisonController::loadingStarted, this,
            &MaskComparisonWindowBase::onLoadingStarted);
    connect(controller_, &MaskComparisonController::loadingProgress, this,
            &MaskComparisonWindowBase::onLoadingProgress);
    connect(controller_, &MaskComparisonController::loadingFinished, this,
            [this]
            {
                readProgress_->reset();
                readProgress_->hide();
            });

    connect(controller_, &MaskComparisonController::maskLoaded, this,
            &MaskComparisonWindowBase::onMaskLoaded);
    connect(controller_, &MaskComparisonController::loadFailed, this,
            [this](const QString& message)
            {
                QMessageBox::warning(this, tr("Error"), message);
            });
    connect(controller_, &MaskComparisonController::masksMismatch, this,
            &MaskComparisonWindowBase::onMasksMismatch);

    connect(controller_, &MaskComparisonController::comparingChanged, this,
            &MaskComparisonWindowBase::onComparingChanged);
    connect(controller_, &MaskComparisonController::measuresReady, this,
            &MaskComparisonWindowBase::showResults);
}

// The controller, a child of the window, stops a reading or a computation in progress.
MaskComparisonWindowBase::~MaskComparisonWindowBase() = default;

QWidget* MaskComparisonWindowBase::createPreview()
{
    return nullptr;
}

void MaskComparisonWindowBase::masksChanged()
{
}

const ComparableMask* MaskComparisonWindowBase::mask(int index) const
{
    return controller_->mask(index);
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
                               controller_->loadMask(index, path);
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

    controller_->loadMask(index, path);
}

void MaskComparisonWindowBase::onLoadingStarted()
{
    // Shown only if the reading lasts: a busy bar until the first step.
    readProgress_->reset();
    readProgress_->setRange(0, 0);
    readProgress_->setValue(0);
}

void MaskComparisonWindowBase::onLoadingProgress(int done, int total)
{
    if (readProgress_->wasCanceled())
        return;

    readProgress_->setRange(0, total);
    readProgress_->setValue(done);
}

void MaskComparisonWindowBase::onMaskLoaded(int index, const QString& path)
{
    // The measures shown were those of the previous masks.
    showPlaceholders(QStringLiteral("--"));

    showSlot(index);
    updateCompareButton();
    masksChanged();

    slots_[index].recent->add(path);
}

void MaskComparisonWindowBase::onMasksMismatch(const ComparableMask& first,
                                               const ComparableMask& second, int readIndex,
                                               MaskMismatch reason)
{
    QString problem;

    switch (reason)
    {
        case MaskMismatch::Size:
            problem = sizeProblem(first, second);
            break;
        case MaskMismatch::Spacing:
            problem = tr("The masks must have the same voxel spacing.");
            break;
        case MaskMismatch::Orientation:
            problem = tr("The masks must have the same orientation.");
            break;
        case MaskMismatch::Origin:
            problem = tr("The masks do not start at the same position in space.");
            break;
        case MaskMismatch::None:
            return;
    }

    const QString& name = readIndex == 0 ? first.name : second.name;

    QMessageBox::warning(this, tr("The masks do not match"),
                         tr("%1 cannot be compared with the other mask:\n%2").arg(name, problem));
}

void MaskComparisonWindowBase::showSlot(int index)
{
    Slot& slot = slots_[index];
    const ComparableMask* shown = controller_->mask(index);

    if (!shown)
    {
        slot.nameLabel->setText(tr("No file. Drop one here or click Open..."));
        slot.infoLabel->clear();
        return;
    }

    slot.nameLabel->setText(shown->name);
    slot.infoLabel->setText(slotInfoText(*shown));
}

void MaskComparisonWindowBase::updateCompareButton()
{
    compareButton_->setEnabled(controller_->canCompare());
}

void MaskComparisonWindowBase::showPlaceholders(const QString& mark)
{
    for (QLabel* label : {diceLabel_, jaccardLabel_, size1Label_, size2Label_, hausdorffLabel_,
                          quantileLabel_, meanLabel_, timeLabel_})
        label->setText(mark);
}

void MaskComparisonWindowBase::onComparingChanged(bool comparing)
{
    if (comparing)
    {
        showPlaceholders(QStringLiteral("..."));
        compareButton_->setText(tr("Computing..."));

        // A disabled button gives its focus to the next widget of the window (here the first
        // button to open a mask, which would be highlighted): the focus is taken back when the
        // button is enabled again.
        compareHadFocus_ = compareButton_->hasFocus();

        compareButton_->setEnabled(false);

        if (compareHadFocus_)
        {
            if (QWidget* focused = QApplication::focusWidget())
                focused->clearFocus();
        }

        return;
    }

    compareButton_->setText(tr("Compare"));
    updateCompareButton();

    if (compareHadFocus_ && compareButton_->isEnabled() && !QApplication::focusWidget())
        compareButton_->setFocus();

    compareHadFocus_ = false;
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
