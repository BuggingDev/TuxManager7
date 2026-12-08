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

#include "service.h"
#include "servicehelper.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QRegularExpression>

using namespace OS;

namespace
{
    struct UnitProcessInfo
    {
        pid_t   Pid { 0 };
        QString Group;
    };

    //! Group name the way the Windows 7 Services tab shows a service host
    //! group: the slice that holds several instances of one template
    //! (system-getty.slice -> getty), empty for units directly in system.slice.
    QString groupFromSlice(const QString &slice)
    {
        QString name = slice;
        if (name.endsWith(QLatin1String(".slice")))
            name.chop(6);
        if (name == QLatin1String("system"))
            return QString();
        if (name.startsWith(QLatin1String("system-")))
            name = name.mid(7);
        name.replace(QLatin1String("\\x2d"), QLatin1String("-"));
        return name;
    }

    //! Walk a cgroup v2 slice: every *.service directory is a unit whose
    //! cgroup.procs lists its processes; nested *.slice directories group units.
    void scanSlice(const QString &dir, const QString &slice, QHash<QString, UnitProcessInfo> &out, int depth)
    {
        if (depth > 4)
            return;
        QDirIterator it(dir, QDir::Dirs | QDir::NoDotAndDotDot);
        while (it.hasNext())
        {
            const QString path = it.next();
            const QString name = it.fileName();
            if (name.endsWith(QLatin1String(".slice")))
            {
                scanSlice(path, name, out, depth + 1);
                continue;
            }
            if (!name.endsWith(QLatin1String(".service")))
                continue;

            UnitProcessInfo info;
            info.Group = groupFromSlice(slice);
            QFile procs(path + QLatin1String("/cgroup.procs"));
            if (procs.open(QIODevice::ReadOnly))
            {
                const QList<QByteArray> lines = procs.readAll().split('\n');
                for (const QByteArray &line : lines)
                {
                    bool ok = false;
                    const int pid = line.trimmed().toInt(&ok);
                    if (ok && pid > 0 && (info.Pid == 0 || pid < info.Pid))
                        info.Pid = pid;
                }
            }
            out.insert(name, info);
        }
    }

    void fillProcessInfo(QList<Service> &services)
    {
        QHash<QString, UnitProcessInfo> units;
        for (const QString &root : { QStringLiteral("/sys/fs/cgroup/system.slice"),
                                     QStringLiteral("/sys/fs/cgroup/systemd/system.slice") })
        {
            if (QDir(root).exists())
            {
                scanSlice(root, QStringLiteral("system.slice"), units, 0);
                break;
            }
        }
        for (Service &s : services)
        {
            const auto it = units.constFind(s.Unit);
            if (it == units.cend())
                continue;
            s.MainPID = it->Pid;
            s.Group = it->Group;
        }
    }
}

QList<Service> Service::LoadAll(QString *error)
{
    QList<Service> out;

    QString reason;
    if (!ServiceHelper::IsSystemdAvailable(&reason))
    {
        if (error)
            *error = reason;
        return out;
    }

    QList<ServiceHelper::ServiceRecord> rows;
    if (ServiceHelper::ListServicesViaSystemdDbus(rows, error))
    {
        out.reserve(rows.size());
        for (const auto &r : rows)
        {
            Service s;
            s.Unit = r.unit;
            s.Description = r.description;
            s.LoadState = r.loadState;
            s.ActiveState = r.activeState;
            s.SubState = r.subState;
            out.append(s);
        }
        fillProcessInfo(out);
        if (error)
            error->clear();
        return out;
    }

    // Fallback for environments where sd-bus API isn't available but systemctl
    // is. This still keeps the app functional on more minimal installs.
    QString stdoutText;
    QString stderrText;
    int exitCode = -1;
    const QStringList args {
        "list-units",
        "--type=service",
        "--all",
        "--no-pager",
        "--no-legend",
        "--plain"
    };
    if (!ServiceHelper::RunSystemctl(args, stdoutText, stderrText, exitCode, kSystemctlQueryTimeoutMs) || exitCode != 0)
    {
        if (error)
            *error = stderrText.isEmpty()
                     ? QObject::tr("Unable to query services via sd-bus or systemctl")
                     : stderrText;
        return out;
    }

    const QRegularExpression lineRe("^(\\S+)\\s+(\\S+)\\s+(\\S+)\\s+(\\S+)\\s*(.*)$");
    const QStringList lines = stdoutText.split('\n', Qt::SkipEmptyParts);
    for (const QString &rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;

        const QRegularExpressionMatch m = lineRe.match(line);
        if (!m.hasMatch())
            continue;

        Service s;
        s.Unit        = m.captured(1);
        s.LoadState   = m.captured(2);
        s.ActiveState = m.captured(3);
        s.SubState    = m.captured(4);
        s.Description = m.captured(5).trimmed();
        out.append(s);
    }

    fillProcessInfo(out);
    if (error)
        error->clear();
    return out;
}
