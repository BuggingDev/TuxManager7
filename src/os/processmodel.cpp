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

#include "processmodel.h"

#include "appregistry.h"
#include "proc.h"
#include "../configuration.h"
#include "../misc.h"

#include <algorithm>

#include <unistd.h>

using namespace OS;

namespace
{
    bool lessThanIdentity(const Process &lhs, const Process &rhs)
    {
        return lhs.GetIdentity() < rhs.GetIdentity();
    }

    bool processDataEquals(const Process &lhs, const Process &rhs)
    {
        return lhs.PID == rhs.PID
               && lhs.PPID == rhs.PPID
               && lhs.Name == rhs.Name
               && lhs.CmdLine == rhs.CmdLine
               && lhs.State == rhs.State
               && lhs.UID == rhs.UID
               && lhs.User == rhs.User
               && lhs.Priority == rhs.Priority
               && lhs.Nice == rhs.Nice
               && lhs.Threads == rhs.Threads
               && lhs.VMRssKb == rhs.VMRssKb
               && lhs.vmSizeKb == rhs.vmSizeKb
               && lhs.SharedKb == rhs.SharedKb
               && lhs.TextKb == rhs.TextKb
               && lhs.DataKb == rhs.DataKb
               && lhs.CPUTicks == rhs.CPUTicks
               && lhs.CPUPercent == rhs.CPUPercent
               && lhs.StartTimeTicks == rhs.StartTimeTicks
               && lhs.IsKernelThread == rhs.IsKernelThread
               && lhs.IOReadBytes == rhs.IOReadBytes
               && lhs.IOWriteBytes == rhs.IOWriteBytes
               && lhs.IOReadBps == rhs.IOReadBps
               && lhs.IOWriteBps == rhs.IOWriteBps
               && lhs.IOTotalsAvailable == rhs.IOTotalsAvailable
               && lhs.IORatesAvailable == rhs.IORatesAvailable
               && lhs.IOPermissionDenied == rhs.IOPermissionDenied
               && lhs.IconName == rhs.IconName
               && lhs.Description == rhs.Description;
    }
}

// ── Construction ──────────────────────────────────────────────────────────────

ProcessModel::ProcessModel(QObject *parent) : QAbstractTableModel(parent)
{
    this->m_numCpus = static_cast<int>(sysconf(_SC_NPROCESSORS_ONLN));
    if (this->m_numCpus < 1)
        this->m_numCpus = 1;
    this->m_myUid = ::getuid();
}

// ── QAbstractTableModel interface ─────────────────────────────────────────────

int ProcessModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return this->m_processes.size();
}

int ProcessModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return ColCount;
}

QVariant ProcessModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()
        || index.row()    < 0
        || index.row()    >= this->m_processes.size()
        || index.column() < 0
        || index.column() >= ColCount)
        return {};

    const Process &proc = this->m_processes.at(index.row());

    if (role == Qt::DecorationRole)
    {
        if (index.column() == ColName && this->m_appRegistry && this->m_showIcons)
            return this->m_appRegistry->IconFor(proc.IconName);
        return {};
    }

    if (role == Qt::DisplayRole)
    {
        switch (static_cast<Column>(index.column()))
        {
            case ColPid:      return proc.PID;
            case ColName:     return proc.Name;
            case ColUser:     return proc.User;
            case ColState:
                if (this->m_win11Names && proc.State != 'Z')
                    return (proc.State == 'T' || proc.State == 't') ? tr("Suspended") : tr("Running");
                return Process::GetStateString(proc.State);
            case ColCpu:      return Process::Win7Cpu(proc.CPUPercent);
            case ColMemRss:   return Process::Win7Kb(proc.VMRssKb);
            case ColMemVirt:  return Process::Win7Kb(proc.vmSizeKb);
            case ColMemShared:return Process::Win7Kb(proc.SharedKb);
            case ColMemText:  return Process::Win7Kb(proc.TextKb);
            case ColMemData:  return Process::Win7Kb(proc.DataKb);
            case ColMemPrivate: return Process::Win7Kb(proc.PrivateKb());
            case ColDescription: return proc.Description;
            case ColIoReads:  return proc.IOTotalsAvailable ? Misc::FormatBytes(proc.IOReadBytes, 0) : QString("?");
            case ColIoWrites: return proc.IOTotalsAvailable ? Misc::FormatBytes(proc.IOWriteBytes, 0) : QString("?");
            case ColIoReadsPerSec:
                if (proc.IOPermissionDenied)
                    return QString("?");
                return proc.IORatesAvailable ? Misc::FormatBytesPerSecond(proc.IOReadBps) : tr("measuring...");
            case ColIoWritesPerSec:
                if (proc.IOPermissionDenied)
                    return QString("?");
                return proc.IORatesAvailable ? Misc::FormatBytesPerSecond(proc.IOWriteBps) : tr("measuring...");
            case ColThreads:  return proc.Threads;
            case ColPriority: return Process::Win7PriorityClass(proc.Priority, proc.Nice);
            case ColNice:     return proc.Nice;
            case ColCmdline:  return proc.CmdLine;
            default: break;
        }
    }

    // Raw numeric values for sorting
    if (role == Qt::UserRole)
    {
        switch (static_cast<Column>(index.column()))
        {
            case ColPid:      return static_cast<qlonglong>(proc.PID);
            case ColCpu:      return proc.CPUPercent;
            case ColMemRss:   return static_cast<qulonglong>(proc.VMRssKb);
            case ColMemVirt:  return static_cast<qulonglong>(proc.vmSizeKb);
            case ColMemShared:return static_cast<qulonglong>(proc.SharedKb);
            case ColMemText:  return static_cast<qulonglong>(proc.TextKb);
            case ColMemData:  return static_cast<qulonglong>(proc.DataKb);
            case ColIoReads:
                return proc.IOTotalsAvailable
                       ? QVariant::fromValue(static_cast<qlonglong>(proc.IOReadBytes))
                       : QVariant::fromValue(static_cast<qlonglong>(-1));
            case ColIoWrites:
                return proc.IOTotalsAvailable
                       ? QVariant::fromValue(static_cast<qlonglong>(proc.IOWriteBytes))
                       : QVariant::fromValue(static_cast<qlonglong>(-1));
            case ColIoReadsPerSec:
                return proc.IORatesAvailable
                       ? QVariant::fromValue(proc.IOReadBps)
                       : QVariant::fromValue(-1.0);
            case ColIoWritesPerSec:
                return proc.IORatesAvailable
                       ? QVariant::fromValue(proc.IOWriteBps)
                       : QVariant::fromValue(-1.0);
            case ColThreads:  return proc.Threads;
            case ColPriority: return proc.Priority;
            case ColNice:     return proc.Nice;
            case ColMemPrivate: return static_cast<qulonglong>(proc.PrivateKb());
            default:          return this->data(index, Qt::DisplayRole);
        }
    }

    if (role == Qt::TextAlignmentRole)
    {
        switch (static_cast<Column>(index.column()))
        {
            case ColPid:
            case ColCpu:
            case ColMemPrivate:
            case ColMemRss:
            case ColMemVirt:
            case ColMemShared:
            case ColMemText:
            case ColMemData:
            case ColIoReads:
            case ColIoWrites:
            case ColIoReadsPerSec:
            case ColIoWritesPerSec:
            case ColThreads:
            case ColPriority:
            case ColNice:
                return QVariant(Qt::AlignRight | Qt::AlignVCenter);
            default:
                return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    return {};
}

QVariant ProcessModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    if (section < 0 || section >= ColCount)
        return {};
    if (this->m_win11Names)
    {
        // The names of Windows 11's Details page [TM11]
        switch (static_cast<Column>(section))
        {
            case ColName:       return tr("Name");
            case ColUser:       return tr("User name");
            case ColState:      return tr("Status");
            case ColMemPrivate: return tr("Memory (active private working set)");
            default:            break;
        }
    }
    return columnHeader(static_cast<Column>(section));
}

void ProcessModel::SetWin11Names(bool on)
{
    if (this->m_win11Names == on)
        return;
    this->m_win11Names = on;
    emit this->headerDataChanged(Qt::Horizontal, 0, ColCount - 1);
    if (!this->m_processes.isEmpty())
        emit this->dataChanged(this->index(0, ColState), this->index(this->m_processes.size() - 1, ColState));
}

Qt::ItemFlags ProcessModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

// ── Refresh ───────────────────────────────────────────────────────────────────

void ProcessModel::Refresh()
{
    QList<Process> fresh = this->RefreshSnapshot();

    this->SetProcesses(fresh);
}

void ProcessModel::SetProcesses(const QList<Process> &processes)
{
    QList<Process> sortedProcesses = processes;
    std::sort(sortedProcesses.begin(), sortedProcesses.end(), lessThanIdentity);

    int row = 0;
    while (row < this->m_processes.size() || row < sortedProcesses.size())
    {
        if (row >= this->m_processes.size())
        {
            const int insertFirst = row;
            int insertLast = insertFirst;
            while (insertLast + 1 < sortedProcesses.size())
                ++insertLast;

            this->beginInsertRows(QModelIndex(), insertFirst, insertLast);
            for (int i = insertFirst; i <= insertLast; ++i)
                this->m_processes.insert(i, sortedProcesses.at(i));
            this->endInsertRows();
            break;
        }

        if (row >= sortedProcesses.size())
        {
            const int removeFirst = row;
            const int removeLast = this->m_processes.size() - 1;
            this->beginRemoveRows(QModelIndex(), removeFirst, removeLast);
            while (this->m_processes.size() > removeFirst)
                this->m_processes.removeAt(removeFirst);
            this->endRemoveRows();
            break;
        }

        const Process::Identity currentId = this->m_processes.at(row).GetIdentity();
        const Process::Identity incomingId = sortedProcesses.at(row).GetIdentity();

        if (currentId == incomingId)
        {
            if (!processDataEquals(this->m_processes.at(row), sortedProcesses.at(row)))
            {
                this->m_processes[row] = sortedProcesses.at(row);
                emit dataChanged(this->index(row, 0),
                                 this->index(row, ColCount - 1),
                                 { Qt::DisplayRole, Qt::DecorationRole, Qt::UserRole, Qt::TextAlignmentRole });
            }
            ++row;
            continue;
        }

        if (currentId < incomingId)
        {
            int removeLast = row;
            while (removeLast + 1 < this->m_processes.size()
                   && this->m_processes.at(removeLast + 1).GetIdentity() < incomingId)
            {
                ++removeLast;
            }

            this->beginRemoveRows(QModelIndex(), row, removeLast);
            for (int i = removeLast; i >= row; --i)
                this->m_processes.removeAt(i);
            this->endRemoveRows();
            continue;
        }

        int insertLast = row;
        while (insertLast + 1 < sortedProcesses.size()
               && sortedProcesses.at(insertLast + 1).GetIdentity() < currentId)
        {
            ++insertLast;
        }

        this->beginInsertRows(QModelIndex(), row, insertLast);
        for (int i = row; i <= insertLast; ++i)
            this->m_processes.insert(i, sortedProcesses.at(i));
        this->endInsertRows();
    }
}

QList<Process> ProcessModel::RefreshSnapshot()
{
    // Read total elapsed CPU jiffies (all CPUs, all states) from /proc/stat.
    // Using the actual CPU time budget as the denominator — rather than wall
    // clock time — matches htop's approach and gives accurate results even
    // when the timer fires slightly early or late.
    const quint64 totalJiffies = Proc::ReadTotalCpuJiffies();
    const quint64 periodJiffies =
        (this->m_prevCpuTotalTicks > 0 && totalJiffies > this->m_prevCpuTotalTicks)
        ? (totalJiffies - this->m_prevCpuTotalTicks) : 0;

    Process::LoadOptions opts;
    opts.IncludeKernelTasks = this->m_showKernelTasks;
    opts.IncludeOtherUsers  = this->m_showOtherUsersProcs;
    opts.MyUID              = this->m_myUid;
    opts.CollectIOMetrics   = this->m_ioMetricsEnabled;
    opts.IsSuperuser        = CFG->IsSuperuser;
    opts.EffectiveUID       = CFG->EUID;
    QList<Process> fresh = Process::LoadAll(opts);

    // Calculate CPU% per process: (delta process ticks) / (period per CPU) * 100
    if (periodJiffies > 0)
    {
        const double periodPerCpu =
            static_cast<double>(periodJiffies) / this->m_numCpus;

        for (Process &proc : fresh)
        {
            if (this->m_prevTicks.contains(proc.PID))
            {
                const quint64 prevTicks = this->m_prevTicks.value(proc.PID);
                if (proc.CPUTicks >= prevTicks)
                {
                    const double pct = static_cast<double>(proc.CPUTicks - prevTicks) / periodPerCpu * 100.0;
                    // Cap at 100 % × num_cpus (matches htop's MINIMUM() clamp)
                    proc.CPUPercent = qMin(pct, 100.0 * this->m_numCpus);
                }
            }
        }
    }

    const qint64 ioElapsedMs = this->m_ioMetricsEnabled
                               ? (this->m_prevIoSampleTimer.isValid() ? this->m_prevIoSampleTimer.restart() : -1)
                               : -1;
    if (this->m_ioMetricsEnabled && !this->m_prevIoSampleTimer.isValid())
        this->m_prevIoSampleTimer.start();

    if (this->m_ioMetricsEnabled && ioElapsedMs > 0)
    {
        const double elapsedSec = static_cast<double>(ioElapsedMs) / 1000.0;
        for (Process &proc : fresh)
        {
            if (!proc.IOTotalsAvailable)
                continue;
            if (!this->m_prevIoReadBytes.contains(proc.PID) || !this->m_prevIoWriteBytes.contains(proc.PID))
                continue;

            const quint64 prevReadBytes = this->m_prevIoReadBytes.value(proc.PID);
            const quint64 prevWriteBytes = this->m_prevIoWriteBytes.value(proc.PID);
            if (proc.IOReadBytes < prevReadBytes || proc.IOWriteBytes < prevWriteBytes)
                continue;

            proc.IOReadBps = static_cast<double>(proc.IOReadBytes - prevReadBytes) / elapsedSec;
            proc.IOWriteBps = static_cast<double>(proc.IOWriteBytes - prevWriteBytes) / elapsedSec;
            proc.IORatesAvailable = true;
        }
    }

    // Store snapshots for next sample
    this->m_prevTicks.clear();
    for (const Process &proc : fresh)
        this->m_prevTicks.insert(proc.PID, proc.CPUTicks);
    this->m_prevCpuTotalTicks = totalJiffies;

    if (this->m_ioMetricsEnabled)
    {
        this->m_prevIoReadBytes.clear();
        this->m_prevIoWriteBytes.clear();
        for (const Process &proc : fresh)
        {
            if (!proc.IOTotalsAvailable)
                continue;
            this->m_prevIoReadBytes.insert(proc.PID, proc.IOReadBytes);
            this->m_prevIoWriteBytes.insert(proc.PID, proc.IOWriteBytes);
        }
        if (!this->m_prevIoSampleTimer.isValid())
            this->m_prevIoSampleTimer.start();
    }

    return fresh;
}

void ProcessModel::SetIOMetricsEnabled(bool enabled)
{
    if (this->m_ioMetricsEnabled == enabled)
        return;

    this->m_ioMetricsEnabled = enabled;
    this->FlushIOMetrics();
}

void ProcessModel::FlushIOMetrics()
{
    this->m_prevIoReadBytes.clear();
    this->m_prevIoWriteBytes.clear();
    this->m_prevIoSampleTimer.invalidate();
}

// ── Helpers ───────────────────────────────────────────────────────────────────

QString ProcessModel::columnHeader(Column col)
{
    switch (col)
    {
        case ColPid:      return tr("PID");
        case ColName:     return tr("Image Name");
        case ColUser:     return tr("User Name");
        case ColState:    return tr("State");
        case ColCpu:      return tr("CPU");
        case ColMemRss:   return tr("Working Set (Memory)");
        case ColMemVirt:  return tr("Virtual Size");
        case ColMemShared:return tr("Shared Memory");
        case ColMemText:  return tr("Code Size");
        case ColMemData:  return tr("Data Size");
        case ColIoReads:  return tr("I/O Read Bytes");
        case ColIoWrites: return tr("I/O Write Bytes");
        case ColIoReadsPerSec: return tr("I/O Read Bytes/s");
        case ColIoWritesPerSec:return tr("I/O Write Bytes/s");
        case ColThreads:  return tr("Threads");
        case ColPriority: return tr("Base Pri");
        case ColNice:     return tr("Nice");
        case ColCmdline:  return tr("Command Line");
        case ColMemPrivate: return tr("Memory (Private Working Set)");
        case ColDescription: return tr("Description");
        default:          return {};
    }
}
