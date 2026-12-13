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

#include "startuppage.h"
#include "startupimpact.h"
#include <QCheckBox>
#include <QLabel>
#include <QDateTime>
#include <QSignalBlocker>

#include "win11widgets.h"
#include "../win7/processactions.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QHeaderView>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace Win11;

namespace
{
    const int RoleSort = Qt::UserRole + 20;
    const int RoleIndex = Qt::UserRole + 23;   // position in m_entries
    const int RoleSearch = Qt::UserRole + 22;

    // Renamed with the Windows 11 widths: older states do not apply
    const char SETTINGS_HEADER[] = "Win11StartupColumns";
    const char DESKTOP_ENTRY[] = "[Desktop Entry]";

    //! The line above the list where Windows 11 tells the last BIOS time,
    //! at the right [TM11]; empty while the time is unknown
    class BiosNote : public QWidget
    {
        public:
            explicit BiosNote(QWidget *parent) : QWidget(parent)
            {
                this->setFont(UiFont(this, Metrics::TextSize));
                this->setFixedHeight(Px(this, Metrics::StartupNote));
            }

            void SetSeconds(double seconds)
            {
                this->m_value = StartupPage::tr("%1 seconds").arg(QLocale().toString(seconds, 'f', 1));
                this->update();
            }

        protected:
            void paintEvent(QPaintEvent *) override
            {
                if (this->m_value.isEmpty())
                    return;
                QPainter p(this);
                p.setFont(this->font());
                p.setPen(this->palette().color(QPalette::WindowText));
                const QFontMetrics fm(this->font());
                const QString label = StartupPage::tr("Last BIOS time:");
                const int baseline = Px(this, Metrics::StartupNoteBaseline);
                const int valueLeft = this->width() - Px(this, Metrics::NoteRight) - fm.horizontalAdvance(this->m_value);
                p.drawText(QPoint(valueLeft, baseline), this->m_value);
                p.drawText(QPoint(valueLeft - Px(this, Metrics::NoteGap) - fm.horizontalAdvance(label), baseline), label);
            }

        private:
            QString m_value;
    };

    QDBusMessage managerProperty(const QString &name)
    {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                                           QStringLiteral("/org/freedesktop/systemd1"),
                                                           QStringLiteral("org.freedesktop.DBus.Properties"),
                                                           QStringLiteral("Get"));
        call << QStringLiteral("org.freedesktop.systemd1.Manager") << name;
        return call;
    }

    qulonglong microseconds(const QDBusPendingCall &call)
    {
        const QDBusPendingReply<QDBusVariant> reply = call;
        return reply.isError() ? 0 : reply.value().variant().toULongLong();
    }

    //! The firmware's time as systemd-analyze reports it: from the start of
    //! the firmware to the start of the boot loader, which systemd keeps as
    //! microseconds before the kernel (FirmwareTimestampMonotonic and
    //! LoaderTimestampMonotonic) [SDA]. Unknown without UEFI's timings.
    void queryFirmwareTime(BiosNote *note)
    {
        QDBusConnection bus = QDBusConnection::systemBus();
        if (!bus.isConnected())
            return;
        auto *firmware = new QDBusPendingCallWatcher(bus.asyncCall(managerProperty(QStringLiteral("FirmwareTimestampMonotonic"))), note);
        QObject::connect(firmware, &QDBusPendingCallWatcher::finished, note, [note](QDBusPendingCallWatcher *done)
        {
            done->deleteLater();
            const qulonglong start = microseconds(*done);
            if (start == 0)
                return;
            QDBusConnection bus = QDBusConnection::systemBus();
            auto *loader = new QDBusPendingCallWatcher(bus.asyncCall(managerProperty(QStringLiteral("LoaderTimestampMonotonic"))), note);
            QObject::connect(loader, &QDBusPendingCallWatcher::finished, note, [note, start](QDBusPendingCallWatcher *last)
            {
                last->deleteLater();
                const qulonglong end = microseconds(*last);
                if (start > end)
                    note->SetSeconds(double(start - end) / 1e6);
            });
        });
    }

    class Item : public QTreeWidgetItem
    {
        public:
            Item() : QTreeWidgetItem(QTreeWidgetItem::UserType)
            {
            }

            bool operator<(const QTreeWidgetItem &other) const override
            {
                const int column = this->treeWidget() ? this->treeWidget()->sortColumn() : 0;
                return QString::localeAwareCompare(this->data(column, RoleSort).toString(),
                                                   other.data(column, RoleSort).toString()) < 0;
            }
    };

    //! The escapes of desktop entry values: \s \n \t \r and \\.
    QString unescape(const QString &value)
    {
        QString out;
        out.reserve(value.size());
        for (int i = 0; i < value.size(); ++i)
        {
            const QChar c = value.at(i);
            if (c != QLatin1Char('\\') || i + 1 >= value.size())
            {
                out += c;
                continue;
            }
            const QChar next = value.at(++i);
            if (next == QLatin1Char('s'))
                out += QLatin1Char(' ');
            else if (next == QLatin1Char('n'))
                out += QLatin1Char('\n');
            else if (next == QLatin1Char('t'))
                out += QLatin1Char('\t');
            else if (next == QLatin1Char('r'))
                out += QLatin1Char('\r');
            else if (next == QLatin1Char('\\'))
                out += QLatin1Char('\\');
            else
                out += c + QString(next);
        }
        return out;
    }

    //! Exec without its field codes (%u, %F, ...): the command that runs.
    QString commandOf(const QString &exec)
    {
        QString out;
        for (int i = 0; i < exec.size(); ++i)
        {
            if (exec.at(i) == QLatin1Char('%') && i + 1 < exec.size())
            {
                if (exec.at(++i) == QLatin1Char('%'))
                    out += QLatin1Char('%');
                continue;
            }
            out += exec.at(i);
        }
        return out.simplified();
    }

    //! The keys of the [Desktop Entry] group.
    QHash<QString, QString> readKeys(const QString &path)
    {
        QHash<QString, QString> keys;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            return keys;
        bool inEntry = false;
        while (!file.atEnd())
        {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            if (line.startsWith(QLatin1Char('[')))
            {
                inEntry = line == QLatin1String(DESKTOP_ENTRY);
                continue;
            }
            const int equals = line.indexOf(QLatin1Char('='));
            if (inEntry && equals > 0)
                keys.insert(line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
        }
        return keys;
    }

    bool isTrue(const QString &value)
    {
        return value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
    }

    bool isFalse(const QString &value)
    {
        return value.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0;
    }

    QIcon iconFor(const QString &icon)
    {
        if (icon.startsWith(QLatin1Char('/')) && QFile::exists(icon))
            return QIcon(icon);
        return QIcon::fromTheme(icon, QIcon::fromTheme(QStringLiteral("application-x-executable")));
    }
}

StartupPage::StartupPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *bios = new BiosNote(this);
    layout->addWidget(bios);
    queryFirmwareTime(bios);
    auto *measure = new QCheckBox(tr("Measure startup impact at sign-in (15 seconds)"), this);
    measure->setChecked(QFile::exists(StartupImpact::AutostartPath()));
    measure->setToolTip(tr("Requires systemd user autostart services and cgroup v2. Results appear after the next sign-in."));
    layout->addWidget(measure);
    m_coverage = new QLabel(this);
    m_coverage->setWordWrap(true);
    layout->addWidget(m_coverage);
    connect(measure, &QCheckBox::toggled, this, [this, measure](bool enabled) {
        QString error;
        if (!StartupImpact::SetEnabled(enabled, error))
        {
            const QSignalBlocker block(measure);
            measure->setChecked(!enabled);
            QMessageBox::warning(this, tr("Startup impact"), error);
        }
    });

    this->m_tree = new ListTree(this);
    this->m_tree->setColumnCount(ColCount);
    this->m_tree->setHeaderLabels({ tr("Name"), tr("Command"), tr("Status"), tr("Startup impact") });
    this->m_header = TotalsHeader::Install(this->m_tree);
    this->m_header->SetMetrics(Metrics::ShortHeader, Metrics::ShortHeaderNameBaseline);
    this->m_header->setStretchLastSection(false);
    this->m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    this->m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(this->m_tree);
    Win7::OpenKeyboardMenusAtSelection(this->m_tree);

    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    const QByteArray state = s.value(QLatin1String(SETTINGS_HEADER)).toByteArray();
    s.endGroup();
    if (state.isEmpty() || !this->m_header->restoreState(state))
    {
        // Windows 11's widths [TM11]; the command where Windows has the publisher
        const int widths[] = { 215, 150, 100, 100 };
        for (int c = 0; c < ColCount; ++c)
            this->m_header->resizeSection(c, Px(this, widths[c]));
        this->m_tree->sortByColumn(ColName, Qt::AscendingOrder);
    }
    this->m_tree->setSortingEnabled(true);

    this->m_watcher = new QFileSystemWatcher(this);
    this->m_reloadTimer = new QTimer(this);
    this->m_reloadTimer->setSingleShot(true);
    this->m_reloadTimer->setInterval(250);
    connect(this->m_reloadTimer, &QTimer::timeout, this, &StartupPage::reload);
    connect(this->m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]()
    {
        if (this->m_active)
            this->m_reloadTimer->start();
    });
    connect(this->m_tree, &QTreeWidget::itemSelectionChanged, this, &StartupPage::selectionChanged);
    connect(this->m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos)
    {
        if (!this->m_tree->itemAt(pos))
            return;
        QMenu menu(this);
        const bool enabled = this->SelectedEnabled();
        QAction *toggle = menu.addAction(enabled ? tr("&Disable") : tr("&Enable"));
        menu.addSeparator();
        QAction *location = menu.addAction(tr("&Open file location"));
        QAction *properties = menu.addAction(tr("P&roperties"));
        QAction *chosen = menu.exec(this->m_tree->viewport()->mapToGlobal(pos));
        if (chosen == toggle)
            this->SetSelectedEnabled(!enabled);
        else if (chosen == location)
            this->OpenFileLocation();
        else if (chosen == properties)
            this->ShowProperties();
    });
}

void StartupPage::SetActive(bool active)
{
    this->m_active = active;
    if (active)
        this->reload();
}

void StartupPage::RefreshNow()
{
    this->reload();
}

QString StartupPage::userDirectory() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart");
}

QStringList StartupPage::directories() const
{
    // $XDG_CONFIG_HOME/autostart first, then each of $XDG_CONFIG_DIRS
    QStringList dirs { this->userDirectory() };
    QString configDirs = qEnvironmentVariable("XDG_CONFIG_DIRS");
    if (configDirs.isEmpty())
        configDirs = QStringLiteral("/etc/xdg");
    for (const QString &dir : configDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts))
        dirs.append(dir + QStringLiteral("/autostart"));
    dirs.removeDuplicates();
    return dirs;
}

bool StartupPage::readEntry(const QString &path, Entry &entry) const
{
    QHash<QString, QString> keys = readKeys(path);
    // A user copy that only says Hidden=true hides the system entry: the
    // rest is shown from the system file
    if (!keys.contains(QStringLiteral("Exec")))
    {
        const QStringList dirs = this->directories();
        for (int i = 1; i < dirs.size(); ++i)
        {
            const QString system = dirs.at(i) + QLatin1Char('/') + entry.File;
            if (system != path && QFile::exists(system))
            {
                QHash<QString, QString> base = readKeys(system);
                for (auto it = keys.cbegin(); it != keys.cend(); ++it)
                    base.insert(it.key(), it.value());
                keys = base;
                break;
            }
        }
    }
    if (keys.value(QStringLiteral("Type"), QStringLiteral("Application")) != QLatin1String("Application"))
        return false;

    // Entries that do not start in this desktop are left out
    const QString tryExec = unescape(keys.value(QStringLiteral("TryExec")));
    if (!tryExec.isEmpty())
    {
        const bool found = tryExec.startsWith(QLatin1Char('/')) ? QFileInfo(tryExec).isExecutable()
                                                                : !QStandardPaths::findExecutable(tryExec).isEmpty();
        if (!found)
            return false;
    }
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    const auto listed = [&](const QString &key)
    {
        const QStringList values = keys.value(key).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (const QString &desktop : desktops)
            if (values.contains(desktop, Qt::CaseInsensitive))
                return true;
        return false;
    };
    if (keys.contains(QStringLiteral("OnlyShowIn")) && !listed(QStringLiteral("OnlyShowIn")))
        return false;
    if (listed(QStringLiteral("NotShowIn")))
        return false;

    const QString locale = QLocale().name();
    QString name = keys.value(QStringLiteral("Name[%1]").arg(locale));
    if (name.isEmpty())
        name = keys.value(QStringLiteral("Name[%1]").arg(locale.section(QLatin1Char('_'), 0, 0)));
    if (name.isEmpty())
        name = keys.value(QStringLiteral("Name"));
    if (name.isEmpty())
        name = QFileInfo(path).completeBaseName();
    entry.Name = unescape(name);
    entry.Command = commandOf(unescape(keys.value(QStringLiteral("Exec"))));
    entry.Icon = keys.value(QStringLiteral("Icon"));
    entry.Enabled = !isTrue(keys.value(QStringLiteral("Hidden"))) && !isFalse(keys.value(QStringLiteral("X-GNOME-Autostart-enabled")));
    entry.Path = path;
    return true;
}

void StartupPage::reload()
{
    const int selected = this->selectedIndex();
    const QString selectedFile = selected >= 0 ? this->m_entries.at(selected).File : QString();

    // The user's entry hides the system one with the same file name
    this->m_entries.clear();
    QSet<QString> seen;
    const QStringList dirs = this->directories();
    const QJsonObject results = StartupImpact::Load();
    const auto date = QDateTime::fromSecsSinceEpoch(results.value(QStringLiteral("measuredAt")).toInteger());
    const QString stamp = QLocale().toString(date, QLocale::ShortFormat);
    const bool older = results.value(QStringLiteral("olderBoot")).toBool();
    int enabled = 0, observed = 0, measured = 0, missingIo = 0;
    const QString sampler = QFileInfo(StartupImpact::AutostartPath()).fileName();
    for (const QString &dir : dirs)
    {
        const QStringList files = QDir(dir).entryList({ QStringLiteral("*.desktop") }, QDir::Files | QDir::Readable, QDir::Name);
        for (const QString &file : files)
        {
            if (file == sampler || seen.contains(file))
                continue;
            seen.insert(file);
            Entry entry;
            entry.File = file;
            if (this->readEntry(dir + QLatin1Char('/') + file, entry))
                this->m_entries.append(entry);
        }
        if (QFileInfo(dir).isDir() && !this->m_watcher->directories().contains(dir))
            this->m_watcher->addPath(dir);
    }

    const bool sorting = this->m_tree->isSortingEnabled();
    this->m_tree->setSortingEnabled(false);
    this->m_tree->clear();
    QTreeWidgetItem *reselect = nullptr;
    for (int i = 0; i < this->m_entries.size(); ++i)
    {
        const Entry &e = this->m_entries.at(i);
        auto *item = new Item();
        item->setText(ColName, e.Name);
        item->setIcon(ColName, iconFor(e.Icon));
        item->setText(ColCommand, e.Command);
        item->setText(ColStatus, e.Enabled ? tr("Enabled") : tr("Disabled"));
        // Windows shows this until it has measured a start [TWC]
        const auto metrics = results.value(e.File).toObject();
        int rank = 0;
        if (!e.Enabled)
            item->setText(ColImpact, tr("None"));
        else if (!metrics.contains(QStringLiteral("ms")))
        {
            rank = 1;
            item->setText(ColImpact, metrics.isEmpty() ? tr("Not measured") : tr("CPU unavailable"));
            item->setToolTip(ColImpact, metrics.isEmpty() ? tr("No matching user autostart service was observed.")
                                                        : tr("Observed, but no CPU counter was readable."));
        }
        else
        {
            const double cpu = metrics.value(QStringLiteral("ms")).toDouble();
            const double bytes = metrics.value(QStringLiteral("bytes")).toDouble(-1);
            rank = cpu > 1000 || bytes > 3 * 1024 * 1024 ? 4
                 : cpu >= 300 || bytes >= 300 * 1024 ? 3 : 2;
            item->setText(ColImpact, rank == 4 ? tr("High") : rank == 3 ? tr("Medium") : tr("Low"));
            const QString io = bytes < 0 ? tr("Unavailable") : QLocale().formattedDataSize(qint64(bytes));

            item->setToolTip(ColImpact, tr("CPU %1 ms\nDisk I/O %2\n%3")
                .arg(QLocale().toString(cpu, 'f', 1), io, QLocale().toString(date, QLocale::ShortFormat)));
        }
        if (e.Enabled)
        {
            ++enabled;
            observed += !metrics.isEmpty();
            measured += metrics.contains(QStringLiteral("ms"));
            missingIo += metrics.contains(QStringLiteral("ms")) && !metrics.contains(QStringLiteral("bytes"));
            if (!metrics.isEmpty())
                item->setToolTip(ColImpact, item->toolTip(ColImpact) + tr("\nSamples: %1").arg(metrics.value(QStringLiteral("observations")).toInt()));
        }
        item->setToolTip(ColCommand, e.Command);
        item->setData(ColName, RoleSort, e.Name.toLower());
        item->setData(ColCommand, RoleSort, e.Command.toLower());
        item->setData(ColStatus, RoleSort, item->text(ColStatus));
        item->setData(ColImpact, RoleSort, QString::number(rank));
        item->setData(0, RoleIndex, i);
        item->setData(0, RoleSearch, (e.Name + QLatin1Char('\n') + e.Command + QLatin1Char('\n') + e.File).toLower());
        this->m_tree->addTopLevelItem(item);
        if (e.File == selectedFile)
            reselect = item;
    }
    m_coverage->setText(!results.contains(QStringLiteral("measuredAt"))
        ? tr("No sign-in report yet. Enable measurement, sign in and refresh after 15 seconds.")
        : tr("%1 · %2 · Measured %3 of %4 observed · %5 enabled · %6 without disk I/O counters")
            .arg(stamp, older ? tr("Earlier boot") : tr("Latest report"))
            .arg(measured).arg(observed).arg(enabled).arg(missingIo));
    m_coverage->setToolTip(tr("Counts refer to enabled entries matched by desktop file name. Short-lived apps and apps outside the systemd user app slice may be missed. CPU alone determines the rating when disk data is missing."));
    this->m_tree->setSortingEnabled(sorting);
    if (reselect)
        this->m_tree->setCurrentItem(reselect);
    this->applyFilter();
    emit this->selectionChanged();
}

void StartupPage::SetFilterText(const QString &text)
{
    this->m_filter = text;
    this->applyFilter();
}

void StartupPage::applyFilter()
{
    const QString needle = this->m_filter.trimmed().toLower();
    for (int i = 0; i < this->m_tree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *item = this->m_tree->topLevelItem(i);
        item->setHidden(!needle.isEmpty() && !item->data(0, RoleSearch).toString().contains(needle));
    }
}

int StartupPage::selectedIndex() const
{
    const QList<QTreeWidgetItem *> selected = this->m_tree->selectedItems();
    if (selected.isEmpty())
        return -1;
    const int index = selected.first()->data(0, RoleIndex).toInt();
    return index >= 0 && index < this->m_entries.size() ? index : -1;
}

bool StartupPage::HasSelection() const
{
    return this->selectedIndex() >= 0;
}

bool StartupPage::SelectedEnabled() const
{
    const int index = this->selectedIndex();
    return index >= 0 && this->m_entries.at(index).Enabled;
}

void StartupPage::SetSelectedEnabled(bool enabled)
{
    const int index = this->selectedIndex();
    if (index < 0)
        return;
    QString error;
    if (!this->writeEnabled(this->m_entries.at(index), enabled, &error))
        QMessageBox::warning(this, tr("Task Manager"), error);
    this->reload();
}

bool StartupPage::writeEnabled(const Entry &entry, bool enabled, QString *error) const
{
    // Start from the user's copy when it is a whole entry, else from the system file
    const QString userPath = this->userDirectory() + QLatin1Char('/') + entry.File;
    QString source;
    if (QFile::exists(userPath) && readKeys(userPath).contains(QStringLiteral("Exec")))
    {
        source = userPath;
    } else
    {
        const QStringList dirs = this->directories();
        for (int i = 1; i < dirs.size() && source.isEmpty(); ++i)
            if (QFile::exists(dirs.at(i) + QLatin1Char('/') + entry.File))
                source = dirs.at(i) + QLatin1Char('/') + entry.File;
        if (source.isEmpty())
            source = entry.Path;
    }
    QFile in(source);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        *error = tr("Could not read %1.").arg(source);
        return false;
    }
    QStringList lines = QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'));
    in.close();

    // Hidden= goes right below [Desktop Entry]; a GNOME switch is turned on too
    int header = -1;
    bool inEntry = false;
    for (int i = 0; i < lines.size(); ++i)
    {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char('[')))
        {
            inEntry = line == QLatin1String(DESKTOP_ENTRY);
            if (inEntry && header < 0)
                header = i;
            continue;
        }
        if (!inEntry)
            continue;
        const QString key = line.section(QLatin1Char('='), 0, 0).trimmed();
        if (key == QLatin1String("Hidden"))
        {
            lines.removeAt(i--);
        } else if (key == QLatin1String("X-GNOME-Autostart-enabled") && enabled)
        {
            lines[i] = QStringLiteral("X-GNOME-Autostart-enabled=true");
        }
    }
    if (header < 0)
    {
        *error = tr("%1 is not a desktop entry.").arg(source);
        return false;
    }
    lines.insert(header + 1, enabled ? QStringLiteral("Hidden=false") : QStringLiteral("Hidden=true"));

    QDir().mkpath(this->userDirectory());
    QSaveFile out(userPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        *error = tr("Could not write %1.").arg(userPath);
        return false;
    }
    out.write(lines.join(QLatin1Char('\n')).toUtf8());
    if (!out.commit())
    {
        *error = tr("Could not write %1.").arg(userPath);
        return false;
    }
    return true;
}

void StartupPage::OpenFileLocation() const
{
    const int index = this->selectedIndex();
    if (index >= 0)
        Win7::ProcessActions::ShowFile(this->m_entries.at(index).Path);
}

void StartupPage::ShowProperties() const
{
    const int index = this->selectedIndex();
    if (index >= 0)
        Win7::ProcessActions::ShowFileProperties(this->m_entries.at(index).Path);
}

void StartupPage::SaveSettings() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("Win7"));
    s.setValue(QLatin1String(SETTINGS_HEADER), this->m_header->saveState());
    s.endGroup();
}
