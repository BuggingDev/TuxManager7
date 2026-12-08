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

#ifndef WIN11_PERFPAGE_H
#define WIN11_PERFPAGE_H

#include <QStringList>
#include <QVector>
#include <QWidget>

class HistoryBuffer;
class QScrollArea;

namespace Win11
{
    //! The Performance page of Windows 11 [TM11]: on the left the parts of
    //! the machine, each with a small graph of the last minute, on the right
    //! the selected part's graphs and figures. Two widgets painted by hand,
    //! the text worked out once a sample and only for what is shown.
    class PerformancePage : public QWidget
    {
        Q_OBJECT

        public:
            enum Kind { KindCpu = 0, KindMemory, KindDisk, KindNetwork, KindGpu };

            //! A graph: its caption, its scale and one or two series (the
            //! second dashed, without fill)
            struct Graph
            {
                QString              Caption;
                QString              MaxText;
                const HistoryBuffer *Series[2] { nullptr, nullptr };
                double               Max { 100.0 };
                int                  Weight { 1 };   ///< share of the graphs' height
            };
            //! A figure: its name over its value, or "name: value" in the facts
            struct Stat
            {
                QString Label;
                QString Value;
            };
            //! A part of the machine and what the page shows of it
            struct Part
            {
                Kind                   Type { KindCpu };
                int                    Index { 0 };       ///< in its provider
                QString                Title;             ///< "Disk 0 (sda)"
                QStringList            Lines;             ///< under the title in the list
                QString                Spec;              ///< right of the big title
                const HistoryBuffer   *Mini[2] { nullptr, nullptr };
                double                 MiniMax { 100.0 };
                QVector<Graph>         Graphs;
                bool                   Composition { false };
                double                 Shares[4] {};      ///< in use, modified, standby, free
                QVector<QVector<Stat>> Stats;             ///< rows of figures
                QVector<Stat>          Facts;
            };

            explicit PerformancePage(QWidget *parent = nullptr);
            void SetActive(bool active);
            void RefreshNow();

            const QVector<Part> &Parts() const { return this->m_parts; }
            int CurrentPart() const { return this->m_current; }
            void SetCurrentPart(int index);
            //! The part shown, as text to the clipboard (Ctrl+C).
            void Copy() const;
            //! Samples since the page started: the grid moves with them.
            quint64 Tick() const { return this->m_tick; }

        protected:
            void resizeEvent(QResizeEvent *event) override;

        private:
            void onSample();
            //! The parts in Windows 11's order: CPU, Memory, disks, adapters, GPUs.
            void rebuildParts();
            void updateList();
            void updateDetail();
            void layoutChildren();

            QScrollArea   *m_scroll;
            QWidget       *m_list;
            QWidget       *m_detail;
            QVector<Part>  m_parts;
            int            m_current { 0 };
            int            m_disks { -1 };      ///< the parts last listed
            int            m_networks { -1 };
            int            m_gpus { -1 };
            quint64        m_tick { 0 };
            bool           m_active { false };
    };
}

#endif // WIN11_PERFPAGE_H
