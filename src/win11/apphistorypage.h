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

#ifndef WIN11_APPHISTORYPAGE_H
#define WIN11_APPHISTORYPAGE_H

#include "../os/process.h"
#include "../os/processrefreshservice.h"

#include <QDateTime>
#include <QHash>
#include <QPair>
#include <QMap>
#include <QElapsedTimer>
#include <QWidget>

class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace OS
{
    class AppRegistry;
}

namespace Win11
{
    class HistoryNote;
    class ListTree;
    class TotalsHeader;

    //! Per-user daily totals from snapshots observed by Task Manager.
    class AppHistoryPage : public QWidget
    {
        Q_OBJECT

        public:
            enum Column { ColName = 0, ColCpuTime, ColDiskRead, ColDiskWritten, ColCount };

            AppHistoryPage(OS::ProcessRefreshService *service, OS::AppRegistry *registry, QWidget *parent = nullptr);
            ~AppHistoryPage() override;
            void SetActive(bool active);
            void SetInterval(int ms);
            void RefreshNow();
            void SetFilterText(const QString &text);
            void SaveSettings();
            //! Counting starts again from now, for the apps that run.
            void DeleteHistory();

        private:
            void startRefresh(bool force = false);
            void onSnapshot(int consumer, quint64 token, const QList<OS::Process> &processes, int totalTasks, qlonglong totalThreads);
            void rebuild(const QList<OS::Process> &processes);
            void applyFilter();
            void updateCaption();

            void loadUsage();
            void saveUsage();
            void pruneUsage();
            struct Usage
            {
                QString Name;
                QString Icon;
                quint64 Ticks { 0 };
                double Read { 0 };
                double Written { 0 };
            };
            QMap<QDate, QHash<QString, Usage>> m_days;
            int m_retention { 30 };
            QElapsedTimer m_flush;
            bool m_saveFailed { false };
            bool m_dirty { false };
            bool m_initialized { false };
            // Previous counters for the same live process.
            struct Used
            {
                quint64 Ticks { 0 };
                quint64 Read { 0 };
                quint64 Written { 0 };
                bool HasIO { false };
            };
            //! A process: its PID and start time
            using ProcessKey = QPair<qint64, quint64>;

            OS::ProcessRefreshService *m_service;
            OS::AppRegistry           *m_registry;
            HistoryNote               *m_note;
            ListTree                  *m_tree;
            TotalsHeader              *m_header;
            QTimer                    *m_timer;
            QHash<QString, QTreeWidgetItem *> m_items;
            QHash<ProcessKey, Used>    m_baseline;
            QDateTime                  m_since;
            QString                    m_filter;
            quint64                    m_token { 0 };
            bool                       m_active { false };
            bool                       m_inFlight { false };
            bool                       m_deletePending { false };
    };
}

#endif // WIN11_APPHISTORYPAGE_H
