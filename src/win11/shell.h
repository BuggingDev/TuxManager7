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

#ifndef WIN11_SHELL_H
#define WIN11_SHELL_H

#include "settingspage.h"
#include "../os/processrefreshservice.h"

#include <QWidget>
#include <sys/types.h>

class ProcessesWidget;
class ServicesWidget;

namespace OS
{
    class AppRegistry;
}

namespace Win11
{
    class AppHistoryPage;
    class Card;
    class CommandButton;
    class NavigationPane;
    class PerformancePage;
    class ProcessesPage;
    class SearchBox;
    class StartupPage;

    //! Task Manager with the layout of Windows 11 [B22557], each part where
    //! Windows 11 puts it [TM11]: the search row, the navigation pane, and
    //! the content card with the page title and commands; in Windows 7's look.
    //! A page is built when it is first shown and refreshes only while shown.
    class Shell : public QWidget
    {
        Q_OBJECT

        public:
            enum Page { PageProcesses = 0, PagePerformance, PageAppHistory, PageStartup, PageUsers, PageDetails,
                        PageServices, PageSettings, PageCount };

            Shell(OS::ProcessRefreshService *service, const SettingsActions &actions, QWidget *parent = nullptr);
            //! Whether the layout is the one shown: only then its pages refresh.
            void SetActive(bool active);
            void SetInterval(int ms);
            void RefreshNow();
            //! Selects a process on the Details page.
            void GoToProcess(pid_t pid);
            int CurrentPage() const { return this->m_current; }
            //! Gives the keyboard to the list of the page in view.
            void FocusPage();
            void SaveSettings() const;
            //! The size of Windows 11 Task Manager's client area [TM11].
            static QSize DefaultSize(const QWidget *widget);

        signals:
            void runNewTaskRequested();
            void switchLayoutRequested();
            void servicesWindowRequested();
            void resourceMonitorRequested();
            //! Switch to brought a window to the front (Minimize on use).
            void switchedTo();
            void pageChanged(int page);

        protected:
            //! Ctrl+Tab and Ctrl+Shift+Tab move between pages, as between the
            //! tabs of the Windows 7 layout.
            void keyPressEvent(QKeyEvent *event) override;
            void paintEvent(QPaintEvent *event) override;
            void resizeEvent(QResizeEvent *event) override;

        private:
            void setPage(int page);
            void ensurePage(int page);
            void buildCommands();
            void relayout();
            void updateNavigation();
            void updateActivity();
            void updateCommands();
            void applySearch();
            QString pageName(int page) const;

            OS::ProcessRefreshService *m_service;
            SettingsActions    m_actions;
            OS::AppRegistry   *m_registry;
            SearchBox         *m_search;
            CommandButton     *m_switchLayout;
            NavigationPane    *m_nav;
            Card              *m_card;
            QWidget           *m_slots[PageCount] {};
            QWidget           *m_rows[PageCount] {};

            // Built when first shown
            ProcessesPage     *m_processes { nullptr };
            PerformancePage   *m_performance { nullptr };
            AppHistoryPage    *m_appHistory { nullptr };
            StartupPage       *m_startup { nullptr };
            ProcessesPage     *m_users { nullptr };
            ProcessesWidget   *m_details { nullptr };
            ServicesWidget    *m_services { nullptr };
            SettingsPage      *m_settings { nullptr };

            // Commands that follow the selection
            CommandButton *m_endTask { nullptr };
            CommandButton *m_efficiency { nullptr };
            CommandButton *m_processesMore { nullptr };
            CommandButton *m_usersDisconnect { nullptr };
            CommandButton *m_usersManage { nullptr };
            CommandButton *m_usersMore { nullptr };
            CommandButton *m_startupEnable { nullptr };
            CommandButton *m_startupDisable { nullptr };
            CommandButton *m_startupProperties { nullptr };
            CommandButton *m_detailsEnd { nullptr };
            CommandButton *m_serviceStart { nullptr };
            CommandButton *m_serviceStop { nullptr };
            CommandButton *m_serviceRestart { nullptr };

            int  m_startPage { 0 };
            int  m_interval { 1000 };
            int  m_current { -1 };
            bool m_active { false };
            bool m_navOpen { true };    // the user's choice for wide windows
            bool m_navPeek { false };   // opened by hand in a narrow window
    };
}

#endif // WIN11_SHELL_H
