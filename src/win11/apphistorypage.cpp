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
#include <QComboBox>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QMessageBox>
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
                setAccessibleName(caption + QStringLiteral(". ") + link);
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
    auto *retention = new QComboBox(this);
    retention->setAccessibleName(tr("Usage history retention"));
    retention->addItem(tr("This session only"), 0);
    for (int days : {1, 7, 30, 90})
        retention->addItem(tr("Keep usage for %1 days").arg(days), days);
    const int index = retention->findData(QSettings().value("Usage/Days", 30).toInt());
    retention->setCurrentIndex(index < 0 ? 3 : index);
    m_retention = retention->currentData().toInt();
    loadUsage();
    connect(retention, &QComboBox::activated, this, [this, retention](int) {
        const int next = retention->currentData().toInt();
        if (next < m_retention && QMessageBox::question(this, tr("Usage history"),
            tr("Delete stored history outside the new retention period?")) != QMessageBox::Yes)
        {
            retention->setCurrentIndex(retention->findData(m_retention));
            return;
        }
        m_retention = next;
        QSettings().setValue("Usage/Days", next);
        if (!next)
            m_days.clear();
        pruneUsage();
        m_dirty = true;
        saveUsage();
        RefreshNow();
    });
    layout->addWidget(retention);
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
    using Consumer = OS::ProcessRefreshService::Consumer;
    if (consumer == int(Consumer::Win11AppHistory))
    {
        if (token != m_token)
            return;
        m_inFlight = false;
    }
    else if (consumer != int(Consumer::Win11Processes) && consumer != int(Consumer::Win11Users))
        return;
    rebuild(processes);
}

AppHistoryPage::~AppHistoryPage()
{
    saveUsage();
}

void AppHistoryPage::pruneUsage()
{
    const auto cutoff = QDate::currentDate().addDays(1 - qMax(1, m_retention));
    while (m_retention && !m_days.isEmpty() && m_days.firstKey() < cutoff)
    {
        m_days.erase(m_days.begin());
        m_dirty = true;
    }
    m_since = m_days.isEmpty() ? QDateTime::currentDateTime() : m_days.firstKey().startOfDay();
}

void AppHistoryPage::loadUsage()
{
    if (!m_retention)
        return;
    const auto rows = QJsonDocument::fromJson(QSettings().value("Usage/Totals").toByteArray()).array();
    for (const auto &row : rows)
    {
        const auto fields = row.toArray();
        if (fields.size() != 7)
            continue;
        const QDate day = QDate::fromString(fields.at(0).toString(), Qt::ISODate);
        if (!day.isValid() || day > QDate::currentDate())
            continue;
        m_days[day][fields.at(1).toString()] = {fields.at(2).toString(), fields.at(3).toString(),
            quint64(fields.at(4).toInteger()), fields.at(5).toDouble(), fields.at(6).toDouble()};
    }
    pruneUsage();
}

void AppHistoryPage::saveUsage()
{
    if (!m_dirty)
        return;
    QSettings settings;
    QJsonArray rows;
    if (m_retention)
        for (auto day = m_days.cbegin(); day != m_days.cend(); ++day)
            for (auto it = day->cbegin(); it != day->cend(); ++it)
                rows.append(QJsonArray{day.key().toString(Qt::ISODate), it.key(), it->Name, it->Icon,
                                       qint64(it->Ticks), it->Read, it->Written});
    if (rows.isEmpty())
        settings.remove("Usage/Totals");
    else
        settings.setValue("Usage/Totals", QJsonDocument(rows).toJson(QJsonDocument::Compact));
    settings.sync();
    m_dirty = settings.status() != QSettings::NoError;
    m_saveFailed = m_dirty;
    updateCaption();
    m_flush.start();
}

void AppHistoryPage::rebuild(const QList<OS::Process> &processes)
{
    QList<OS::Process> list = processes;
    m_registry->Annotate(list);
    pruneUsage();
    const bool deleting = m_deletePending;
    m_deletePending = false;
    QHash<ProcessKey, Used> baseline;
    const auto today = QDate::currentDate();
    for (const OS::Process &p : std::as_const(list))
    {
        if (p.UID != ::getuid() || p.Description.isEmpty())
            continue;
        const ProcessKey key(p.PID, p.StartTimeTicks);
        const auto before = m_baseline.value(key);
        Used now {p.CPUTicks, p.IOReadBytes, p.IOWriteBytes, p.IOTotalsAvailable};
        baseline.insert(key, now);
        if (deleting)
            continue;
        // Do not recount a running process on every launch of Task Manager.
        const auto id = p.Name + QChar(0x1f) + p.Description;
        auto &u = m_days[today][id];
        u.Name = p.Description;
        u.Icon = p.IconName;
        if (!m_initialized)
            continue;
        const auto ticks = now.Ticks - qMin(now.Ticks, before.Ticks);
        const bool usable = now.HasIO && (before.HasIO || !m_baseline.contains(key));
        const auto read = usable ? now.Read - qMin(now.Read, before.Read) : 0;
        const auto written = usable ? now.Written - qMin(now.Written, before.Written) : 0;
        u.Ticks += ticks;
        u.Read += double(read);
        u.Written += double(written);
        m_dirty |= ticks || read || written;
    }
    m_initialized = true;
    m_baseline.swap(baseline);
    if (!m_flush.isValid() || m_flush.elapsed() >= 15000)
        saveUsage();
    if (!m_active)
        return;
    updateCaption();
    QHash<QString, Usage> apps;
    for (const auto &day : std::as_const(m_days))
        for (auto it = day.cbegin(); it != day.cend(); ++it)
        {
            auto &u = apps[it.key()];
            u.Name = it->Name;
            u.Icon = it->Icon;
            u.Ticks += it->Ticks;
            u.Read += it->Read;
            u.Written += it->Written;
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
        const QString &name = it->Name;
        const Usage &u = it.value();
        seen.insert(it.key());
        QTreeWidgetItem *item = this->m_items.value(it.key());
        if (!item)
        {
            item = new Item();
            for (int c : { int(ColCpuTime), int(ColDiskRead), int(ColDiskWritten) })
                item->setData(c, Qt::TextAlignmentRole, static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
            this->m_tree->addTopLevelItem(item);
            this->m_items.insert(it.key(), item);
            item->setToolTip(ColName, it.key().section(QChar(0x1f), 0, 0));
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
    if (QMessageBox::question(this, tr("Usage history"), tr("Delete all recorded usage history?")) != QMessageBox::Yes)
        return;
    m_days.clear();
    m_items.clear();
    m_tree->clear();
    m_dirty = true;
    pruneUsage();
    saveUsage();
    this->m_deletePending = true;
    this->RefreshNow();
}

void AppHistoryPage::updateCaption()
{
    const QString caption = this->m_since.isValid()
        ? tr("Observed usage since %1").arg(QLocale().toString(this->m_since.date(), QLocale::ShortFormat))
        : tr("Usage observed by Task Manager");
    this->m_note->SetTexts(m_saveFailed ? tr("Could not save usage history") : caption, tr("Delete usage history"));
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

void AppHistoryPage::SaveSettings()
{
    saveUsage();
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    s.setValue(QLatin1String(SETTINGS_HEADER), this->m_header->saveState());
    s.endGroup();
}
