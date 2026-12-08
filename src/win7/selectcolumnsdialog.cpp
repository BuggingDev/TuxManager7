/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
 * Windows 7 edition: Copyright (C) 2026 BuggingDev
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "selectcolumnsdialog.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

using namespace Win7;

SelectColumnsDialog::SelectColumnsDialog(const QString &title, const QString &text, const QList<Column> &columns,
                                         QHeaderView *header, QWidget *parent)
    : QDialog(parent), m_columns(columns), m_header(header)
{
    this->setWindowTitle(title);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(11, 11, 11, 11);
    layout->setSpacing(8);

    auto *label = new QLabel(text, this);
    label->setWordWrap(true);
    layout->addWidget(label);

    this->m_list = new QListWidget(this);
    for (const Column &c : columns)
    {
        auto *item = new QListWidgetItem(c.Label, this->m_list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(header->isSectionHidden(c.Section) ? Qt::Unchecked : Qt::Checked);
    }
    layout->addWidget(this->m_list, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() { this->apply(); this->accept(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    this->resize(300, 360);
}

void SelectColumnsDialog::apply()
{
    for (int i = 0; i < this->m_columns.size(); ++i)
    {
        const bool visible = this->m_list->item(i)->checkState() == Qt::Checked;
        this->m_header->setSectionHidden(this->m_columns.at(i).Section, !visible);
    }
}

bool SelectColumnsDialog::Run(const QString &title, const QString &text, const QList<Column> &columns,
                              QHeaderView *header, QWidget *parent)
{
    SelectColumnsDialog dialog(title, text, columns, header, parent);
    return dialog.exec() == QDialog::Accepted;
}
