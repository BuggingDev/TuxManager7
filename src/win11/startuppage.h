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

#ifndef WIN11_STARTUPPAGE_H
#define WIN11_STARTUPPAGE_H

#include <QList>
#include <QString>
#include <QWidget>

class QFileSystemWatcher;
class QLabel;
class QTimer;
class QTreeWidget;

namespace Win11
{
    class ListTree;
    class TotalsHeader;

    //! The Startup apps page of Windows 11 for the XDG autostart entries
    //! (~/.config/autostart and /etc/xdg/autostart) of this desktop.
    //! Disable writes Hidden=true to the user's copy of the entry, as the
    //! desktop's own autostart settings do.
    class StartupPage : public QWidget
    {
        Q_OBJECT

        public:
            enum Column { ColName = 0, ColCommand, ColStatus, ColImpact, ColCount };

            explicit StartupPage(QWidget *parent = nullptr);
            void SetActive(bool active);
            void RefreshNow();
            void SetFilterText(const QString &text);
            bool HasSelection() const;
            bool SelectedEnabled() const;
            void SetSelectedEnabled(bool enabled);
            void OpenFileLocation() const;
            void ShowProperties() const;
            void SaveSettings() const;

        signals:
            void selectionChanged();

        private:
            struct Entry
            {
                QString File;      ///< file name, e.g. org.kde.yakuake.desktop
                QString Path;      ///< the file in use (the user's copy wins)
                QString Name;
                QString Command;
                QString Icon;
                bool    Enabled { true };
            };

            void reload();
            void applyFilter();
            int selectedIndex() const;
            QString userDirectory() const;
            QStringList directories() const;
            bool readEntry(const QString &path, Entry &entry) const;
            bool writeEnabled(const Entry &entry, bool enabled, QString *error) const;

            QLabel             *m_coverage;
            ListTree           *m_tree;
            TotalsHeader       *m_header;
            QFileSystemWatcher *m_watcher;
            QTimer             *m_reloadTimer;
            QList<Entry>        m_entries;
            QString             m_filter;
            bool                m_active { false };
    };
}

#endif // WIN11_STARTUPPAGE_H
