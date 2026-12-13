// SPDX-License-Identifier: GPL-3.0-or-later
#include "processactivity.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <dirent.h>
#include <unistd.h>

namespace
{
    QByteArray field(const QByteArray &line, const QByteArray &key)
    {
        const auto pos = line.indexOf(key);
        if (pos < 0)
            return {};
        const auto start = pos + key.size();
        auto end = start;
        while (end < line.size() && line.at(end) >= '0' && line.at(end) <= '9')
            ++end;
        return line.mid(start, end - start);
    }

    // Only local TCP counters survive this call. Ignore shared sockets rather
    // than charging the same traffic to every process holding a descriptor.
    using Counters = QHash<QByteArray, quint64>;
    QHash<pid_t, Counters> tcpCounters()
    {
        QHash<pid_t, Counters> counters;
        static const QString ss = QStandardPaths::findExecutable(QStringLiteral("ss"), {"/usr/bin", "/usr/sbin", "/bin"});
        if (ss.isEmpty())
            return counters;
        QProcess process;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        process.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
#endif
        process.start(ss, {QStringLiteral("-HtinpeO")});
        if (!process.waitForFinished(700) || process.exitStatus() != QProcess::NormalExit || process.exitCode())
        {
            process.kill();
            process.waitForFinished(100);
            return counters;
        }
        for (const auto &line : process.readAllStandardOutput().split('\n'))
        {
            const int pid = field(line, ",pid=").toInt();
            const auto inode = field(line, " ino:");
            if (pid <= 0 || inode.isEmpty() || line.count(",pid=") != 1)
                continue;
            const auto rx = field(line, " bytes_received:");
            const auto tx = field(line, " bytes_acked:");
            if (!rx.isEmpty() || !tx.isEmpty())
                counters[pid].insert("tcp/" + inode, rx.toULongLong() + tx.toULongLong());
        }
        return counters;
    }

    // DRM client IDs are scoped to a device. Duplicate fds of one client
    // expose the same cumulative engine clock in nanoseconds.
    void gpuCounters(pid_t pid, Counters &values)
    {
        const QByteArray base = "/proc/" + QByteArray::number(pid) + '/';
        DIR *fds = opendir((base + "fd").constData());
        if (!fds)
            return;
        while (auto *entry = readdir(fds))
        {
            if (entry->d_name[0] == '.')
                continue;
            char target[128];
            const auto n = readlinkat(dirfd(fds), entry->d_name, target, sizeof(target));
            if (n <= 0 || !QByteArray::fromRawData(target, n).startsWith("/dev/dri/"))
                continue;
            QFile info(QString::fromLatin1(base + "fdinfo/" + entry->d_name));
            if (!info.open(QIODevice::ReadOnly))
                continue;
            const auto lines = info.readAll().split('\n');
            QByteArray device(target, n), client;
            for (const auto &line : lines)
            {
                if (line.startsWith("drm-pdev:"))
                    device = line.mid(9).trimmed();
                if (line.startsWith("drm-client-id:"))
                    client = line.mid(14).trimmed();
            }
            if (client.isEmpty())
                continue;
            for (const auto &line : lines)
            {
                if (!line.startsWith("drm-engine-") || line.startsWith("drm-engine-capacity-"))
                    continue;
                const auto parts = line.simplified().split(' ');
                if (parts.size() < 3 || parts.at(2) != "ns")
                    continue;
                bool ok = false;
                const auto ns = parts.at(1).toULongLong(&ok);
                if (ok)
                    values.insert("gpu/" + device + '/' + client + '/' + parts.first(), ns);
            }
        }
        closedir(fds);
    }
}

void OS::ProcessActivity::Sample(QList<Process> &processes)
{
    const auto elapsed = m_clock.isValid() ? m_clock.elapsed() : -1;
    if (elapsed < 0 || elapsed >= 900)
    {
        m_clock.start();
        m_rates.clear();
        Counters current;
        const auto tcp = tcpCounters();
        const bool drm = QDir(QStringLiteral("/dev/dri")).exists();
        for (const auto &p : std::as_const(processes))
        {
            auto counters = tcp.value(p.PID);
            if (drm)
                gpuCounters(p.PID, counters);
            if (counters.isEmpty())
                continue;
            const auto prefix = QByteArray::number(p.PID) + '/' + QByteArray::number(p.StartTimeTicks) + '/';
            double bytes = -1, busiest = -1;
            for (auto it = counters.cbegin(); it != counters.cend(); ++it)
            {
                const auto key = prefix + it.key();
                current.insert(key, it.value());
                auto old = m_previous.constFind(key);
                if (elapsed <= 0 || elapsed > 30000 || old == m_previous.cend() || it.value() < *old)
                    continue;
                const auto delta = double(it.value() - *old);
                if (it.key().startsWith("tcp/"))
                    bytes = qMax(0.0, bytes) + 1000.0 * delta / elapsed;
                else
                    busiest = qMax(busiest, qMin(100.0, delta / (10000.0 * elapsed)));
            }
            m_rates.insert({p.PID, p.StartTimeTicks}, {bytes, busiest});
        }
        m_previous.swap(current);
    }
    for (auto &p : processes)
    {
        const auto rates = m_rates.value({p.PID, p.StartTimeTicks}, {-1, -1});
        p.TcpBps = rates.first;
        p.GpuPercent = rates.second;
    }
}
