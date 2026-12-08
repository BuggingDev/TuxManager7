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

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QCloseEvent>
#include "os/processrefreshservice.h"
#include "processeswidget.h"
#include "performancewidget.h"
#include "serviceswidget.h"

class QAction;
class QActionGroup;
class QLabel;
class QMenu;
class QSystemTrayIcon;
class QTabWidget;

namespace Win7
{
    class ApplicationsPage;
    class NetworkingPage;
    class PerformancePage;
    class UsersPage;
}

namespace Win11
{
    class Shell;
}

//! "Windows Task Manager": the six Windows 7 tabs, the menus that change
//! with the tab, the three pane status bar and the notification area meter.
//! The Windows 11 layout (Win11::Shell) replaces tabs, menus and status bar
//! with a navigation pane; View > Windows 11 Layout, the button at the right
//! of the menu bar and Ctrl+Shift+L switch between the two.
class MainWindow : public QMainWindow
{
    Q_OBJECT

    public:
        enum Tab { TabApplications = 0, TabProcesses, TabServices, TabPerformance, TabNetworking, TabUsers };

        MainWindow(QWidget *parent = nullptr);
        ~MainWindow();

    public slots:
        //! Another start of Task Manager (Ctrl+Shift+Esc, the taskbar menu)
        //! brings this window back, from the notification area too
        void ShowFromElsewhere();

    protected:
        void closeEvent(QCloseEvent *event) override;
        void changeEvent(QEvent *event) override;
        void showEvent(QShowEvent *event) override;
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void createMenus();
        void createStatusBar();
        void createTrayIcon();
        void loadSettings();
        void saveSettings() const;
        void updateTabActivity(int index);
        void updateMenusForTab(int index);
        void updateWindowsMenu();
        void setUpdateSpeed(int ms, bool paused);
        void refreshNow();
        void onMetrics();
        void applyAlwaysOnTop();
        void setCompactMode(bool compact);
        void showResourceMonitor();
        void showServicesWindow();
        void goToProcess(pid_t pid);
        void restoreFromTray();
        void runNewTask();
        void selectColumns();
        //! Shows the Windows 11 layout (or the Windows 7 one) and remembers it.
        void setLayoutMode(bool win11, bool initial = false);
        //! Disk, network, swap and GPU are sampled only while something shows
        //! them: the Resource Monitor, the Performance page, the Disk column.
        void updateSamplingPolicy(bool monitorClosing = false);
        QString layoutTitle() const;

        QTabWidget                *m_tabs;
        QWidget                   *m_win7Central;   ///< tabs, as in Windows 7
        Win11::Shell              *m_shell { nullptr };   ///< made the first time it is shown
        OS::ProcessRefreshService *m_processRefreshService;
        Win7::ApplicationsPage    *m_applications;
        ProcessesWidget           *m_processes;
        ServicesWidget            *m_services;
        Win7::PerformancePage     *m_performance;
        Win7::NetworkingPage      *m_networking;
        Win7::UsersPage           *m_users;

        QWidget           *m_resourceMonitorWindow { nullptr };
        PerformanceWidget *m_resourceMonitor { nullptr };
        QWidget           *m_servicesWindow { nullptr };

        QLabel  *m_statusProcesses;
        QLabel  *m_statusCpu;
        QLabel  *m_statusMemory;
        QSystemTrayIcon *m_tray { nullptr };
        QAction *m_trayAlwaysOnTop { nullptr };

        // Menus and the actions that depend on the tab
        QMenu   *m_windowsMenu { nullptr };
        QAction *m_alwaysOnTop { nullptr };
        QAction *m_minimizeOnUse { nullptr };
        QAction *m_hideWhenMinimized { nullptr };
        QAction *m_showFullAccountName { nullptr };
        QAction *m_tabAlwaysActive { nullptr };
        QAction *m_viewSeparator { nullptr };
        QAction *m_largeIcons { nullptr };
        QAction *m_smallIcons { nullptr };
        QAction *m_details { nullptr };
        QAction *m_selectColumns { nullptr };
        QAction *m_cpuHistoryMenu { nullptr };
        QAction *m_oneGraphAll { nullptr };
        QAction *m_oneGraphPerCpu { nullptr };
        QAction *m_showKernelTimes { nullptr };
        QAction *m_adapterHistoryMenu { nullptr };
        QAction *m_bytesSent { nullptr };
        QAction *m_bytesReceived { nullptr };
        QAction *m_bytesTotal { nullptr };
        QAction *m_speedHigh { nullptr };
        QAction *m_speedNormal { nullptr };
        QAction *m_speedLow { nullptr };
        QAction *m_speedPaused { nullptr };
        QList<QAction *> m_windowsActions;   ///< Tile H, Tile V, Minimize, Maximize, Cascade, Bring To Front
        QAction *m_themeLight { nullptr };     ///< View > App Theme
        QAction *m_themeDark { nullptr };
        QAction *m_themeSystem { nullptr };
        QAction *m_switchLayout { nullptr };   ///< Windows 11 Layout / Windows 7 Layout (Ctrl+Shift+L)

        bool m_compact { false };
        bool m_firstShow { true };
        bool m_win11 { false };
};

#endif // MAINWINDOW_H
