/*
 * Tux Manager - Linux system monitor
 * Copyright (C) 2026 Petr Bena <petr@bena.rocks>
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

#ifndef PROCESSESWIDGET_H
#define PROCESSESWIDGET_H

#include "os/processmodel.h"
#include "os/appregistry.h"
#include "os/processtreemodel.h"
#include "os/processfilterproxy.h"
#include "os/processrefreshservice.h"

#include <QModelIndex>
#include <QHeaderView>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QTreeView>
#include <QWidget>

#include <functional>

class QCheckBox;
class QMenu;
class QPushButton;

QT_BEGIN_NAMESPACE
namespace Ui
{
    class ProcessesWidget;
}
QT_END_NAMESPACE

//! Houses both table and tree widgets with lists of processes, the table and tree all reuse
//! same context menu and filters, but are two separate widgets that user can toggle between
//!
//! we are only updating the active widget
class ProcessesWidget : public QWidget
{
    Q_OBJECT

    public:
        explicit ProcessesWidget(OS::ProcessRefreshService *processRefreshService, QWidget *parent = nullptr);
        ~ProcessesWidget();
        void SetActive(bool active);
        bool IsActive() const { return this->m_active; }
        void ClearSearchFilter();
        bool SelectProcessByPid(pid_t pid);
        //! "Go to Process": selects the process, showing other users' if needed.
        void GoToProcess(pid_t pid);
        //! View > Refresh Now (also while paused).
        void RefreshNow();
        //! View > Select Columns... ("Select Process Page Columns").
        void SelectColumns();
        void SetInterval(int ms);
        //! The Details page of the Windows 11 layout: every user's processes,
        //! PID and Status shown, no button row (the command bar has the
        //! commands) and nothing saved, so the Processes tab keeps its columns.
        void SetDetailsPageMode();
        //! The search box of the Windows 11 layout: name, user, PID or text.
        void SetFilterText(const QString &text);
        //! The process selected in the list, or 0.
        pid_t SelectedPid() const;
        //! End Process, with Windows 7's question.
        void EndSelectedProcess();
        //! The process context menu for the selection, disabled without one
        //! (the "More" button of the Windows 11 Details page).
        void FillProcessMenu(QMenu *menu);

    signals:
        //! Context menu "Go to Service(s)": the systemd service of a process.
        void goToServiceRequested(const QString &service);
        void selectionChanged();

    private slots:
        void onTimerTick();
        void onRefreshFinished(int consumer, quint64 token, const QList<OS::Process> &processes, int totalTasks, qlonglong totalThreads);
        void onHeaderContextMenu(const QPoint &pos);
        void onTableContextMenu(const QPoint &pos);
        void onTreeContextMenu(const QPoint &pos);
        void updateStatusBar();

    private:
        Ui::ProcessesWidget      *ui;
        OS::ProcessModel         *m_model;
        OS::ProcessTreeModel     *m_treeModel;
        OS::AppRegistry          *m_appRegistry { nullptr };
        OS::ProcessFilterProxy   *m_proxy;
        QSortFilterProxyModel    *m_treeProxy;
        QTimer                   *m_refreshTimer;
        OS::ProcessRefreshService *m_processRefreshService { nullptr };
        QTreeView                *m_treeView { nullptr };
        bool                      m_active { false };
        bool                      m_tableContextMenuOpen { false };
        bool                      m_treeViewMode { false };
        bool                      m_refreshInFlight { false };
        bool                      m_refreshPending { false };
        bool                      m_tableHeaderPersistenceEnabled { false };
        bool                      m_treeHeaderPersistenceEnabled { false };
        quint64                   m_refreshToken { 0 };
        QList<OS::Process>        m_lastProcessSnapshot;
        int                       m_totalTasks { 0 };
        qlonglong                 m_totalThreads { 0 };
        QModelIndex               m_contextMenuTargetIndex;
        QPushButton              *m_allUsersButton { nullptr };
        QCheckBox                *m_allUsersCheck { nullptr };
        QPushButton              *m_endProcessButton { nullptr };
        bool                      m_allUsersCheckMode { false };
        bool                      m_persistSettings { true };   ///< false on the Details page
        pid_t                     m_pendingSelectPid { 0 };

        void setupTable();
        void setupWin7();
        void showWin7ContextMenu(QAbstractItemView *view, const QPoint &pos);
        void endSelectedProcess();
        void updateAllUsersControls();
        void startRefresh();
        void setTreeViewMode(bool enabled);
        void showHeaderContextMenu(QHeaderView *header, int columnCount, const std::function<QString(int)> &titleForColumn, const QPoint &pos);
        void saveTableHeaderState() const;
        void saveTreeHeaderState() const;
        void syncProcessColumnVisibility(int column, bool hidden);
        void syncAllProcessColumnVisibility();
        void copyTableColumnsToTree();
        void updateIOMetricsEnabledState(bool triggerImmediateRefresh = true);
        bool anyIOMetricsColumnVisible() const;
        bool selectProcessInTree(pid_t pid);
        bool selectProcessInTable(pid_t pid);
        QVariant tableSelectionKeyFromProxy(const QModelIndex &proxyKeyIndex) const;
        void copyRowSelectionToClipboard();
        void copyCellSelectionToClipboard();
        void copySelectedPidsToClipboard();
        void terminateSelectedProcesses();
        void killSelectedProcesses();
        void promptAndSendCustomSignal();
        void runNewTask();
        void openTerminal();
        void setShowKernelTasks(bool checked);
        void setShowOtherUsersProcesses(bool checked);
        void setShowIcons(bool checked);
        void applyIconSetting();
        void captureExpandedTreePids(const QModelIndex &parentProxy, QSet<pid_t> &expandedPids) const;
        void restoreExpandedTreePids(const QModelIndex &sourceParent, const QSet<pid_t> &expandedPids);
        void restoreTreeStateDeferred(const QSet<pid_t> &expandedPids, const QList<pid_t> &treeSelection, pid_t treeCurrentPid, int treeScroll);

        /// Collect PIDs of all currently selected rows.
        QList<pid_t> selectedPids() const;
        QList<OS::Process> selectedProcesses() const;

        /// Send signal to all selected processes; show error dialog on failure.
        void sendSignalToSelected(int signal);

        /// Open renice dialog for all selected processes.
        void reniceSelected();
        static QString findTerminalExecutable();
};

#endif // PROCESSESWIDGET_H
