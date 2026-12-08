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

#include "apphistorypage.h"

#include "win11widgets.h"
#include "../configuration.h"
#include "../os/appregistry.h"

#include <QHeaderView>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QStyleOptionFocusRect>
#include <QSettings>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

#include <unistd.h>

using namespace Win11;

namespace Win11
{
    //! The caption above the list and its link, where Windows 11 has them
    //! [TM11]. The link underlines under the pointer, as Windows 7's do.
    class HistoryNote : public QWidget
    {
        public:
            explicit HistoryNote(QWidget *parent) : QWidget(parent)
            {
                this->setFont(UiFont(this, Metrics::TextSize));
                this->setFixedHeight(Px(this, Metrics::HistoryNote));
                this->setMouseTracking(true);
                this->setFocusPolicy(Qt::TabFocus);
            }

            void SetTexts(const QString &caption, const QString &link)
            {
                this->m_caption = caption;
                this->m_link = link;
                this->update();
            }

            std::function<void()> Activated;

        protected:
            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                p.setPen(this->palette().color(QPalette::WindowText));
                const QRect line(Px(this, Metrics::NoteLeft), 0, this->width() - Px(this, Metrics::NoteLeft + Metrics::NoteRight), this->height());
                DrawTextAt(p, line, Px(this, Metrics::HistoryCaptionBaseline), Qt::AlignLeft, this->m_caption);
                QFont font = this->font();
                font.setUnderline(this->m_hover);
                p.setFont(font);
                p.setPen(Colors::Link());
                const QRect link = this->linkRect();
                p.drawText(QPoint(link.left(), Px(this, Metrics::HistoryLinkBaseline)), this->m_link);
                if (this->hasFocus())
                {
                    QStyleOptionFocusRect focus;
                    focus.initFrom(this);
                    focus.rect = link.adjusted(-2, 0, 2, 0);
                    this->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &p, this);
                }
            }

            void mouseMoveEvent(QMouseEvent *event) override
            {
                this->setHover(this->linkRect().contains(event->position().toPoint()));
            }

            void leaveEvent(QEvent *) override
            {
                this->setHover(false);
            }

            void mouseReleaseEvent(QMouseEvent *event) override
            {
                if (event->button() == Qt::LeftButton && this->linkRect().contains(event->position().toPoint()) && this->Activated)
                    this->Activated();
            }

            void keyPressEvent(QKeyEvent *event) override
            {
                if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) && this->Activated)
                {
                    this->Activated();
                    return;
                }
                QWidget::keyPressEvent(event);
            }

        private:
            QRect linkRect() const
            {
                const QFontMetrics fm(this->font());
                const int baseline = Px(this, Metrics::HistoryLinkBaseline);
                return QRect(Px(this, Metrics::NoteLeft), baseline - fm.ascent(), fm.horizontalAdvance(this->m_link), fm.height());
            }

            void setHover(bool hover)
            {
                if (this->m_hover == hover)
                    return;
                this->m_hover = hover;
                this->setCursor(hover ? Qt::PointingHandCursor : Qt::ArrowCursor);
                this->update();
            }

            QString m_caption;
            QString m_link;
            bool    m_hover { false };
    };
}

namespace
{
    const int RoleSort = Qt::UserRole + 20;
    const int RoleSearch = Qt::UserRole + 22;

    // Renamed with the Windows 11 widths: older states do not apply
    const char SETTINGS_HEADER[] = "Win11AppHistoryColumns";

    class Item : public QTreeWidgetItem
    {
        public:
            Item() : QTreeWidgetItem(QTreeWidgetItem::UserType)
            {
            }

            bool operator<(const QTreeWidgetItem &other) const override
            {
                const int column = this->treeWidget() ? this->treeWidget()->sortColumn() : 0;
                const QVariant a = this->data(column, RoleSort);
                const QVariant b = other.data(column, RoleSort);
                if (a.typeId() == QMetaType::QString || b.typeId() == QMetaType::QString)
                    return QString::localeAwareCompare(a.toString(), b.toString()) < 0;
                return a.toDouble() < b.toDouble();
            }
    };

    //! Windows' CPU time: hours:minutes:seconds
    QString cpuTimeText(qint64 seconds)
    {
        return QStringLiteral("%1:%2:%3").arg(seconds / 3600)
                                          .arg((seconds / 60) % 60, 2, 10, QLatin1Char('0'))
                                          .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }

    QString megabytesText(double bytes)
    {
        const double mb = bytes / (1024.0 * 1024.0);
        if (mb < 0.05)
            return QStringLiteral("0 MB");
        return QLocale().toString(mb, 'f', 1) + QStringLiteral(" MB");
    }
}

AppHistoryPage::AppHistoryPage(OS::ProcessRefreshService *service, OS::AppRegistry *registry, QWidget *parent)
    : QWidget(parent), m_service(service), m_registry(registry)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Windows 11: "Resource usage since <date> for current user and system
    // accounts." and "Delete usage history"
    this->m_note = new HistoryNote(this);
    this->m_note->Activated = [this]() { this->DeleteHistory(); };
    layout->addWidget(this->m_note);
    this->updateCaption();

    this->m_tree = new ListTree(this);
    this->m_tree->setColumnCount(ColCount);
    this->m_tree->setHeaderLabels({ tr("Name"), tr("CPU time"), tr("Disk read"), tr("Disk written") });
    this->m_tree->SetEmptyText(tr("No data"));
    this->m_header = TotalsHeader::Install(this->m_tree);
    this->m_header->SetMetrics(Metrics::ShortHeader, Metrics::ShortHeaderNameBaseline);
    this->m_header->setStretchLastSection(false);
    for (int c : { int(ColCpuTime), int(ColDiskRead), int(ColDiskWritten) })
        this->m_header->SetNumeric(c);
    this->m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(this->m_tree, 1);

    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    const QByteArray state = s.value(QLatin1String(SETTINGS_HEADER)).toByteArray();
    s.endGroup();
    if (state.isEmpty() || !this->m_header->restoreState(state))
    {
        // Windows 11's widths [TM11]
        this->m_header->resizeSection(ColName, Px(this, 198));
        for (int c : { int(ColCpuTime), int(ColDiskRead), int(ColDiskWritten) })
            this->m_header->resizeSection(c, Px(this, 107));
        this->m_tree->sortByColumn(ColName, Qt::AscendingOrder);
    }
    this->m_tree->setSortingEnabled(true);

    this->m_timer = new QTimer(this);
    this->m_timer->setInterval(CFG->RefreshRateMs);
    connect(this->m_timer, &QTimer::timeout, this, [this]() { this->startRefresh(); });
    connect(this->m_service, &OS::ProcessRefreshService::snapshotReady, this, &AppHistoryPage::onSnapshot);
}

void AppHistoryPage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    if (!active)
    {
        this->m_timer->stop();
        return;
    }
    this->startRefresh(true);
    this->m_timer->start();
}

void AppHistoryPage::SetInterval(int ms)
{
    this->m_timer->setInterval(ms);
}

void AppHistoryPage::RefreshNow()
{
    this->startRefresh(true);
}

void AppHistoryPage::startRefresh(bool force)
{
    if ((CFG->RefreshPaused && !force) || this->m_inFlight)
        return;
    this->m_inFlight = true;
    ++this->m_token;
    OS::Process::LoadOptions options;
    options.IncludeKernelTasks = false;
    options.IncludeOtherUsers = false;
    options.MyUID = ::getuid();
    options.CollectIOMetrics = true;
    options.IsSuperuser = CFG->IsSuperuser;
    options.EffectiveUID = CFG->EUID;
    this->m_service->RequestSnapshot(OS::ProcessRefreshService::Consumer::Win11AppHistory, this->m_token, options);
}

void AppHistoryPage::onSnapshot(int consumer, quint64 token, const QList<OS::Process> &processes, int, qlonglong)
{
    if (consumer != static_cast<int>(OS::ProcessRefreshService::Consumer::Win11AppHistory) || token != this->m_token)
        return;
    this->m_inFlight = false;
    if (this->m_active)
        this->rebuild(processes);
}

void AppHistoryPage::rebuild(const QList<OS::Process> &processes)
{
    QList<OS::Process> list = processes;
    this->m_registry->Annotate(list);

    // One row per application: the user's processes that belong to one
    struct Usage
    {
        QString Icon;
        quint64 Ticks { 0 };
        double  Read { 0.0 };
        double  Written { 0.0 };
    };
    QHash<QString, Usage> apps;
    const uid_t me = ::getuid();
    // After "Delete usage history", what each process had used then is
    // taken off; processes that have ended leave the baseline
    const bool deleting = this->m_deletePending;
    this->m_deletePending = false;
    QHash<ProcessKey, Used> baseline;
    for (const OS::Process &p : std::as_const(list))
    {
        if (p.UID != me || p.Description.isEmpty())
            continue;
        const ProcessKey key(p.PID, p.StartTimeTicks);
        Used before;
        if (deleting)
            before = { p.CPUTicks, p.IOReadBytes, p.IOWriteBytes };
        else
            before = this->m_baseline.value(key);
        if (deleting || this->m_baseline.contains(key))
            baseline.insert(key, before);
        Usage &u = apps[p.Description];
        if (u.Icon.isEmpty())
            u.Icon = p.IconName;
        u.Ticks += p.CPUTicks - qMin(p.CPUTicks, before.Ticks);
        u.Read += double(p.IOReadBytes - qMin(p.IOReadBytes, before.Read));
        u.Written += double(p.IOWriteBytes - qMin(p.IOWriteBytes, before.Written));
    }
    this->m_baseline.swap(baseline);
    if (deleting)
    {
        this->m_since = QDateTime::currentDateTime();
        this->updateCaption();
    }

    // Shades relative to the app that used the most (a choice, docs/windows7.md)
    static const long ticksPerSecond = qMax(1L, sysconf(_SC_CLK_TCK));
    double maxTicks = 1.0;
    double maxRead = 1.0;
    double maxWritten = 1.0;
    for (const Usage &u : std::as_const(apps))
    {
        maxTicks = qMax(maxTicks, double(u.Ticks));
        maxRead = qMax(maxRead, u.Read);
        maxWritten = qMax(maxWritten, u.Written);
    }

    const bool sorting = this->m_tree->isSortingEnabled();
    this->m_tree->setSortingEnabled(false);
    QSet<QString> seen;
    for (auto it = apps.cbegin(); it != apps.cend(); ++it)
    {
        const QString &name = it.key();
        const Usage &u = it.value();
        seen.insert(name);
        QTreeWidgetItem *item = this->m_items.value(name);
        if (!item)
        {
            item = new Item();
            for (int c : { int(ColCpuTime), int(ColDiskRead), int(ColDiskWritten) })
                item->setData(c, Qt::TextAlignmentRole, static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
            this->m_tree->addTopLevelItem(item);
            this->m_items.insert(name, item);
        }
        const qint64 seconds = qint64(u.Ticks / quint64(ticksPerSecond));
        item->setText(ColName, name);
        item->setIcon(ColName, this->m_registry->IconFor(u.Icon));
        item->setText(ColCpuTime, cpuTimeText(seconds));
        item->setText(ColDiskRead, megabytesText(u.Read));
        item->setText(ColDiskWritten, megabytesText(u.Written));
        item->setData(ColName, RoleSort, name.toLower());
        item->setData(ColCpuTime, RoleSort, double(u.Ticks));
        item->setData(ColDiskRead, RoleSort, u.Read);
        item->setData(ColDiskWritten, RoleSort, u.Written);
        item->setData(ColCpuTime, HeatRole, double(u.Ticks) / maxTicks * 0.5);
        item->setData(ColDiskRead, HeatRole, u.Read / maxRead * 0.5);
        item->setData(ColDiskWritten, HeatRole, u.Written / maxWritten * 0.5);
        item->setData(0, RoleSearch, name.toLower());
    }
    for (auto it = this->m_items.begin(); it != this->m_items.end();)
    {
        if (!seen.contains(it.key()))
        {
            delete it.value();
            it = this->m_items.erase(it);
        } else
        {
            ++it;
        }
    }
    this->applyFilter();
    this->m_tree->setSortingEnabled(sorting);
}

void AppHistoryPage::DeleteHistory()
{
    // Counting starts again with the next snapshot
    this->m_deletePending = true;
    this->RefreshNow();
}

void AppHistoryPage::updateCaption()
{
    const QString caption = this->m_since.isValid()
        ? tr("Resource usage since %1 for the current user account.").arg(QLocale().toString(this->m_since, QLocale::ShortFormat))
        : tr("Resource usage of the running apps since they started, for the current user account.");
    this->m_note->SetTexts(caption, tr("Delete usage history"));
}

void AppHistoryPage::SetFilterText(const QString &text)
{
    this->m_filter = text;
    this->applyFilter();
}

void AppHistoryPage::applyFilter()
{
    const QString needle = this->m_filter.trimmed().toLower();
    for (QTreeWidgetItem *item : std::as_const(this->m_items))
        item->setHidden(!needle.isEmpty() && !item->data(0, RoleSearch).toString().contains(needle));
}

void AppHistoryPage::SaveSettings() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    s.setValue(QLatin1String(SETTINGS_HEADER), this->m_header->saveState());
    s.endGroup();
}
