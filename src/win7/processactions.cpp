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

#include "processactions.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <cerrno>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

using namespace Win7;

namespace
{
    //! Fields of /proc/<pid>/stat after the command name: [0] = state,
    //! [1] = ppid, ... [19] = start time.
    QList<QByteArray> statFields(pid_t pid)
    {
        QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!file.open(QIODevice::ReadOnly))
            return {};
        const QByteArray line = file.readAll();
        const int close = line.lastIndexOf(')');
        if (close < 0)
            return {};
        return line.mid(close + 2).split(' ');
    }

    quint64 startTime(pid_t pid)
    {
        const QList<QByteArray> f = statFields(pid);
        return f.size() > 19 ? f.at(19).toULongLong() : 0;
    }

    QList<pid_t> threadsOf(pid_t pid)
    {
        QList<pid_t> tids;
        const QStringList entries = QDir(QStringLiteral("/proc/%1/task").arg(pid)).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &e : entries)
        {
            bool ok = false;
            const int tid = e.toInt(&ok);
            if (ok)
                tids << tid;
        }
        if (tids.isEmpty())
            tids << pid;
        return tids;
    }

    //! The process and everything below it, children first.
    QList<pid_t> treeOf(pid_t root)
    {
        QHash<pid_t, QList<pid_t>> children;
        const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &e : entries)
        {
            bool ok = false;
            const int pid = e.toInt(&ok);
            if (!ok)
                continue;
            const QList<QByteArray> f = statFields(pid);
            if (f.size() > 1)
                children[f.at(1).toInt()].append(pid);
        }
        QList<pid_t> order;
        const auto walk = [&](const auto &self, pid_t pid) -> void
        {
            for (pid_t child : children.value(pid))
                self(self, child);
            order << pid;
        };
        walk(walk, root);
        return order;
    }

    //! SIGTERM now, SIGKILL in three seconds for whatever is still running.
    //! Returns false when permission was denied for any of them.
    bool terminate(const QList<pid_t> &pids)
    {
        bool denied = false;
        QList<QPair<pid_t, quint64>> sent;
        for (pid_t pid : pids)
        {
            const quint64 started = startTime(pid);
            if (::kill(pid, SIGTERM) == 0)
                sent.append(qMakePair(pid, started));
            else if (errno == EPERM)
                denied = true;
        }
        if (!sent.isEmpty())
        {
            QTimer::singleShot(3000, qApp, [sent]()
            {
                for (const auto &p : sent)
                    if (p.second != 0 && startTime(p.first) == p.second)
                        ::kill(p.first, SIGKILL);
            });
        }
        return !denied;
    }

    bool confirm(QWidget *parent, const QString &instruction, const QString &content, const QString &action)
    {
        QMessageBox box(parent);
        box.setWindowTitle(ProcessActions::tr("Windows Task Manager"));
        box.setIcon(QMessageBox::NoIcon);
        box.setText(instruction);
        box.setInformativeText(content);
        QPushButton *accept = box.addButton(action, QMessageBox::AcceptRole);
        QPushButton *cancel = box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(cancel);
        box.exec();
        return box.clickedButton() == accept;
    }
}

bool ProcessActions::EndTask(QWidget *parent, const QList<pid_t> &pids)
{
    if (terminate(pids))
        return true;
    accessDenied(parent, tr("Unable to Terminate Process"));
    return false;
}

void ProcessActions::accessDenied(QWidget *parent, const QString &title)
{
    QMessageBox::warning(parent, title, tr("The operation could not be completed.") + QStringLiteral("\n\n") + tr("Access is denied."));
}

bool ProcessActions::EndProcess(QWidget *parent, pid_t pid, const QString &name)
{
    if (!confirm(parent, tr("Do you want to end %1?").arg(name),
                 tr("If an open program is associated with this process, it will close and you will lose any unsaved data. "
                    "If you end a system process, it might result in system instability. Are you sure you want to continue?"),
                 tr("End process")))
        return false;
    if (!terminate({ pid }))
        accessDenied(parent, tr("Unable to Terminate Process"));
    return true;
}

bool ProcessActions::EndProcessTree(QWidget *parent, pid_t pid, const QString &name)
{
    if (!confirm(parent, tr("Do you want to end the process tree of %1?").arg(name),
                 tr("If open programs or processes are associated with this process tree, they will close and you will lose any "
                    "unsaved data. If you end a system process, it might result in system instability. Are you sure you want to continue?"),
                 tr("End process tree")))
        return false;
    if (!terminate(treeOf(pid)))
        accessDenied(parent, tr("Unable to Terminate Process"));
    return true;
}

void ProcessActions::SetPriority(QWidget *parent, pid_t pid, OS::Process::Win7Priority priority)
{
    // Nice values belong to threads on Linux, so set every thread
    const int nice = OS::Process::Win7NiceFor(priority);
    bool denied = false;
    for (pid_t tid : threadsOf(pid))
    {
        if (::setpriority(PRIO_PROCESS, static_cast<id_t>(tid), nice) != 0 && (errno == EPERM || errno == EACCES))
            denied = true;
    }
    if (denied)
        accessDenied(parent, tr("Unable to Change Priority"));
}

void ProcessActions::SetAffinity(QWidget *parent, pid_t pid, const QString &name)
{
    const int cpus = qMax(1, static_cast<int>(::sysconf(_SC_NPROCESSORS_CONF)));
    cpu_set_t current;
    CPU_ZERO(&current);
    if (::sched_getaffinity(pid, sizeof(current), &current) != 0)
    {
        accessDenied(parent, tr("Unable to Access or Set Process Affinity"));
        return;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle(tr("Processor Affinity"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(11, 11, 11, 11);
    auto *label = new QLabel(tr("Which processors are allowed to run %1?").arg(QStringLiteral("“%1”").arg(name)), &dialog);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *list = new QListWidget(&dialog);
    auto *all = new QListWidgetItem(tr("<All Processors>"), list);
    all->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
    bool everyCpu = true;
    for (int i = 0; i < cpus; ++i)
    {
        auto *item = new QListWidgetItem(tr("CPU %1").arg(i), list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool set = CPU_ISSET(i, &current);
        item->setCheckState(set ? Qt::Checked : Qt::Unchecked);
        everyCpu = everyCpu && set;
    }
    all->setCheckState(everyCpu ? Qt::Checked : Qt::Unchecked);
    bool updating = false;
    QObject::connect(list, &QListWidget::itemChanged, &dialog, [list, all, &updating](QListWidgetItem *changed)
    {
        if (updating)
            return;
        updating = true;
        if (changed == all)
        {
            for (int i = 1; i < list->count(); ++i)
                list->item(i)->setCheckState(all->checkState());
        } else
        {
            bool every = true;
            for (int i = 1; i < list->count(); ++i)
                every = every && list->item(i)->checkState() == Qt::Checked;
            all->setCheckState(every ? Qt::Checked : Qt::Unchecked);
        }
        updating = false;
    });
    layout->addWidget(list, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&dialog, list]()
    {
        bool any = false;
        for (int i = 1; i < list->count(); ++i)
            any = any || list->item(i)->checkState() == Qt::Checked;
        if (!any)
        {
            QMessageBox::warning(&dialog, tr("Invalid Option"), tr("The process must have affinity with at least one processor"));
            return;
        }
        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(280, 320);
    if (dialog.exec() != QDialog::Accepted)
        return;

    cpu_set_t wanted;
    CPU_ZERO(&wanted);
    for (int i = 1; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked)
            CPU_SET(i - 1, &wanted);
    bool denied = false;
    for (pid_t tid : threadsOf(pid))
        if (::sched_setaffinity(tid, sizeof(wanted), &wanted) != 0 && (errno == EPERM || errno == EACCES))
            denied = true;
    if (denied)
        accessDenied(parent, tr("Unable to Access or Set Process Affinity"));
}

void ProcessActions::OpenFileLocation(pid_t pid)
{
    ShowFile(QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget());
}

void ProcessActions::ShowFile(const QString &exe)
{
    if (exe.isEmpty())
        return;
    // Ask the file manager to select the file; fall back to opening the folder
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.FileManager1")).value())
    {
        QDBusMessage show = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"),
                                                           QStringLiteral("/org/freedesktop/FileManager1"),
                                                           QStringLiteral("org.freedesktop.FileManager1"),
                                                           QStringLiteral("ShowItems"));
        show << QStringList { QUrl::fromLocalFile(exe).toString() } << QString();
        bus.send(show);
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(exe).absolutePath()));
}

void ProcessActions::Properties(pid_t pid)
{
    ShowFileProperties(QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget());
}

void ProcessActions::ShowFileProperties(const QString &exe)
{
    if (exe.isEmpty())
        return;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface() || !bus.interface()->isServiceRegistered(QStringLiteral("org.freedesktop.FileManager1")).value())
        return;
    QDBusMessage show = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"),
                                                       QStringLiteral("/org/freedesktop/FileManager1"),
                                                       QStringLiteral("org.freedesktop.FileManager1"),
                                                       QStringLiteral("ShowItemProperties"));
    show << QStringList { QUrl::fromLocalFile(exe).toString() } << QString();
    bus.send(show);
}

QString ProcessActions::ServiceOf(pid_t pid)
{
    QFile file(QStringLiteral("/proc/%1/cgroup").arg(pid));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (const QByteArray &line : lines)
    {
        // "0::/system.slice/sshd.service" (v2) or "1:name=systemd:/system.slice/..." (v1)
        const int pathStart = line.indexOf(":/");
        if (pathStart < 0)
            continue;
        const QByteArray path = line.mid(pathStart + 1);
        if (!path.startsWith("/system.slice/"))
            continue;
        const QList<QByteArray> parts = path.split('/');
        for (int i = parts.size() - 1; i >= 0; --i)
            if (parts.at(i).endsWith(".service"))
                return QString::fromUtf8(parts.at(i).left(parts.at(i).size() - 8));
    }
    return {};
}
