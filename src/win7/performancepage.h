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

#ifndef WIN7_PERFORMANCEPAGE_H
#define WIN7_PERFORMANCEPAGE_H

#include <QHash>
#include <QWidget>

class QGridLayout;
class QGroupBox;
class QLabel;

namespace Win7
{
    class HistoryGraph;
    class Meter;

    //! The Windows 7 Performance tab: CPU Usage and Memory meters, their
    //! history graphs, the Physical Memory / Kernel Memory / System figures
    //! and the Resource Monitor... button.
    class PerformancePage : public QWidget
    {
        Q_OBJECT

        public:
            explicit PerformancePage(QWidget *parent = nullptr);
            void SetActive(bool active);
            bool IsActive() const { return this->m_active; }
            //! View > CPU History: one graph per CPU (true) or one for all.
            void SetOneGraphPerCpu(bool perCpu);
            bool OneGraphPerCpu() const { return this->m_perCpu; }
            //! View > Show Kernel Times: red kernel time line.
            void SetShowKernelTimes(bool show);
            bool ShowKernelTimes() const { return this->m_showKernel; }

        public slots:
            //! Connected to Metrics::updated: one new sample.
            void OnSample();

        signals:
            void resourceMonitorRequested();

        private:
            QLabel *addStat(QGridLayout *grid, int row, const QString &label);
            void rebuildCpuGraphs();
            void updateFigures();

            Meter        *m_cpuMeter;
            Meter        *m_memoryMeter;
            QWidget      *m_cpuGraphsHost;
            QGridLayout  *m_cpuGraphsLayout;
            QList<HistoryGraph *> m_cpuGraphs;
            HistoryGraph *m_memoryGraph;
            QHash<QString, QLabel *> m_values;
            bool          m_active { false };
            bool          m_perCpu { true };
            bool          m_showKernel { false };
    };
}

#endif // WIN7_PERFORMANCEPAGE_H
