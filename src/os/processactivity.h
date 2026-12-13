// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "process.h"
#include <QElapsedTimer>
#include <QHash>

namespace OS
{
    class ProcessActivity
    {
        public:
            void Sample(QList<Process> &processes);
        private:
            QElapsedTimer m_clock;
            QHash<QByteArray, quint64> m_previous;
            QHash<QPair<pid_t, quint64>, QPair<double, double>> m_rates;
    };
}
