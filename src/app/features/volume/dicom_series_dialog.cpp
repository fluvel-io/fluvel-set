// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include "dicom_series_dialog.hpp"

#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace fluvel
{

namespace
{

enum Column
{
    NumberColumn,
    DescriptionColumn,
    ModalityColumn,
    ImagesColumn,
    SizeColumn,
    ColumnCount
};

QTableWidgetItem* makeItem(const QString& text, const dicom_loader::Series& series,
                           Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter)
{
    auto* item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);

    // A series that cannot be opened cannot be selected: its reason is its tooltip.
    if (!series.canOpen())
    {
        item->setFlags(item->flags() & ~(Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        item->setToolTip(series.problem);
    }

    return item;
}

} // namespace

DicomSeriesDialog::DicomSeriesDialog(const std::vector<dicom_loader::Series>& series,
                                     QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Choose a DICOM series"));

    auto* label = new QLabel(tr("This folder holds several series of images. Choose the one to "
                                "open:"),
                             this);
    label->setWordWrap(true);

    table_ = new QTableWidget(static_cast<int>(series.size()), ColumnCount, this);
    table_->setHorizontalHeaderLabels(
        {tr("Series"), tr("Description"), tr("Modality"), tr("Images"), tr("Size")});
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setShowGrid(false);
    table_->horizontalHeader()->setStretchLastSection(false);
    table_->horizontalHeader()->setSectionResizeMode(DescriptionColumn, QHeaderView::Stretch);

    int best = -1;

    for (int row = 0; row < static_cast<int>(series.size()); ++row)
    {
        const dicom_loader::Series& s = series[static_cast<std::size_t>(row)];
        const Qt::Alignment right = Qt::AlignRight | Qt::AlignVCenter;

        table_->setItem(row, NumberColumn,
                        makeItem(s.number > 0 ? QString::number(s.number) : QString(), s, right));
        table_->setItem(row, DescriptionColumn, makeItem(s.description, s));
        table_->setItem(row, ModalityColumn, makeItem(s.modality, s));
        table_->setItem(row, ImagesColumn, makeItem(QString::number(s.imageCount), s, right));
        table_->setItem(row, SizeColumn,
                        makeItem(QStringLiteral("%1 x %2").arg(s.width).arg(s.height), s, right));

        // The series are sorted: the first one that can be opened has the most images.
        if (best < 0 && s.canOpen())
            best = row;
    }

    table_->resizeColumnsToContents();

    if (best >= 0)
        table_->selectRow(best);

    buttons_ = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel, this);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(table_);
    layout->addWidget(buttons_);

    const int rowsShown = std::min(static_cast<int>(series.size()), 10);
    const int rowHeight = table_->verticalHeader()->defaultSectionSize();

    table_->setMinimumHeight(table_->horizontalHeader()->height() + rowHeight * (rowsShown + 1));
    resize(std::max(560, table_->horizontalHeader()->length() + 60), sizeHint().height());

    connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(table_, &QTableWidget::itemSelectionChanged, this, &DicomSeriesDialog::updateButtons);
    connect(table_, &QTableWidget::cellDoubleClicked, this,
            [this]
            {
                if (selectedIndex() >= 0)
                    accept();
            });

    updateButtons();
}

int DicomSeriesDialog::selectedIndex() const
{
    const auto rows = table_->selectionModel()->selectedRows();

    return rows.isEmpty() ? -1 : rows.first().row();
}

void DicomSeriesDialog::updateButtons()
{
    if (auto* open = buttons_->button(QDialogButtonBox::Open))
        open->setEnabled(selectedIndex() >= 0);
}

std::optional<int> DicomSeriesDialog::ask(const std::vector<dicom_loader::Series>& series,
                                          QWidget* parent)
{
    DicomSeriesDialog dialog(series, parent);

    if (dialog.exec() != QDialog::Accepted || dialog.selectedIndex() < 0)
        return std::nullopt;

    return dialog.selectedIndex();
}

} // namespace fluvel
