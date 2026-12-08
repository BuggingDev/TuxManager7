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

#ifndef WIN7_KWINWINDOWS_H
#define WIN7_KWINWINDOWS_H

#include <QIcon>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace Win7
{
    //! One top level window as KWin reports it.
    struct WindowEntry
    {
        QString Uuid;      ///< KWin internal window id, e.g. {0c2c...}
        QString Caption;   ///< Window title
        QIcon   Icon;
    };

    //! Lists and controls the windows of a KDE Plasma session through the
    //! window runner KWin exports on D-Bus (org.kde.KWin /WindowsRunner,
    //! interface org.kde.krunner1). Works on Wayland and X11.
    class KWinWindows
    {
        public:
            //! False when KWin (or its window runner) is not on the session bus.
            static bool Available();
            //! Normal windows of all virtual desktops.
            static QList<WindowEntry> List();
            static void Activate(const QString &uuid);
            static void Close(const QString &uuid);
            static void ToggleMinimize(const QString &uuid);
            static void ToggleMaximize(const QString &uuid);
            static void ToggleKeepAbove(const QString &uuid);

            // The Windows menu acts on several windows at once through a
            // short KWin script (KWin has no D-Bus call for these).
            static void TileHorizontally(const QStringList &uuids);
            static void TileVertically(const QStringList &uuids);
            static void Cascade(const QStringList &uuids);
            static void Minimize(const QStringList &uuids);
            static void Maximize(const QStringList &uuids);
            static void BringToFront(const QStringList &uuids);
            //! Options > Always On Top: keep the normal windows of a process
            //! with this caption above others.
            static void SetKeepAbove(qint64 pid, const QString &caption, bool above);
            //! Restores and activates the normal windows of a process with
            //! this caption (KWin would otherwise refuse the focus change)
            static void ActivateWindow(qint64 pid, const QString &caption);
            //! Asks KWin which process owns a window; the answer arrives as
            //! KWinCallback::windowProcess.
            static void QueryProcess(const QString &uuid);

        private:
            static void arrange(const QString &mode, const QStringList &uuids);
            static void runScript(const QString &source);

            //! Action numbers of KWin's WindowsRunnerAction enum.
            enum Action
            {
                ActivateAction  = 0,
                CloseAction     = 1,
                MinimizeAction  = 2,
                MaximizeAction  = 3,
                KeepAboveAction = 6
            };
            static void run(Action action, const QString &uuid);
            static QList<WindowEntry> match(const QString &query, bool *ok);
            static QString localizedWindowKeyword();
    };

    //! Receives the answers of our KWin scripts (they call back with
    //! callDBus on this process' own bus name).
    class KWinCallback : public QObject
    {
        Q_OBJECT
        Q_CLASSINFO("D-Bus Interface", "io.github.buggingdev.TaskManager7")

        public:
            static KWinCallback *Instance();
            static QString Path() { return QStringLiteral("/TaskManager7"); }
            //! Bus name of the running Task Manager (one per session)
            static QString Service() { return QStringLiteral("io.github.buggingdev.TaskManager7"); }

        public slots:
            Q_SCRIPTABLE void WindowProcess(const QString &uuid, const QString &pid);
            //! A second start of Task Manager asks the first one to show itself
            Q_SCRIPTABLE void Show();

        signals:
            void windowProcess(const QString &uuid, qint64 pid);
            void showRequested();

        private:
            explicit KWinCallback(QObject *parent = nullptr);
    };
}

#endif // WIN7_KWINWINDOWS_H
