// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonObject>

namespace StartupImpact
{
    int Measure();
    QJsonObject Load();
    QString AutostartPath();
    bool SetEnabled(bool enabled, QString &error);
}
