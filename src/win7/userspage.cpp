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

#include "userspage.h"
#include "win7views.h"
#include "../configuration.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <unistd.h>

using namespace Win7;

namespace
{
    enum Columns { ColUser = 0, ColId, ColStatus, ColClient, ColSession, ColCount };
    constexpr int SessionIdRole = Qt::UserRole;
    constexpr int SessionUidRole = Qt::UserRole + 1;
}

UsersPage::UsersPage(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    SetPageMargins(layout, this);

    this->m_list = new QTreeWidget(this);
    HeaderView::Install(this->m_list);
    this->m_list->setColumnCount(ColCount);
    this->m_list->setHeaderLabels({ tr("User"), tr("ID"), tr("Status"), tr("Client Name"), tr("Session") });
    this->m_list->setRootIsDecorated(false);
    this->m_list->setUniformRowHeights(true);
    this->m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    this->m_list->setAllColumnsShowFocus(true);
    this->m_list->setSortingEnabled(true);
    this->m_list->sortByColumn(ColUser, Qt::AscendingOrder);
    this->m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    this->m_list->header()->setStretchLastSection(false);
    this->m_list->setColumnWidth(ColUser, Scaled(this, 81));
    this->m_list->setColumnWidth(ColId, Scaled(this, 35));
    this->m_list->setColumnWidth(ColStatus, Scaled(this, 60));
    this->m_list->setColumnWidth(ColClient, Scaled(this, 78));
    this->m_list->setColumnWidth(ColSession, Scaled(this, 78));
    ShowColumnLines(this->m_list, this->m_list->header());
    this->m_columnFitter = FitColumnsWhenShown(this->m_list, this->m_list->header(),
        { { ColUser, 81 }, { ColId, 35 }, { ColStatus, 60 }, { ColClient, 78 }, { ColSession, 78 } });
    layout->addWidget(this->m_list, 1);

    auto *buttons = new QHBoxLayout();
    SetButtonRowSpacing(buttons, this);
    buttons->addStretch(1);
    this->m_disconnect = new QPushButton(tr("&Disconnect"), this);
    this->m_logoff = new QPushButton(tr("&Logoff"), this);
    this->m_sendMessage = new QPushButton(tr("Send &Message..."), this);
    buttons->addWidget(this->m_disconnect);
    buttons->addWidget(this->m_logoff);
    buttons->addWidget(this->m_sendMessage);
    layout->addLayout(buttons);

    this->m_timer = new QTimer(this);
    this->m_timer->setInterval(2000);
    connect(this->m_timer, &QTimer::timeout, this, [this]() { if (!CFG->RefreshPaused) this->RefreshNow(); });
    connect(this->m_list, &QTreeWidget::itemSelectionChanged, this, &UsersPage::updateButtons);
    connect(this->m_list, &QTreeWidget::customContextMenuRequested, this, &UsersPage::contextMenu);
    OpenKeyboardMenusAtSelection(this->m_list);
    connect(this->m_disconnect, &QPushButton::clicked, this, &UsersPage::disconnectSelected);
    connect(this->m_logoff, &QPushButton::clicked, this, &UsersPage::logoffSelected);
    connect(this->m_sendMessage, &QPushButton::clicked, this, &UsersPage::sendMessage);
    this->updateButtons();
}

void UsersPage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    if (active)
    {
        this->RefreshNow();
        this->m_timer->start();
    } else
    {
        this->m_timer->stop();
    }
}

QByteArray UsersPage::SaveHeaderState() const
{
    // Nothing to keep before the columns got their Windows 7 widths
    return this->m_columnFitter ? QByteArray() : this->m_list->header()->saveState();
}

void UsersPage::RestoreHeaderState(const QByteArray &state)
{
    // Saved widths win over the Windows 7 defaults
    if (!state.isEmpty() && this->m_list->header()->restoreState(state))
        delete this->m_columnFitter;
}

void UsersPage::SetInterval(int ms)
{
    // Sessions change rarely: never poll faster than every two seconds.
    this->m_timer->setInterval(qMax(2000, ms));
}

QList<UsersPage::Session> UsersPage::LoadSessions()
{
    QList<Session> sessions;
    const QDir dir(QStringLiteral("/run/systemd/sessions"));
    const QStringList entries = dir.entryList(QDir::Files | QDir::Readable);
    for (const QString &name : entries)
    {
        if (name.contains(QLatin1Char('.')))
            continue;   // *.ref FIFOs
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        QHash<QString, QString> kv;
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (const QByteArray &line : lines)
        {
            const int eq = line.indexOf('=');
            if (eq > 0)
                kv.insert(QString::fromUtf8(line.left(eq)), QString::fromUtf8(line.mid(eq + 1)));
        }
        const QString cls = kv.value(QStringLiteral("CLASS"));
        if (!cls.startsWith(QLatin1String("user")) || cls == QLatin1String("user-incomplete"))
            continue;   // greeter, lock screen, background and manager sessions
        Session s;
        s.Id = name;
        s.User = kv.value(QStringLiteral("USER"));
        s.Uid = kv.value(QStringLiteral("UID")).toUInt();
        s.State = kv.value(QStringLiteral("STATE"));
        s.Active = kv.value(QStringLiteral("ACTIVE")) == QLatin1String("1");
        s.Remote = kv.value(QStringLiteral("REMOTE")) == QLatin1String("1");
        s.RemoteHost = kv.value(QStringLiteral("REMOTE_HOST"));
        s.Seat = kv.value(QStringLiteral("SEAT"));
        s.Tty = kv.value(QStringLiteral("TTY"));
        s.Service = kv.value(QStringLiteral("SERVICE"));
        sessions.append(s);
    }
    return sessions;
}

void UsersPage::RefreshNow()
{
    const QString selected = this->selectedSessionId();
    const QList<Session> sessions = LoadSessions();

    this->m_list->setSortingEnabled(false);
    this->m_list->clear();
    for (const Session &s : sessions)
    {
        auto *item = new QTreeWidgetItem(this->m_list);
        item->setIcon(ColUser, QIcon::fromTheme(QStringLiteral("user-identity"), QIcon::fromTheme(QStringLiteral("system-users"))));
        // Options > Show Full Account Name: COMPUTER\user, as Windows writes it
        item->setText(ColUser, this->m_fullAccountName ? QSysInfo::machineHostName() + QChar(0x5C) + s.User : s.User);
        item->setText(ColId, s.Id);
        item->setText(ColStatus, (s.State == QLatin1String("active") || s.Active) ? tr("Active") : tr("Disconnected"));
        item->setText(ColClient, s.Remote ? s.RemoteHost : QString());
        QString session;
        if (!s.Remote)
            session = tr("Console");
        else if (s.Service == QLatin1String("sshd"))
            session = QStringLiteral("SSH-Tcp#%1").arg(s.Id);
        else
            session = QStringLiteral("%1#%2").arg(s.Service.isEmpty() ? QStringLiteral("Remote") : s.Service, s.Id);
        item->setText(ColSession, session);
        item->setData(0, SessionIdRole, s.Id);
        item->setData(0, SessionUidRole, s.Uid);
        if (s.Id == selected)
            item->setSelected(true);
    }
    this->m_list->setSortingEnabled(true);
    this->updateButtons();
}

QString UsersPage::selectedSessionId() const
{
    const QList<QTreeWidgetItem *> items = this->m_list->selectedItems();
    return items.isEmpty() ? QString() : items.first()->data(0, SessionIdRole).toString();
}

bool UsersPage::selectedIsOwn() const
{
    const QList<QTreeWidgetItem *> items = this->m_list->selectedItems();
    return !items.isEmpty() && items.first()->data(0, SessionUidRole).toUInt() == static_cast<uint>(getuid());
}

void UsersPage::updateButtons()
{
    const bool any = !this->selectedSessionId().isEmpty();
    this->m_disconnect->setEnabled(any);
    this->m_logoff->setEnabled(any);
    this->m_sendMessage->setEnabled(any && this->selectedIsOwn());
}

void UsersPage::disconnectSelected()
{
    const QString id = this->selectedSessionId();
    if (id.isEmpty())
        return;
    // Windows disconnects the session and shows the logon screen; locking it
    // is the closest a logind session gets.
    QProcess::startDetached(QStringLiteral("loginctl"), { QStringLiteral("lock-session"), id });
}

void UsersPage::logoffSelected()
{
    const QString id = this->selectedSessionId();
    if (id.isEmpty())
        return;
    const QMessageBox::StandardButton answer = QMessageBox::warning(
        this, tr("Windows Task Manager"),
        tr("Are you sure you want to log off the selected user?\n\nAny unsaved data belonging to the user may be lost."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;

    // Our own session: log out cleanly through Plasma so applications can save.
    if (id == qEnvironmentVariable("XDG_SESSION_ID"))
    {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.Shutdown"), QStringLiteral("/Shutdown"),
                                                           QStringLiteral("org.kde.Shutdown"), QStringLiteral("logout"));
        const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ReplyMessage)
            return;
    }
    QProcess::startDetached(QStringLiteral("loginctl"), { QStringLiteral("terminate-session"), id });
}

void UsersPage::sendMessage()
{
    if (!this->selectedIsOwn())
        return;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Send Message"));
    auto *form = new QFormLayout();
    auto *title = new QLineEdit(&dialog);
    auto *text = new QPlainTextEdit(&dialog);
    title->setText(tr("Message from %1").arg(qEnvironmentVariable("USER")));
    form->addRow(tr("Message &title:"), title);
    form->addRow(tr("&Message:"), text);
    auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addLayout(form);
    layout->addWidget(box);
    connect(box, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.resize(380, 220);
    if (dialog.exec() != QDialog::Accepted || text->toPlainText().trimmed().isEmpty())
        return;

    // A desktop notification reaches the user's graphical session.
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                       QStringLiteral("/org/freedesktop/Notifications"),
                                                       QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    call << tr("Windows Task Manager") << uint(0) << QStringLiteral("dialog-information") << title->text()
         << text->toPlainText() << QStringList() << QVariantMap() << int(-1);
    QDBusConnection::sessionBus().send(call);
}

void UsersPage::contextMenu(const QPoint &pos)
{
    if (!this->m_list->itemAt(pos))
        return;
    QMenu menu(this);
    QAction *send = menu.addAction(this->m_sendMessage->text(), this, &UsersPage::sendMessage);
    send->setEnabled(this->m_sendMessage->isEnabled());
    menu.addSeparator();
    menu.addAction(this->m_disconnect->text(), this, &UsersPage::disconnectSelected);
    menu.addAction(this->m_logoff->text(), this, &UsersPage::logoffSelected);
    menu.exec(this->m_list->viewport()->mapToGlobal(pos));
}
