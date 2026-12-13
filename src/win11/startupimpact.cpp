// SPDX-License-Identifier: GPL-3.0-or-later
#include "startupimpact.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <unistd.h>

namespace
{
    QString reportPath()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
            + QStringLiteral("/taskmgr/startup.json");
    }

    QByteArray readFile(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    bool save(const QString &path, const QByteArray &data, QString &error)
    {
        QSaveFile file(path);
        if (!QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly)
            || file.write(data) != data.size() || !file.commit())
        {
            error = file.errorString();
            return false;
        }
        return true;
    }

    // systemd-xdg-autostart-generator escapes the desktop ID in the unit name.
    QString desktopFile(const QString &unit)
    {
        QByteArray id = unit.mid(4, unit.size() - 4 - QStringLiteral("@autostart.service").size()).toUtf8();
        QByteArray decoded;
        for (int i = 0; i < id.size(); ++i)
        {
            if (id.mid(i, 2) == "\\x" && i + 3 < id.size())
            {
                bool ok = false;
                const int byte = id.mid(i + 2, 2).toInt(&ok, 16);
                if (!ok)
                    return {};
                decoded.append(char(byte));
                i += 3;
            }
            else
                decoded.append(id.at(i));
        }
        return QString::fromUtf8(decoded) + QStringLiteral(".desktop");
    }

    void sample(QJsonObject &results)
    {
        const QDir apps(QStringLiteral("/sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice").arg(getuid()));
        for (const QString &unit : apps.entryList({ QStringLiteral("app-*@autostart.service") }, QDir::Dirs))
        {
            const QString base = apps.filePath(unit);
            const QString file = desktopFile(unit);
            if (file.isEmpty() || file == QFileInfo(StartupImpact::AutostartPath()).fileName())
                continue;
            QJsonObject metrics;
            metrics.insert(QStringLiteral("observations"), results.value(file).toObject().value(QStringLiteral("observations")).toInt() + 1);
            results.insert(file, metrics);
            for (const QByteArray &line : readFile(base + QStringLiteral("/cpu.stat")).split('\n'))
            {
                if (line.startsWith("usage_usec "))
                {
                    bool ok = false;
                    const auto usec = line.mid(11).toULongLong(&ok);
                    if (ok)
                        metrics.insert(QStringLiteral("ms"), usec / 1000.0);
                }
            }
            if (!metrics.contains(QStringLiteral("ms")))
                continue;
            QFile io(base + QStringLiteral("/io.stat"));
            if (io.open(QIODevice::ReadOnly))
            {
                double bytes = 0;
                bool measured = false;
                for (const QByteArray &field : io.readAll().simplified().split(' '))
                    if (field.startsWith("rbytes=") || field.startsWith("wbytes="))
                    {
                        bool ok = false;
                        bytes += field.mid(7).toDouble(&ok);
                        measured |= ok;
                    }
                if (measured)
                    metrics.insert(QStringLiteral("bytes"), bytes);
            }
            results.insert(file, metrics);
        }
    }
}

QString StartupImpact::AutostartPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/autostart/taskmgr-startup-impact.desktop");
}

bool StartupImpact::SetEnabled(bool enabled, QString &error)
{
    if (!enabled)
    {
        QFile file(AutostartPath());
        if (file.remove())
            return true;
        error = file.errorString();
        return false;
    }
    QByteArray exe = QCoreApplication::applicationFilePath().toUtf8();
    if (exe.contains('\n') || exe.contains('\r'))
    {
        error = QCoreApplication::translate("StartupPage", "Invalid program path.");
        return false;
    }
    exe.replace("\\", "\\\\\\\\").replace("\"", "\\\\\"").replace("$", "\\\\$")
        .replace("\x60", "\\\\\x60").replace("%", "%%");
    return save(AutostartPath(), QByteArray("[Desktop Entry]\nType=Application\nName=Task Manager startup measurement\nExec=\"")
        + exe + "\" --measure-startup\nNoDisplay=true\n", error);
}

int StartupImpact::Measure()
{
    QJsonObject results;
    sample(results);
    QTimer timer;
    int elapsed = 0;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        sample(results);
        if (++elapsed == 15)
        {
            results.insert(QStringLiteral("boot"), QString::fromLatin1(readFile(QStringLiteral("/proc/sys/kernel/random/boot_id")).trimmed()));
            results.insert(QStringLiteral("measuredAt"), QDateTime::currentSecsSinceEpoch());
            QString error;
            QCoreApplication::exit(save(reportPath(), QJsonDocument(results).toJson(), error) ? 0 : 1);
        }
    });
    timer.start(1000);
    return QCoreApplication::exec();
}

QJsonObject StartupImpact::Load()
{
    auto report = QJsonDocument::fromJson(readFile(reportPath())).object();
    const auto boot = readFile(QStringLiteral("/proc/sys/kernel/random/boot_id")).trimmed();
    if (!boot.isEmpty() && report.value(QStringLiteral("boot")).toString() != QString::fromLatin1(boot))
        report.insert(QStringLiteral("olderBoot"), true);
    return report;
}
