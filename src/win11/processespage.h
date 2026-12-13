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

#ifndef WIN11_PROCESSESPAGE_H
#define WIN11_PROCESSESPAGE_H

#include "../os/process.h"
#include "../os/processrefreshservice.h"

#include <QHash>
#include <QIcon>
#include <QList>
#include <QSet>
#include <QStringList>
#include <QWidget>

class QAction;
class QMenu;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace OS
{
    class AppRegistry;
}

namespace Win11
{
    class ListTree;
    class TotalsHeader;

    //! The Processes page of Windows 11: Apps (processes with a window),
    //! Background processes and System processes, each application with its
    //! processes under it, and a heat map in the CPU, Memory and Disk columns.
    class ProcessesPage : public QWidget
    {
        Q_OBJECT

        public:
            enum Column { ColName = 0, ColStatus, ColCpu, ColMemory, ColDisk, ColType, ColPid, ColProcessName,
                          ColCommandLine, ColTcp, ColGpu, ColCount };
            //! Processes, or the Users page: each user with the sums of
            //! their processes, and their processes by name under them [TM11].
            enum Mode { ModeProcesses = 0, ModeUsers };

            ProcessesPage(OS::ProcessRefreshService *service, OS::AppRegistry *registry, QWidget *parent = nullptr,
                          Mode mode = ModeProcesses);
            void SetActive(bool active);
            void SetInterval(int ms);
            void RefreshNow();
            //! The search box: name, process name, PID or command line.
            void SetFilterText(const QString &text);
            //! "View" in the command bar.
            QMenu *ViewMenu() const { return this->m_viewMenu; }
            bool CanEndTask() const;
            //! Users page: Disconnect locks the selected user's sessions.
            bool CanDisconnect() const;
            void Disconnect();
            //! Users page: "Manage user accounts" opens the desktop's user settings.
            static bool CanManageAccounts();
            static void ManageAccounts();
            bool CanUseEfficiencyMode() const;
            bool EfficiencyModeOn() const;
            void EndTask();
            void ToggleEfficiencyMode();
            void SaveSettings() const;

        signals:
            void selectionChanged();
            void goToDetailsRequested(pid_t pid);
            //! Switch to brought a window to the front (Minimize on use).
            void switchedTo();

        private:
            void startRefresh(bool force = false);
            OS::ProcessRefreshService::Consumer consumer() const;
            void onSnapshot(int consumer, quint64 token, const QList<OS::Process> &processes, int totalTasks, qlonglong totalThreads);
            void rebuild();
            void applyFilter();
            void updateTotals();
            void setGroupByType(bool on);
            void expandAll(bool expand);
            void showContextMenu(const QPoint &pos);
            void showHeaderMenu(const QPoint &pos);
            QTreeWidgetItem *ensureItem(const QString &key, QTreeWidgetItem *parent, int kind);
            QTreeWidgetItem *selectedItem() const;
            QList<pid_t> pidsOf(const QTreeWidgetItem *item) const;
            //! A user's account picture (AccountsService, ~/.face), or the theme's user icon.
            QIcon userIcon(uid_t uid, const QString &name);
            void clearItems();

            OS::ProcessRefreshService *m_service;
            Mode                       m_mode;
            OS::AppRegistry           *m_registry;
            ListTree                  *m_tree;
            TotalsHeader              *m_header;
            QTimer                    *m_timer;
            QMenu                     *m_viewMenu;
            QAction                   *m_groupAction;
            QHash<QString, QTreeWidgetItem *> m_items;
            QHash<uid_t, QIcon>        m_userIcons;
            QList<OS::Process>         m_snapshot;
            QSet<qint64>               m_windowPids;
            QString                    m_filter;
            quint64                    m_token { 0 };
            quint64                    m_generation { 0 };   ///< rebuild that last touched a row
            int                        m_snapshotsWithoutWindows { 0 };
            bool                       m_kwin { false };
            bool                       m_active { false };
            bool                       m_inFlight { false };
            bool                       m_pending { false };
            bool                       m_menuOpen { false };
            bool                       m_windowPidsKnown { false };
            bool                       m_groupByType { true };
    };
}

#endif // WIN11_PROCESSESPAGE_H
