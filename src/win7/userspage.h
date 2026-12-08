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

#ifndef WIN7_USERSPAGE_H
#define WIN7_USERSPAGE_H

#include <QPointer>
#include <QWidget>

class QPushButton;
class QTimer;
class QTreeWidget;

namespace Win7
{
    //! The Windows 7 Users tab: one row per login session (systemd-logind),
    //! columns User, ID, Status, Client Name, Session and the buttons
    //! Disconnect (lock), Logoff and Send Message...
    class UsersPage : public QWidget
    {
        Q_OBJECT

        public:
            explicit UsersPage(QWidget *parent = nullptr);
            void SetActive(bool active);
            void RefreshNow();
            //! Refresh timer interval follows the Update Speed setting.
            void SetInterval(int ms);
            //! Options > Show Full Account Name
            void SetFullAccountName(bool full) { this->m_fullAccountName = full; this->RefreshNow(); }
            bool FullAccountName() const { return this->m_fullAccountName; }
            QTreeWidget *List() const { return this->m_list; }
            QByteArray SaveHeaderState() const;
            void RestoreHeaderState(const QByteArray &state);

            //! A login session of systemd-logind
            struct Session
            {
                QString Id;
                QString User;
                uint    Uid { 0 };
                bool    Active { false };
                QString State;
                QString RemoteHost;
                bool    Remote { false };
                QString Seat;
                QString Tty;
                QString Service;
            };
            //! The users' sessions: no greeter, lock screen or manager sessions.
            static QList<Session> LoadSessions();

        private:
            QString selectedSessionId() const;
            bool selectedIsOwn() const;
            void updateButtons();
            void disconnectSelected();
            void logoffSelected();
            void sendMessage();
            void contextMenu(const QPoint &pos);

            QTreeWidget *m_list;
            QPushButton *m_disconnect;
            QPushButton *m_logoff;
            QPushButton *m_sendMessage;
            QTimer      *m_timer;
            QPointer<QObject> m_columnFitter;
            bool         m_active { false };
            bool         m_fullAccountName { false };
    };
}

#endif // WIN7_USERSPAGE_H
