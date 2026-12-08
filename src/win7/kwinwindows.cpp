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

#include "kwinwindows.h"

#include <QApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPixmap>
#include <QStandardPaths>
#include <QTimer>
#include <QVariantMap>

#include <cstring>
#include <libintl.h>

using namespace Win7;

namespace
{
    const QString KWIN_SERVICE = QStringLiteral("org.kde.KWin");
    const QString RUNNER_PATH  = QStringLiteral("/WindowsRunner");
    const QString RUNNER_IFACE = QStringLiteral("org.kde.krunner1");
    constexpr int CALL_TIMEOUT_MS = 1000;

    //! KWin sends a pixmap when a window has no themed icon name:
    //! RemoteImage (iiibiiay) = width, height, row stride, has alpha,
    //! bits per sample, channels, RGBA bytes.
    QIcon iconFromImageData(const QVariant &value)
    {
        if (value.userType() != qMetaTypeId<QDBusArgument>())
            return {};
        const QDBusArgument arg = value.value<QDBusArgument>();
        int width = 0, height = 0, stride = 0, bitsPerSample = 0, channels = 0;
        bool hasAlpha = false;
        QByteArray data;
        arg.beginStructure();
        arg >> width >> height >> stride >> hasAlpha >> bitsPerSample >> channels >> data;
        arg.endStructure();
        if (width <= 0 || height <= 0 || stride < width * 4 || bitsPerSample != 8 || channels != 4
            || data.size() < static_cast<qsizetype>(stride) * height)
            return {};
        const QImage image(reinterpret_cast<const uchar *>(data.constData()), width, height, stride,
                           QImage::Format_RGBA8888);
        return QIcon(QPixmap::fromImage(image.copy()));
    }
}

bool KWinWindows::Available()
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    return bus && bus->isServiceRegistered(KWIN_SERVICE).value();
}

QString KWinWindows::localizedWindowKeyword()
{
    // KWin matches its runner keywords in the session language, so ask the
    // same gettext catalog KWin uses. Context and id are joined by \004.
    static const QString keyword = []()
    {
        static const char id[] = "Note this is a KRunner keyword\004window";
        const char *translated = dgettext("kwin", id);
        if (!translated || translated == id || std::strchr(translated, '\004'))
            return QStringLiteral("window");
        const QString text = QString::fromUtf8(translated).trimmed();
        return text.isEmpty() ? QStringLiteral("window") : text;
    }();
    return keyword;
}

QList<WindowEntry> KWinWindows::match(const QString &query, bool *ok)
{
    QList<WindowEntry> windows;
    QDBusMessage call = QDBusMessage::createMethodCall(KWIN_SERVICE, RUNNER_PATH, RUNNER_IFACE, QStringLiteral("Match"));
    call << query;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, CALL_TIMEOUT_MS);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()
        || reply.arguments().at(0).userType() != qMetaTypeId<QDBusArgument>())
    {
        if (ok)
            *ok = false;
        return windows;
    }
    if (ok)
        *ok = true;

    // RemoteMatches a(sssuda{sv}): id, text, icon name, type, relevance, properties
    const QDBusArgument arg = reply.arguments().at(0).value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd())
    {
        QString id, text, iconName;
        uint type = 0;
        double relevance = 0.0;
        QVariantMap properties;
        arg.beginStructure();
        arg >> id >> text >> iconName >> type >> relevance >> properties;
        arg.endStructure();

        // Window matches are "<action>_<uuid>"; the plain listing uses the activate action (0).
        if (!id.startsWith(QLatin1String("0_{")))
            continue;
        WindowEntry entry;
        entry.Uuid = id.mid(2);
        entry.Caption = text;
        if (!iconName.isEmpty())
            entry.Icon = QIcon::fromTheme(iconName);
        if (entry.Icon.isNull())
            entry.Icon = iconFromImageData(properties.value(QStringLiteral("icon-data")));
        if (entry.Icon.isNull())
            entry.Icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
        windows.append(entry);
    }
    arg.endArray();
    return windows;
}

QList<WindowEntry> KWinWindows::List()
{
    bool ok = false;
    const QString keyword = localizedWindowKeyword();
    QList<WindowEntry> windows = match(keyword, &ok);
    if (ok && windows.isEmpty() && keyword != QLatin1String("window"))
        windows = match(QStringLiteral("window"), &ok);
    return windows;
}

void KWinWindows::run(Action action, const QString &uuid)
{
    if (uuid.isEmpty())
        return;
    QDBusMessage call = QDBusMessage::createMethodCall(KWIN_SERVICE, RUNNER_PATH, RUNNER_IFACE, QStringLiteral("Run"));
    call << QString::number(static_cast<int>(action)) + QLatin1Char('_') + uuid << QString();
    QDBusConnection::sessionBus().send(call);
}

void KWinWindows::Activate(const QString &uuid)        { run(ActivateAction, uuid); }
void KWinWindows::Close(const QString &uuid)           { run(CloseAction, uuid); }
void KWinWindows::ToggleMinimize(const QString &uuid)  { run(MinimizeAction, uuid); }
void KWinWindows::ToggleMaximize(const QString &uuid)  { run(MaximizeAction, uuid); }
void KWinWindows::ToggleKeepAbove(const QString &uuid) { run(KeepAboveAction, uuid); }

// ── KWin scripts ──────────────────────────────────────────────────────────────

namespace
{
    //! A JavaScript string literal (JSON quoting is valid JavaScript).
    QString jsString(const QString &text)
    {
        const QByteArray json = QJsonDocument(QJsonArray { text }).toJson(QJsonDocument::Compact);
        return QString::fromUtf8(json.mid(1, json.size() - 2));
    }

    //! KWin ids without braces, lower case, as a JavaScript array.
    QString jsUuidArray(const QStringList &uuids)
    {
        QJsonArray array;
        for (QString uuid : uuids)
            array.append(uuid.remove(QLatin1Char('{')).remove(QLatin1Char('}')).toLower());
        return QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
    }

    const char ARRANGE_SCRIPT[] = R"JS(
(function () {
    function norm(u) { return String(u).replace(/[{}]/g, "").toLowerCase(); }
    var wanted = %1;
    var mode = %2;
    var all = workspace.windowList();
    var wins = [];
    for (var i = 0; i < wanted.length; ++i)
        for (var j = 0; j < all.length; ++j)
            if (norm(all[j].internalId) === wanted[i]) { wins.push(all[j]); break; }
    if (wins.length === 0)
        return;
    var k, w;
    if (mode === "minimize") {
        for (k = 0; k < wins.length; ++k)
            wins[k].minimized = true;
        return;
    }
    if (mode === "maximize" || mode === "front") {
        for (k = 0; k < wins.length; ++k) {
            w = wins[k];
            w.minimized = false;
            if (mode === "maximize")
                w.setMaximize(true, true);
            workspace.raiseWindow(w);
        }
        return;
    }
    var area = workspace.clientArea(KWin.MaximizeArea, wins[0]);
    var n = wins.length;
    for (k = 0; k < n; ++k) {
        w = wins[k];
        w.minimized = false;
        w.setMaximize(false, false);
        var g;
        if (mode === "tileh")
            g = { x: area.x, y: area.y + Math.floor(k * area.height / n), width: area.width, height: Math.floor(area.height / n) };
        else if (mode === "tilev")
            g = { x: area.x + Math.floor(k * area.width / n), y: area.y, width: Math.floor(area.width / n), height: area.height };
        else
            g = { x: area.x + 26 * k, y: area.y + 26 * k, width: Math.floor(area.width * 0.6), height: Math.floor(area.height * 0.6) };
        w.frameGeometry = g;
        workspace.raiseWindow(w);
    }
})();
)JS";

    const char KEEP_ABOVE_SCRIPT[] = R"JS(
(function () {
    var pid = %1, caption = %2, above = %3;
    var all = workspace.windowList();
    for (var i = 0; i < all.length; ++i)
        if (all[i].pid === pid && all[i].normalWindow && all[i].caption === caption)
            all[i].keepAbove = above;
})();
)JS";

    const char ACTIVATE_WINDOW_SCRIPT[] = R"JS(
(function () {
    var pid = %1, caption = %2;
    var all = workspace.windowList();
    for (var i = 0; i < all.length; ++i) {
        var w = all[i];
        if (w.pid === pid && w.normalWindow && w.caption === caption) {
            w.minimized = false;
            workspace.activeWindow = w;
        }
    }
})();
)JS";

    const char QUERY_PROCESS_SCRIPT[] = R"JS(
(function () {
    function norm(u) { return String(u).replace(/[{}]/g, "").toLowerCase(); }
    var target = %1;
    var all = workspace.windowList();
    for (var i = 0; i < all.length; ++i) {
        if (norm(all[i].internalId) === target) {
            callDBus(%2, %3, "io.github.buggingdev.TaskManager7", "WindowProcess", target, String(all[i].pid));
            return;
        }
    }
})();
)JS";

    const char WINDOW_PROCESSES_SCRIPT[] = R"JS(
(function () {
    var all = workspace.windowList(), pids = [];
    for (var i = 0; i < all.length; ++i) {
        var w = all[i];
        if (w.normalWindow && !w.skipTaskbar && w.pid > 0 && pids.indexOf(w.pid) < 0)
            pids.push(w.pid);
    }
    callDBus(%1, %2, "io.github.buggingdev.TaskManager7", "WindowProcesses", pids.join(","));
})();
)JS";

    //! Stays loaded: answers at once, then each time the set of processes
    //! with a window changes. A closing window may still be in the list
    //! when windowRemoved comes, so it is left out by hand. Menus and
    //! tooltips open and close often; the same answer is not sent twice.
    const char WATCH_WINDOW_PROCESSES_SCRIPT[] = R"JS(
(function () {
    var last = null;
    function send(gone) {
        var all = workspace.windowList(), pids = [];
        for (var i = 0; i < all.length; ++i) {
            var w = all[i];
            if (w !== gone && w.normalWindow && !w.skipTaskbar && w.pid > 0 && pids.indexOf(w.pid) < 0)
                pids.push(w.pid);
        }
        pids.sort(function (a, b) { return a - b; });
        var text = pids.join(",");
        if (text === last)
            return;
        last = text;
        callDBus(%1, %2, "io.github.buggingdev.TaskManager7", "WindowProcesses", text);
    }
    workspace.windowAdded.connect(function (w) { send(null); });
    workspace.windowRemoved.connect(function (w) { send(w); });
    send(null);
})();
)JS";

    //! One Task Manager runs per session, so the watcher has a fixed name:
    //! starting it again also removes one left by a Task Manager that crashed
    const QString WATCH_SCRIPT_NAME = QStringLiteral("taskmgr7-window-processes");
    int watchScriptId = -1;

    const char ACTIVATE_PROCESS_WINDOW_SCRIPT[] = R"JS(
(function () {
    var pids = %1;
    var all = workspace.windowList();
    for (var i = 0; i < all.length; ++i) {
        var w = all[i];
        if (w.normalWindow && !w.skipTaskbar && pids.indexOf(w.pid) >= 0) {
            w.minimized = false;
            workspace.activeWindow = w;
            return;
        }
    }
})();
)JS";
}

int KWinWindows::startScript(const QString &source, const QString &name, const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return -1;
    file.write(source.toUtf8());
    file.close();

    QDBusMessage load = QDBusMessage::createMethodCall(KWIN_SERVICE, QStringLiteral("/Scripting"),
                                                       QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("loadScript"));
    load << path << name;
    const QDBusMessage reply = QDBusConnection::sessionBus().call(load, QDBus::Block, CALL_TIMEOUT_MS);
    const int id = (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
                       ? reply.arguments().constFirst().toInt() : -1;
    if (id >= 0)
    {
        const QDBusMessage start = QDBusMessage::createMethodCall(KWIN_SERVICE, QStringLiteral("/Scripting/Script") + QString::number(id),
                                                                  QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run"));
        QDBusConnection::sessionBus().send(start);
    }
    // KWin reads the file when the script starts
    QTimer::singleShot(5000, qApp, [path]() { QFile::remove(path); });
    return id;
}

void KWinWindows::unloadScript(const QString &name, bool wait)
{
    QDBusMessage unload = QDBusMessage::createMethodCall(KWIN_SERVICE, QStringLiteral("/Scripting"),
                                                         QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"));
    unload << name;
    // On the way out the message must leave before the connection closes
    if (wait)
        QDBusConnection::sessionBus().call(unload, QDBus::Block, CALL_TIMEOUT_MS);
    else
        QDBusConnection::sessionBus().send(unload);
}

void KWinWindows::runScript(const QString &source)
{
    static int counter = 0;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty() || !Available())
        return;
    const QString name = QStringLiteral("taskmgr7-%1-%2").arg(QCoreApplication::applicationPid()).arg(++counter);
    const int id = startScript(source, name, dir + QLatin1Char('/') + name + QStringLiteral(".js"));
    // A short script is done long before; unload it
    if (id >= 0)
        QTimer::singleShot(5000, qApp, [name]() { unloadScript(name, false); });
}

void KWinWindows::arrange(const QString &mode, const QStringList &uuids)
{
    if (uuids.isEmpty())
        return;
    runScript(QString::fromLatin1(ARRANGE_SCRIPT).arg(jsUuidArray(uuids), jsString(mode)));
}

void KWinWindows::TileHorizontally(const QStringList &uuids) { arrange(QStringLiteral("tileh"), uuids); }
void KWinWindows::TileVertically(const QStringList &uuids)   { arrange(QStringLiteral("tilev"), uuids); }
void KWinWindows::Cascade(const QStringList &uuids)          { arrange(QStringLiteral("cascade"), uuids); }
void KWinWindows::Minimize(const QStringList &uuids)         { arrange(QStringLiteral("minimize"), uuids); }
void KWinWindows::Maximize(const QStringList &uuids)         { arrange(QStringLiteral("maximize"), uuids); }
void KWinWindows::BringToFront(const QStringList &uuids)     { arrange(QStringLiteral("front"), uuids); }

void KWinWindows::SetKeepAbove(qint64 pid, const QString &caption, bool above)
{
    runScript(QString::fromLatin1(KEEP_ABOVE_SCRIPT).arg(QString::number(pid), jsString(caption),
                                                         above ? QStringLiteral("true") : QStringLiteral("false")));
}

void KWinWindows::ActivateWindow(qint64 pid, const QString &caption)
{
    runScript(QString::fromLatin1(ACTIVATE_WINDOW_SCRIPT).arg(QString::number(pid), jsString(caption)));
}

void KWinWindows::QueryProcess(const QString &uuid)
{
    KWinCallback::Instance();   // make sure the answer has somewhere to go
    QString target = uuid;
    target.remove(QLatin1Char('{')).remove(QLatin1Char('}'));
    runScript(QString::fromLatin1(QUERY_PROCESS_SCRIPT).arg(jsString(target.toLower()),
                                                            jsString(QDBusConnection::sessionBus().baseService()),
                                                            jsString(KWinCallback::Path())));
}

void KWinWindows::QueryWindowProcesses()
{
    KWinCallback::Instance();   // make sure the answer has somewhere to go
    runScript(QString::fromLatin1(WINDOW_PROCESSES_SCRIPT).arg(jsString(QDBusConnection::sessionBus().baseService()),
                                                               jsString(KWinCallback::Path())));
}

void KWinWindows::WatchWindowProcesses(bool on)
{
    if (!on)
    {
        if (watchScriptId >= 0)
        {
            watchScriptId = -1;
            unloadScript(WATCH_SCRIPT_NAME, false);
        }
        return;
    }
    if (watchScriptId >= 0)
        return;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty() || !Available())
        return;
    static bool cleanupConnected = false;
    if (!cleanupConnected)
    {
        cleanupConnected = true;
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, []()
        {
            if (watchScriptId >= 0)
            {
                watchScriptId = -1;
                unloadScript(WATCH_SCRIPT_NAME, true);
            }
        });
    }
    KWinCallback::Instance();   // make sure the answers have somewhere to go
    unloadScript(WATCH_SCRIPT_NAME, true);
    const QString source = QString::fromLatin1(WATCH_WINDOW_PROCESSES_SCRIPT)
                               .arg(jsString(QDBusConnection::sessionBus().baseService()), jsString(KWinCallback::Path()));
    watchScriptId = startScript(source, WATCH_SCRIPT_NAME,
                                dir + QLatin1Char('/') + WATCH_SCRIPT_NAME + QLatin1Char('-')
                                    + QString::number(QCoreApplication::applicationPid()) + QStringLiteral(".js"));
}

void KWinWindows::ActivateProcessWindow(const QList<qint64> &pids)
{
    QStringList items;
    for (qint64 pid : pids)
        items.append(QString::number(pid));
    runScript(QString::fromLatin1(ACTIVATE_PROCESS_WINDOW_SCRIPT)
                  .arg(QLatin1Char('[') + items.join(QLatin1Char(',')) + QLatin1Char(']')));
}

// ── KWinCallback ──────────────────────────────────────────────────────────────

KWinCallback::KWinCallback(QObject *parent) : QObject(parent)
{
    QDBusConnection::sessionBus().registerObject(Path(), this, QDBusConnection::ExportScriptableSlots);
}

KWinCallback *KWinCallback::Instance()
{
    static KWinCallback *instance = new KWinCallback(qApp);
    return instance;
}

void KWinCallback::WindowProcess(const QString &uuid, const QString &pid)
{
    bool ok = false;
    const qint64 value = pid.toLongLong(&ok);
    if (ok && value > 0)
        emit this->windowProcess(uuid, value);
}

void KWinCallback::WindowProcesses(const QString &pids)
{
    QList<qint64> values;
    for (const QString &item : pids.split(QLatin1Char(','), Qt::SkipEmptyParts))
    {
        bool ok = false;
        const qint64 value = item.trimmed().toLongLong(&ok);
        if (ok && value > 0)
            values.append(value);
    }
    emit this->windowProcesses(values);
}

void KWinCallback::Show()
{
    emit this->showRequested();
}
