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

#include "processespage.h"

#include "win11widgets.h"
#include "../configuration.h"
#include "../metrics.h"
#include "../os/appregistry.h"
#include "../win7/kwinwindows.h"
#include "../win7/processactions.h"
#include "../win7/userspage.h"

#include <QAction>
#include <QFileInfo>
#include <QHeaderView>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <pwd.h>
#include <unistd.h>

using namespace Win11;

namespace
{
    enum Kind { KindGroup = 0, KindApp, KindSet, KindProcess, KindUser };
    enum Group { GroupApps = 0, GroupBackground, GroupSystem };

    // Data of a row, kept in its first column
    const int RoleKind = Qt::UserRole;          // Kind
    const int RolePids = Qt::UserRole + 1;      // every process of the row
    const int RoleSeen = Qt::UserRole + 2;      // rebuild that last touched the row
    const int RoleGroup = Qt::UserRole + 3;     // Group
    const int RoleTitle = Qt::UserRole + 4;     // heading text
    const int RoleOwn = Qt::UserRole + 5;       // a process of the current user
    const int RoleLow = Qt::UserRole + 6;       // Low priority, i.e. Efficiency mode
    const int RoleSearch = Qt::UserRole + 7;    // what the search box looks in
    const int RoleName = Qt::UserRole + 8;      // name for questions ("Do you want to end ...")
    const int RoleSessions = Qt::UserRole + 9;  // a user's login sessions (Users page)
    // Data of every column
    const int RoleSort = Qt::UserRole + 20;     // value sorted by
    const int RoleHeat = HeatRole;              // share of the machine, for the heat map

    // Renamed with the Windows 11 widths: older states do not apply
    const char SETTINGS_HEADER[] = "Win11ProcessColumns";
    const char SETTINGS_USERS_HEADER[] = "Win11UserColumns";
    const char SETTINGS_GROUP[] = "Win11GroupByType";

    //! Windows 11's widths of the columns, separator included [TM11]
    int defaultWidth(int column, bool users)
    {
        switch (column)
        {
            case ProcessesPage::ColName:        return users ? 215 : 234;
            case ProcessesPage::ColStatus:      return 120;
            case ProcessesPage::ColTcp:         return 115;
            case ProcessesPage::ColType:        return 150;
            case ProcessesPage::ColPid:         return 50;
            case ProcessesPage::ColProcessName: return 200;
            case ProcessesPage::ColCommandLine: return 260;
            default:                            return 73;   // CPU, Memory, Disk
        }
    }

    QString keyOf(const OS::Process &p)
    {
        return p.Description.isEmpty() ? p.Name : p.Description;
    }

    QString cpuText(double percent)
    {
        // Windows 11: "0%" when idle, one decimal otherwise
        if (percent < 0.05)
            return QStringLiteral("0%");
        return QLocale().toString(percent, 'f', 1) + QLatin1Char('%');
    }

    QString memoryText(quint64 kb)
    {
        return QLocale().toString(double(kb) / 1024.0, 'f', 1) + QStringLiteral(" MB");
    }

    QString diskText(double bytesPerSecond)
    {
        const double mb = bytesPerSecond / (1024.0 * 1024.0);
        if (mb < 0.05)
            return QStringLiteral("0 MB/s");
        return QLocale().toString(mb, 'f', 1) + QStringLiteral(" MB/s");
    }

    //! Rows sort within their group; the groups stay in Windows 11's order
    //! (Apps, Background processes, then the rest) whichever way the list is sorted.
    class Item : public QTreeWidgetItem
    {
        public:
            Item() : QTreeWidgetItem(QTreeWidgetItem::UserType)
            {
            }

            bool operator<(const QTreeWidgetItem &other) const override
            {
                const QTreeWidget *tree = this->treeWidget();
                const int column = tree ? tree->sortColumn() : 0;
                if (this->data(0, RoleKind).toInt() == KindGroup || other.data(0, RoleKind).toInt() == KindGroup)
                {
                    const int a = this->data(0, RoleGroup).toInt();
                    const int b = other.data(0, RoleGroup).toInt();
                    const bool descending = tree && tree->header()->sortIndicatorOrder() == Qt::DescendingOrder;
                    return descending ? a > b : a < b;
                }
                const QVariant a = this->data(column, RoleSort);
                const QVariant b = other.data(column, RoleSort);
                if (a.typeId() == QMetaType::QString || b.typeId() == QMetaType::QString)
                    return QString::localeAwareCompare(a.toString(), b.toString()) < 0;
                return a.toDouble() < b.toDouble();
            }
    };

    //! Rows as ListTree draws them; group headings like Windows 7 Explorer's,
    //! the title over the icons of the rows (a choice, docs/windows7.md).
    class Delegate : public ListDelegate
    {
        public:
            explicit Delegate(ListTree *tree) : ListDelegate(tree)
            {
            }

            void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
            {
                const QModelIndex first = index.siblingAtColumn(0);
                if (first.data(RoleKind).toInt() != KindGroup)
                {
                    ListDelegate::paint(painter, option, index);
                    return;
                }
                if (index.column() != 0)
                    return;
                const int titleLeft = option.rect.left() + Px(this->m_tree, Metrics::RowIconLeft);
                const QRect rect(titleLeft - 20, option.rect.top(), option.rect.right() - titleLeft + 21, option.rect.height());
                PaintGroupHeading(*painter, rect, GroupHeadingFont(option.font), first.data(RoleTitle).toString(),
                                  this->m_tree->isExpanded(first));
            }
    };
}

ProcessesPage::ProcessesPage(OS::ProcessRefreshService *service, OS::AppRegistry *registry, QWidget *parent, Mode mode)
    : QWidget(parent), m_service(service), m_mode(mode), m_registry(registry)
{
    const bool users = mode == ModeUsers;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    this->m_tree = new ListTree(this);
    this->m_tree->setColumnCount(ColCount);
    this->m_tree->setHeaderLabels({ users ? tr("User") : tr("Name"), tr("Status"), tr("CPU"), tr("Memory"), tr("Disk"),
                                    tr("Type"), tr("PID"), tr("Process name"), tr("Command line"), tr("Network (TCP)"), tr("GPU") });
    this->m_header = TotalsHeader::Install(this->m_tree);
    // The Users page's header is 2 px shorter, its names 2 px higher [TM11]
    if (users)
        this->m_header->SetMetrics(Metrics::ListHeader - 2, Metrics::HeaderNameBaseline - 2);
    this->m_header->setStretchLastSection(false);
    this->m_header->setSectionsMovable(true);
    for (int c : { int(ColCpu), int(ColMemory), int(ColDisk), int(ColTcp), int(ColGpu), int(ColPid) })
        this->m_header->SetNumeric(c);
    QAbstractItemDelegate *plain = this->m_tree->itemDelegate();
    this->m_tree->setItemDelegate(new Delegate(this->m_tree));
    delete plain;
    this->m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    this->m_tree->setExpandsOnDoubleClick(true);
    this->m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    this->m_header->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(this->m_tree);
    Win7::OpenKeyboardMenusAtSelection(this->m_tree);

    // Settings: the columns, their widths and order, the sorting, grouping
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    this->m_groupByType = !users && s.value(QLatin1String(SETTINGS_GROUP), true).toBool();
    const QByteArray state = s.value(QLatin1String(users ? SETTINGS_USERS_HEADER : SETTINGS_HEADER)).toByteArray();
    s.endGroup();
    if (state.isEmpty() || !this->m_header->restoreState(state))
    {
        // Windows 11's columns keep their widths; the room right of them stays empty
        for (int c = 0; c < ColCount; ++c)
            this->m_header->resizeSection(c, Px(this, defaultWidth(c, users)));
        for (int c : { int(ColType), int(ColPid), int(ColProcessName), int(ColCommandLine) })
            this->m_header->setSectionHidden(c, true);
        this->m_tree->sortByColumn(ColName, Qt::AscendingOrder);
    }
    this->m_tree->setSortingEnabled(true);

    // View: Group by type, Expand all, Collapse all
    this->m_viewMenu = new QMenu(this);
    this->m_groupAction = this->m_viewMenu->addAction(tr("&Group by type"));
    this->m_groupAction->setCheckable(true);
    this->m_groupAction->setChecked(this->m_groupByType);
    connect(this->m_groupAction, &QAction::toggled, this, &ProcessesPage::setGroupByType);
    this->m_groupAction->setVisible(!users);
    this->m_viewMenu->addSeparator();
    this->m_viewMenu->addAction(tr("&Expand all"), this, [this]() { this->expandAll(true); });
    this->m_viewMenu->addAction(tr("&Collapse all"), this, [this]() { this->expandAll(false); });

    // Delete ends the selected task, as in Windows
    auto *endAction = new QAction(this->m_tree);
    endAction->setShortcut(QKeySequence::Delete);
    endAction->setShortcutContext(Qt::WidgetShortcut);
    this->m_tree->addAction(endAction);
    connect(endAction, &QAction::triggered, this, [this]()
    {
        if (this->CanEndTask())
            this->EndTask();
    });

    this->m_timer = new QTimer(this);
    this->m_timer->setInterval(CFG->RefreshRateMs);
    connect(this->m_timer, &QTimer::timeout, this, [this]() { this->startRefresh(); });
    connect(this->m_service, &OS::ProcessRefreshService::snapshotReady, this, &ProcessesPage::onSnapshot);
    connect(Win7::KWinCallback::Instance(), &Win7::KWinCallback::windowProcesses, this, [this](const QList<qint64> &pids)
    {
        this->m_windowPids = QSet<qint64>(pids.cbegin(), pids.cend());
        this->m_windowPidsKnown = true;
        if (this->m_active && !this->m_snapshot.isEmpty())
            this->rebuild();
    });
    connect(this->m_tree, &QTreeWidget::itemClicked, this, [](QTreeWidgetItem *item, int)
    {
        // A heading folds and unfolds its group, as in Windows 7 Explorer
        if (item->data(0, RoleKind).toInt() == KindGroup)
            item->setExpanded(!item->isExpanded());
    });
    connect(this->m_tree, &QTreeWidget::itemSelectionChanged, this, &ProcessesPage::selectionChanged);
    connect(this->m_tree, &QWidget::customContextMenuRequested, this, &ProcessesPage::showContextMenu);
    connect(this->m_header, &QWidget::customContextMenuRequested, this, &ProcessesPage::showHeaderMenu);
}

// ── Refresh ───────────────────────────────────────────────────────────────────

void ProcessesPage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    if (!active)
    {
        this->m_timer->stop();
        if (this->m_mode == ModeProcesses)
            Win7::KWinWindows::WatchWindowProcesses(false);
        return;
    }
    this->m_kwin = this->m_mode == ModeProcesses && Win7::KWinWindows::Available();
    // KWin says which processes have windows as soon as that changes
    if (this->m_kwin)
        Win7::KWinWindows::WatchWindowProcesses(true);
    this->startRefresh(true);
    this->m_timer->start();
}

OS::ProcessRefreshService::Consumer ProcessesPage::consumer() const
{
    return this->m_mode == ModeUsers ? OS::ProcessRefreshService::Consumer::Win11Users
                                     : OS::ProcessRefreshService::Consumer::Win11Processes;
}

void ProcessesPage::SetInterval(int ms)
{
    this->m_timer->setInterval(ms);
}

void ProcessesPage::RefreshNow()
{
    this->startRefresh(true);
}

void ProcessesPage::startRefresh(bool force)
{
    if (CFG->RefreshPaused && !force)
        return;
    if (this->m_menuOpen || this->m_inFlight)
    {
        this->m_pending = true;
        return;
    }
    this->m_inFlight = true;
    this->m_pending = false;
    ++this->m_token;

    OS::Process::LoadOptions options;
    options.IncludeKernelTasks = false;
    options.IncludeOtherUsers = true;
    options.MyUID = ::getuid();
    options.CollectIOMetrics = !this->m_header->isSectionHidden(ColDisk);
    options.IsSuperuser = CFG->IsSuperuser;
    options.EffectiveUID = CFG->EUID;
    this->m_service->RequestSnapshot(this->consumer(), this->m_token, options);
}

void ProcessesPage::onSnapshot(int consumer, quint64 token, const QList<OS::Process> &processes, int, qlonglong)
{
    if (consumer != static_cast<int>(this->consumer()) || token != this->m_token)
        return;
    this->m_inFlight = false;
    this->m_snapshot = processes;
    this->m_registry->Annotate(this->m_snapshot);
    // The first lists wait (briefly) for KWin to say which processes have windows
    if (this->m_kwin && !this->m_windowPidsKnown && this->m_snapshotsWithoutWindows < 2)
        ++this->m_snapshotsWithoutWindows;
    else if (this->m_active)
        this->rebuild();
    if (this->m_pending)
        this->startRefresh(true);
}

// ── The list ──────────────────────────────────────────────────────────────────

QTreeWidgetItem *ProcessesPage::ensureItem(const QString &key, QTreeWidgetItem *parent, int kind)
{
    QTreeWidgetItem *item = this->m_items.value(key);
    if (item && item->parent() != parent)
    {
        // It moved: a process that opened its first window, a process that
        // got a twin and became a set
        if (QTreeWidgetItem *old = item->parent())
            old->removeChild(item);
        else
            this->m_tree->takeTopLevelItem(this->m_tree->indexOfTopLevelItem(item));
        if (parent)
            parent->addChild(item);
        else
            this->m_tree->addTopLevelItem(item);
    }
    if (!item)
    {
        item = new Item();
        if (parent)
            parent->addChild(item);
        else
            this->m_tree->addTopLevelItem(item);
        this->m_items.insert(key, item);
        if (kind == KindGroup)
        {
            item->setFlags(Qt::ItemIsEnabled);
            item->setFirstColumnSpanned(true);
            item->setExpanded(true);
            item->setData(0, LevelRole, -1);
        } else
        {
            for (int c : { int(ColCpu), int(ColMemory), int(ColDisk), int(ColTcp), int(ColGpu), int(ColPid) })
                item->setData(c, Qt::TextAlignmentRole, static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
        }
    }
    item->setData(0, RoleKind, kind);
    item->setData(0, RoleSeen, this->m_generation);
    // The processes of an app or a set sit one step in; on the Users page,
    // a user's sets one step and their processes two
    if (kind != KindGroup)
    {
        const int level = (parent && parent->data(0, RoleKind).toInt() != KindGroup)
                          ? qMax(0, parent->data(0, LevelRole).toInt()) + 1 : 0;
        if (item->data(0, LevelRole).toInt() != level || !item->data(0, LevelRole).isValid())
            item->setData(0, LevelRole, level);
    }
    return item;
}

void ProcessesPage::clearItems()
{
    this->m_tree->clear();
    this->m_items.clear();
}

void ProcessesPage::rebuild()
{
    if (this->m_menuOpen)
    {
        this->m_pending = true;
        return;
    }
    const uid_t me = ::getuid();
    const QList<OS::Process> &all = this->m_snapshot;

    QHash<qint64, int> index;               // PID -> position in the snapshot
    QHash<qint64, QList<int>> children;     // PID -> positions of its children
    for (int i = 0; i < all.size(); ++i)
    {
        index.insert(all.at(i).PID, i);
        children[all.at(i).PPID].append(i);
    }

    QMap<QString, QList<int>> entries[3];
    if (this->m_mode == ModeProcesses)
    {
        // Apps: the processes with a normal window, climbing to the topmost
        // parent with the same name and user (the launcher of a multi process app)
        QList<int> roots;
        const auto topmost = [&](int i)
        {
            const QString key = keyOf(all.at(i));
            for (;;)
            {
                const int parent = index.value(all.at(i).PPID, -1);
                if (parent < 0 || parent == i || keyOf(all.at(parent)) != key || all.at(parent).UID != all.at(i).UID)
                    return i;
                i = parent;
            }
        };
        if (this->m_kwin && this->m_windowPidsKnown)
        {
            for (qint64 pid : std::as_const(this->m_windowPids))
            {
                const int i = index.value(pid, -1);
                if (i < 0)
                    continue;
                const int root = topmost(i);
                if (!roots.contains(root))
                    roots.append(root);
            }
        } else
        {
            // Without KWin: the user's processes of installed applications
            for (int i = 0; i < all.size(); ++i)
            {
                const OS::Process &p = all.at(i);
                if (p.UID == me && !p.Description.isEmpty() && !p.IconName.isEmpty() && topmost(i) == i)
                    roots.append(i);
            }
        }

        // Each app holds everything started below it, except other apps
        const QSet<int> rootSet(roots.cbegin(), roots.cend());
        QHash<int, int> ownerOf;   // position -> its app's root
        for (int root : std::as_const(roots))
        {
            QList<int> stack { root };
            while (!stack.isEmpty())
            {
                const int i = stack.takeLast();
                if (ownerOf.contains(i))
                    continue;
                ownerOf.insert(i, root);
                for (int child : children.value(all.at(i).PID))
                    if (!rootSet.contains(child))
                        stack.append(child);
            }
        }

        // Apps by name ("Konsole (3)" holds every process of every Konsole
        // window); the rest by name in Background processes (the user's) and
        // System processes (other users')
        for (int root : std::as_const(roots))
        {
            QList<int> &members = entries[GroupApps][keyOf(all.at(root))];
            members.append(root);
            for (auto it = ownerOf.cbegin(); it != ownerOf.cend(); ++it)
                if (it.value() == root && it.key() != root)
                    members.append(it.key());
        }
        for (int i = 0; i < all.size(); ++i)
        {
            if (ownerOf.contains(i))
                continue;
            const int group = all.at(i).UID == me ? GroupBackground : GroupSystem;
            entries[group][keyOf(all.at(i))].append(i);
        }
    }

    // Shares of the machine for the heat map
    const qint64 memTotal = qMax<qint64>(1, ::Metrics::GetMemory()->MemTotalKb());
    const double diskFull = 100.0 * 1024.0 * 1024.0;   // 100 MB/s, a choice (docs/windows7.md)
    const QStringList types = { tr("App"), tr("Background process"), tr("System process") };

    ++this->m_generation;
    const bool sorting = this->m_tree->isSortingEnabled();
    this->m_tree->setSortingEnabled(false);
    this->m_tree->setUpdatesEnabled(false);

    // Fills a row with the sums of its processes
    const auto fill = [&](QTreeWidgetItem *item, const QList<int> &members, int group, const QString &name, bool child)
    {
        double cpu = 0.0;
        double disk = 0.0;
        double tcp = -1, gpu = -1;
        int knownTcp = 0, knownGpu = 0;
        quint64 memory = 0;
        int suspended = 0;
        int low = 0;
        bool own = true;
        bool diskKnown = false;
        QVariantList pids;
        QString search = name;
        for (int i : members)
        {
            const OS::Process &p = all.at(i);
            cpu += OS::Process::Win7CpuValue(p.CPUPercent);
            memory += p.PrivateKb();
            if (p.TcpBps >= 0)
            {
                tcp = qMax(0.0, tcp) + p.TcpBps;
                ++knownTcp;
            }
            if (p.GpuPercent >= 0)
            {
                gpu = qMax(gpu, p.GpuPercent);
                ++knownGpu;
            }
            if (!p.IOPermissionDenied)
            {
                diskKnown = true;
                disk += p.IOReadBps + p.IOWriteBps;
            }
            if (p.State == 'T' || p.State == 't')
                ++suspended;
            if (OS::Process::Win7PriorityOf(p.Priority, p.Nice) == OS::Process::Win7Low)
                ++low;
            own = own && p.UID == me;
            pids.append(qint64(p.PID));
            search += QLatin1Char('\n') + p.Name + QLatin1Char('\n') + QString::number(p.PID) + QLatin1Char('\n') + p.CmdLine;
        }
        const OS::Process &first = all.at(members.first());
        const bool single = members.size() == 1;
        const int count = members.size();

        item->setText(ColName, (count > 1 && !child) ? QStringLiteral("%1 (%2)").arg(name).arg(count) : name);
        item->setIcon(ColName, this->m_registry->IconFor(first.IconName));
        // Windows 11: a pause sign for suspended processes, a leaf for Efficiency mode [B22557]
        QString status;
        if (suspended == count)
            status = tr("Suspended");
        else if (low == count)
            status = tr("Efficiency mode");
        item->setText(ColStatus, status);
        item->setText(ColCpu, cpuText(cpu));
        item->setText(ColMemory, memoryText(memory));
        item->setText(ColDisk, diskKnown ? diskText(disk) : QString());
        item->setText(ColTcp, knownTcp ? tr("%1 Mbps").arg(tcp * 8e-6, 0, 'f', 2) : QStringLiteral("—"));
        item->setText(ColGpu, knownGpu ? tr("%1%").arg(gpu, 0, 'f', 1) : QStringLiteral("—"));
        item->setToolTip(ColTcp, tr("TCP received and acknowledged bytes from ss. %1/%2 processes measured. — means no usable sample.").arg(knownTcp).arg(count));
        item->setToolTip(ColGpu, tr("Busiest observed DRM client engine. %1/%2 processes measured. — means no usable sample.").arg(knownGpu).arg(count));
        item->setData(ColTcp, RoleSort, tcp);
        item->setData(ColGpu, RoleSort, gpu);
        item->setText(ColType, types.at(group));
        item->setText(ColPid, single ? QString::number(first.PID) : QString());
        item->setText(ColProcessName, first.Name);
        item->setText(ColCommandLine, single ? first.CmdLine : QString());

        item->setData(ColName, RoleSort, name.toLower());
        item->setData(ColStatus, RoleSort, status);
        item->setData(ColCpu, RoleSort, cpu);
        item->setData(ColMemory, RoleSort, double(memory));
        item->setData(ColDisk, RoleSort, disk);
        item->setData(ColType, RoleSort, double(group));
        item->setData(ColPid, RoleSort, double(first.PID));
        item->setData(ColProcessName, RoleSort, first.Name.toLower());
        item->setData(ColCommandLine, RoleSort, first.CmdLine.toLower());

        item->setData(ColCpu, RoleHeat, qBound(0.0, cpu / 100.0, 1.0));
        item->setData(ColMemory, RoleHeat, qBound(0.0, double(memory) / double(memTotal), 1.0));
        item->setData(ColDisk, RoleHeat, qBound(0.0, disk / diskFull, 1.0));

        item->setData(0, RolePids, pids);
        item->setData(0, RoleGroup, group);
        item->setData(0, RoleOwn, own);
        item->setData(0, RoleLow, low == count);
        item->setData(0, RoleSearch, search.toLower());
        item->setData(0, RoleName, name);
    };

    const auto processKey = [&](int i)
    {
        return QStringLiteral("p:%1:%2").arg(all.at(i).PID).arg(all.at(i).StartTimeTicks);
    };
    if (this->m_mode == ModeUsers)
    {
        // Each user with the sums of their processes; under the user, their
        // processes by name, a name with several processes as a set
        // Windows lists the signed-in users: the users with a login session;
        // without logind, the people (UID 1000 on, not nobody) running processes
        QHash<uid_t, QStringList> sessions;
        for (const Win7::UsersPage::Session &session : Win7::UsersPage::LoadSessions())
            sessions[session.Uid].append(session.Id);
        const auto listed = [&](uid_t uid)
        {
            return sessions.isEmpty() ? (uid >= 1000 && uid != 65534) : sessions.contains(uid);
        };
        QMap<uid_t, QMap<QString, QList<int>>> byUser;
        for (int i = 0; i < all.size(); ++i)
        {
            if (listed(all.at(i).UID))
                byUser[all.at(i).UID][keyOf(all.at(i))].append(i);
        }
        for (auto user = byUser.cbegin(); user != byUser.cend(); ++user)
        {
            const int group = user.key() == me ? GroupBackground : GroupSystem;
            QList<int> everything;
            for (const QList<int> &members : user.value())
                everything += members;
            const OS::Process &first = all.at(everything.first());
            const QString userName = first.User.isEmpty() ? QString::number(user.key()) : first.User;
            QTreeWidgetItem *row = this->ensureItem(QStringLiteral("u:%1").arg(user.key()), nullptr, KindUser);
            fill(row, everything, group, userName, false);
            row->setIcon(ColName, this->userIcon(user.key(), userName));
            row->setData(0, RoleSessions, sessions.value(user.key()));
            row->setText(ColPid, QString());
            row->setText(ColProcessName, QString());
            row->setText(ColCommandLine, QString());
            for (auto it = user.value().cbegin(); it != user.value().cend(); ++it)
            {
                const QList<int> &members = it.value();
                if (members.size() == 1)
                {
                    fill(this->ensureItem(processKey(members.first()), row, KindProcess), members, group, it.key(), false);
                    continue;
                }
                QTreeWidgetItem *set = this->ensureItem(QStringLiteral("us:%1:%2").arg(user.key()).arg(it.key()), row, KindSet);
                fill(set, members, group, it.key(), false);
                for (int i : members)
                    fill(this->ensureItem(processKey(i), set, KindProcess), { i }, group, all.at(i).Name, true);
            }
        }
    } else
    {
        static const char *const groupPrefix[] = { "a", "b", "s" };
        for (int group = GroupApps; group <= GroupSystem; ++group)
        {
            QTreeWidgetItem *heading = nullptr;
            if (this->m_groupByType)
            {
                heading = this->ensureItem(QStringLiteral("g:%1").arg(group), nullptr, KindGroup);
                heading->setData(0, RoleGroup, group);
            }
            for (auto it = entries[group].cbegin(); it != entries[group].cend(); ++it)
            {
                const QList<int> &members = it.value();
                const QString &name = it.key();
                const QString setKey = QStringLiteral("%1:%2").arg(QLatin1String(groupPrefix[group]), name);
                const auto processKey = [&](int i)
                {
                    return QStringLiteral("p:%1:%2").arg(all.at(i).PID).arg(all.at(i).StartTimeTicks);
                };
                if (members.size() == 1 && group != GroupApps)
                {
                    QTreeWidgetItem *row = this->ensureItem(processKey(members.first()), heading, KindProcess);
                    fill(row, members, group, name, false);
                    continue;
                }
                // An app (even with one process) or a set of processes with one name
                QTreeWidgetItem *row = this->ensureItem(setKey, heading, group == GroupApps ? KindApp : KindSet);
                fill(row, members, group, name, false);
                if (members.size() == 1)
                    continue;
                for (int i : members)
                {
                    QTreeWidgetItem *child = this->ensureItem(processKey(i), row, KindProcess);
                    fill(child, { i }, group, all.at(i).Name, true);
                }
            }
        }
    }

    // Rows nobody touched: their processes ended. A row goes with its parent,
    // so only the outermost are deleted, and they are all found before the
    // first delete: deleting a row deletes its children, whose parent() could
    // not be asked any more (in the hash's order, which differs from run to
    // run, that read freed memory and crashed now and then)
    QList<QTreeWidgetItem *> stale;
    for (auto it = this->m_items.begin(); it != this->m_items.end();)
    {
        if (it.value()->data(0, RoleSeen).toULongLong() != this->m_generation)
        {
            stale.append(it.value());
            it = this->m_items.erase(it);
        } else
        {
            ++it;
        }
    }
    const QSet<QTreeWidgetItem *> staleSet(stale.cbegin(), stale.cend());
    QList<QTreeWidgetItem *> outermost;
    for (QTreeWidgetItem *item : std::as_const(stale))
        if (!staleSet.contains(item->parent()))
            outermost.append(item);
    qDeleteAll(outermost);

    this->applyFilter();
    this->updateTotals();
    this->m_tree->setSortingEnabled(sorting);
    this->m_tree->setUpdatesEnabled(true);
    emit this->selectionChanged();
}

void ProcessesPage::applyFilter()
{
    const QString needle = this->m_filter.trimmed().toLower();
    const auto matches = [&](const QTreeWidgetItem *item)
    {
        return needle.isEmpty() || item->data(0, RoleSearch).toString().contains(needle);
    };
    // A row stays when it or one of its processes matches
    const auto filterEntry = [&](QTreeWidgetItem *entry)
    {
        const bool self = matches(entry);
        bool any = false;
        for (int i = 0; i < entry->childCount(); ++i)
        {
            QTreeWidgetItem *child = entry->child(i);
            const bool show = self || matches(child);
            child->setHidden(!show);
            any = any || show;
        }
        entry->setHidden(!(self || any));
        return self || any;
    };
    const QStringList titles = { tr("Apps (%1)"), tr("Background processes (%1)"), tr("System processes (%1)") };
    for (int i = 0; i < this->m_tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *top = this->m_tree->topLevelItem(i);
        if (top->data(0, RoleKind).toInt() != KindGroup)
        {
            filterEntry(top);
            continue;
        }
        int shown = 0;
        for (int j = 0; j < top->childCount(); ++j)
            if (filterEntry(top->child(j)))
                ++shown;
        top->setData(0, RoleTitle, titles.at(qBound(0, top->data(0, RoleGroup).toInt(), 2)).arg(shown));
        top->setHidden(shown == 0);
    }
}

void ProcessesPage::SetFilterText(const QString &text)
{
    this->m_filter = text;
    this->applyFilter();
}

void ProcessesPage::updateTotals()
{
    // Above the column names: the whole machine [W8]
    const double cpu = qBound(0.0, ::Metrics::GetCPU()->CpuPercent(), 100.0);
    this->m_header->SetTotal(ColCpu, QStringLiteral("%1%").arg(qRound(cpu)), cpu / 100.0);
    Memory *memory = ::Metrics::GetMemory();
    const qint64 total = memory->MemTotalKb();
    const double used = total > 0 ? double(qMax<qint64>(0, total - memory->MemAvailKb())) / double(total) : 0.0;
    this->m_header->SetTotal(ColMemory, QStringLiteral("%1%").arg(qRound(used * 100.0)), used);
    // The disk that is busiest
    double disk = 0.0;
    Storage *storage = ::Metrics::GetStorage();
    for (int i = 0; i < storage->DiskCount(); ++i)
        disk = qMax(disk, storage->FromIndex(i).ActivePct);
    disk = qBound(0.0, disk, 100.0);
    this->m_header->SetTotal(ColDisk, QStringLiteral("%1%").arg(qRound(disk)), disk / 100.0);
}

void ProcessesPage::setGroupByType(bool on)
{
    if (this->m_groupByType == on)
        return;
    this->m_groupByType = on;
    this->clearItems();
    if (!this->m_snapshot.isEmpty())
        this->rebuild();
}

void ProcessesPage::expandAll(bool expand)
{
    for (QTreeWidgetItem *item : std::as_const(this->m_items))
    {
        if (item->data(0, RoleKind).toInt() == KindGroup)
        {
            if (expand)
                item->setExpanded(true);
        } else if (item->childCount() > 0)
        {
            item->setExpanded(expand);
        }
    }
}

// ── Commands ──────────────────────────────────────────────────────────────────

QTreeWidgetItem *ProcessesPage::selectedItem() const
{
    const QList<QTreeWidgetItem *> selected = this->m_tree->selectedItems();
    if (selected.isEmpty() || selected.first()->data(0, RoleKind).toInt() == KindGroup)
        return nullptr;
    return selected.first();
}

QList<pid_t> ProcessesPage::pidsOf(const QTreeWidgetItem *item) const
{
    QList<pid_t> pids;
    if (!item)
        return pids;
    const QVariantList values = item->data(0, RolePids).toList();
    for (const QVariant &v : values)
        pids.append(static_cast<pid_t>(v.toLongLong()));
    return pids;
}

bool ProcessesPage::CanEndTask() const
{
    const QTreeWidgetItem *item = this->selectedItem();
    return item && item->data(0, RoleKind).toInt() != KindUser;
}

bool ProcessesPage::CanDisconnect() const
{
    const QTreeWidgetItem *item = this->selectedItem();
    return item && item->data(0, RoleKind).toInt() == KindUser && !item->data(0, RoleSessions).toStringList().isEmpty();
}

void ProcessesPage::Disconnect()
{
    if (!this->CanDisconnect())
        return;
    // Windows disconnects the session and shows the sign-in screen; locking
    // is the closest a logind session gets (another user's asks for a password)
    for (const QString &id : this->selectedItem()->data(0, RoleSessions).toStringList())
        QProcess::startDetached(QStringLiteral("loginctl"), { QStringLiteral("lock-session"), id });
}

namespace
{
    //! The desktop's user settings: Plasma's Users module, else GNOME's.
    QStringList manageAccountsCommand()
    {
        static const QStringList command = []()
        {
            const QList<QStringList> candidates = {
                { QStringLiteral("systemsettings"), QStringLiteral("kcm_users") },
                { QStringLiteral("kcmshell6"), QStringLiteral("kcm_users") },
                { QStringLiteral("gnome-control-center"), QStringLiteral("users") },
            };
            for (const QStringList &candidate : candidates)
            {
                if (!QStandardPaths::findExecutable(candidate.first()).isEmpty())
                    return candidate;
            }
            return QStringList();
        }();
        return command;
    }
}

bool ProcessesPage::CanManageAccounts()
{
    return !manageAccountsCommand().isEmpty();
}

void ProcessesPage::ManageAccounts()
{
    QStringList command = manageAccountsCommand();
    if (!command.isEmpty())
        QProcess::startDetached(command.takeFirst(), command);
}

QIcon ProcessesPage::userIcon(uid_t uid, const QString &name)
{
    auto it = this->m_userIcons.constFind(uid);
    if (it != this->m_userIcons.cend())
        return it.value();
    QStringList pictures { QStringLiteral("/var/lib/AccountsService/icons/") + name };
    if (const passwd *account = ::getpwuid(uid))
    {
        const QString home = QString::fromLocal8Bit(account->pw_dir);
        pictures << home + QStringLiteral("/.face.icon") << home + QStringLiteral("/.face");
    }
    QIcon icon;
    for (const QString &path : std::as_const(pictures))
    {
        const QFileInfo info(path);
        if (info.isFile() && info.isReadable())
        {
            const QPixmap picture(path);
            if (!picture.isNull())
            {
                icon = QIcon(picture);
                break;
            }
        }
    }
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("user-identity"), QIcon::fromTheme(QStringLiteral("system-users")));
    this->m_userIcons.insert(uid, icon);
    return icon;
}

bool ProcessesPage::CanUseEfficiencyMode() const
{
    // One process, not a group; greyed out for processes we may not change [B22557]
    const QTreeWidgetItem *item = this->selectedItem();
    return item && this->pidsOf(item).size() == 1 && (item->data(0, RoleOwn).toBool() || CFG->IsSuperuser);
}

bool ProcessesPage::EfficiencyModeOn() const
{
    const QTreeWidgetItem *item = this->selectedItem();
    return item && this->pidsOf(item).size() == 1 && item->data(0, RoleLow).toBool();
}

void ProcessesPage::EndTask()
{
    QTreeWidgetItem *item = this->selectedItem();
    if (!item || item->data(0, RoleKind).toInt() == KindUser)
        return;
    const QList<pid_t> pids = this->pidsOf(item);
    if (pids.isEmpty())
        return;
    // Windows 11 ends apps and background processes at once and asks
    // first for system processes
    if (item->data(0, RoleGroup).toInt() == GroupSystem && pids.size() == 1)
        Win7::ProcessActions::EndProcess(this, pids.first(), item->data(0, RoleName).toString());
    else
        Win7::ProcessActions::EndTask(this, pids);
    QTimer::singleShot(400, this, [this]() { this->startRefresh(true); });
}

void ProcessesPage::ToggleEfficiencyMode()
{
    if (!this->CanUseEfficiencyMode())
        return;
    const pid_t pid = this->pidsOf(this->selectedItem()).first();
    // Efficiency mode lowers the base priority to Low [EFF]
    Win7::ProcessActions::SetPriority(this, pid, this->EfficiencyModeOn() ? OS::Process::Win7Normal : OS::Process::Win7Low);
    this->startRefresh(true);
}

void ProcessesPage::showContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = this->m_tree->itemAt(pos);
    if (!item || item->data(0, RoleKind).toInt() == KindGroup)
        return;
    this->m_tree->setCurrentItem(item);
    const int kind = item->data(0, RoleKind).toInt();
    const QList<pid_t> pids = this->pidsOf(item);
    if (pids.isEmpty())
        return;
    if (kind == KindUser)
    {
        // Windows 11: Expand, Disconnect, Manage user accounts
        QMenu menu(this);
        QAction *expand = menu.addAction(item->isExpanded() ? tr("Co&llapse") : tr("E&xpand"));
        menu.setDefaultAction(expand);
        QAction *disconnect = menu.addAction(tr("&Disconnect"));
        disconnect->setEnabled(this->CanDisconnect());
        QAction *manage = menu.addAction(tr("&Manage user accounts"));
        manage->setEnabled(CanManageAccounts());
        QAction *chosen = menu.exec(this->m_tree->viewport()->mapToGlobal(pos));
        if (chosen == expand)
            item->setExpanded(!item->isExpanded());
        else if (chosen == disconnect)
            this->Disconnect();
        else if (chosen == manage)
            ManageAccounts();
        return;
    }

    QMenu menu(this);
    QAction *expand = nullptr;
    if (item->childCount() > 0)
        expand = menu.addAction(item->isExpanded() ? tr("Co&llapse") : tr("E&xpand"));
    QAction *switchTo = nullptr;
    if (kind == KindApp && this->m_kwin)
        switchTo = menu.addAction(tr("&Switch to"));
    if (expand || switchTo)
        menu.setDefaultAction(switchTo ? switchTo : expand);
    QAction *end = menu.addAction(tr("&End task"));
    QAction *efficiency = menu.addAction(tr("Efficiency &mode"));
    efficiency->setCheckable(true);
    efficiency->setChecked(this->EfficiencyModeOn());
    efficiency->setEnabled(this->CanUseEfficiencyMode());
    menu.addSeparator();
    QAction *details = menu.addAction(tr("&Go to details"));
    QAction *location = menu.addAction(tr("&Open file location"));
    QAction *properties = menu.addAction(tr("P&roperties"));

    this->m_menuOpen = true;
    QAction *chosen = menu.exec(this->m_tree->viewport()->mapToGlobal(pos));
    this->m_menuOpen = false;

    if (chosen && chosen == expand)
    {
        item->setExpanded(!item->isExpanded());
    } else if (chosen && chosen == switchTo)
    {
        QList<qint64> list;
        for (pid_t pid : pids)
            list.append(pid);
        Win7::KWinWindows::ActivateProcessWindow(list);
        emit this->switchedTo();
    } else if (chosen == end)
    {
        this->EndTask();
    } else if (chosen == efficiency)
    {
        this->ToggleEfficiencyMode();
    } else if (chosen == details)
    {
        emit this->goToDetailsRequested(pids.first());
    } else if (chosen == location)
    {
        Win7::ProcessActions::OpenFileLocation(pids.first());
    } else if (chosen == properties)
    {
        Win7::ProcessActions::Properties(pids.first());
    }
    if (this->m_pending)
        this->startRefresh(true);
}

void ProcessesPage::showHeaderMenu(const QPoint &pos)
{
    // Every column but Name can be shown or hidden
    QMenu menu(this);
    for (int c = ColStatus; c < ColCount; ++c)
    {
        QAction *a = menu.addAction(this->m_tree->headerItem()->text(c));
        a->setCheckable(true);
        a->setChecked(!this->m_header->isSectionHidden(c));
        a->setData(c);
    }
    QAction *chosen = menu.exec(this->m_header->mapToGlobal(pos));
    if (!chosen)
        return;
    const int column = chosen->data().toInt();
    this->m_header->setSectionHidden(column, !chosen->isChecked());
    if (chosen->isChecked() && this->m_header->sectionSize(column) < Px(this, 40))
        this->m_header->resizeSection(column, Px(this, defaultWidth(column, this->m_mode == ModeUsers)));
    if (column == ColDisk && chosen->isChecked())
        this->startRefresh(true);
}

void ProcessesPage::SaveSettings() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    if (this->m_mode == ModeUsers)
    {
        s.setValue(QLatin1String(SETTINGS_USERS_HEADER), this->m_header->saveState());
    } else
    {
        s.setValue(QLatin1String(SETTINGS_HEADER), this->m_header->saveState());
        s.setValue(QLatin1String(SETTINGS_GROUP), this->m_groupByType);
    }
    s.endGroup();
}
