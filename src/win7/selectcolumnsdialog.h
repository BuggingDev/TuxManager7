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

#ifndef WIN7_SELECTCOLUMNSDIALOG_H
#define WIN7_SELECTCOLUMNSDIALOG_H

#include <QDialog>
#include <QList>

class QHeaderView;
class QListWidget;

namespace Win7
{
    //! View > Select Columns...: a list of check boxes, one per column.
    class SelectColumnsDialog : public QDialog
    {
        Q_OBJECT

        public:
            struct Column
            {
                int     Section;   ///< logical index in the header
                QString Label;     ///< text in the list
            };

            SelectColumnsDialog(const QString &title, const QString &text, const QList<Column> &columns,
                                QHeaderView *header, QWidget *parent = nullptr);

            //! Shows the dialog and applies the choice to the header.
            //! Returns true when the user pressed OK.
            static bool Run(const QString &title, const QString &text, const QList<Column> &columns,
                            QHeaderView *header, QWidget *parent);

        private:
            void apply();

            QList<Column> m_columns;
            QHeaderView  *m_header;
            QListWidget  *m_list;
    };
}

#endif // WIN7_SELECTCOLUMNSDIALOG_H
