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

#ifndef WIN7_WIN7WIDGETS_H
#define WIN7_WIN7WIDGETS_H

#include "apptheme.h"

#include <QColor>
#include <QIcon>
#include <QStringList>
#include <QVector>
#include <QWidget>

class HistoryBuffer;

namespace Win7
{
    //! Colours measured on Windows 7 Task Manager screenshots (see
    //! docs/windows7.md for the sources).
    namespace Colors
    {
        inline QColor GraphBackground() { return QColor(0, 0, 0); }
        inline QColor GraphGrid()       { return QColor(0, 128, 64); }
        inline QColor CpuLine()         { return QColor(0, 255, 0); }
        inline QColor KernelLine()      { return QColor(255, 0, 0); }
        inline QColor MemoryLine()      { return QColor(0, 128, 255); }
        inline QColor NetworkTotal()    { return QColor(0, 255, 0); }
        inline QColor NetworkSent()     { return QColor(255, 0, 0); }
        inline QColor NetworkReceived() { return QColor(255, 255, 0); }
        inline QColor ScaleText()       { return QColor(255, 255, 0); }
        inline QColor MeterLit()        { return QColor(0, 255, 0); }
        inline QColor MeterUnlit()      { return QColor(0, 128, 0); }
        inline QColor MeterText()       { return QColor(0, 255, 0); }
        // EDGE_SUNKEN: outer/inner top-left shadow, inner/outer bottom-right light
        inline QColor EdgeShadow()      { return AppTheme::Adapt(QColor(160, 160, 160)); }
        inline QColor EdgeDarkShadow()  { return AppTheme::Adapt(QColor(105, 105, 105)); }
        inline QColor EdgeLight()       { return AppTheme::Adapt(QColor(227, 227, 227)); }
        inline QColor EdgeHighlight()   { return AppTheme::Adapt(QColor(255, 255, 255)); }
    }

    //! Draws the two pixel sunken edge of the Windows 7 graph boxes and
    //! returns the area inside it.
    QRect DrawSunkenBox(class QPainter &p, const QRect &outer);

    //! The four colour "needs administrator" shield drawn on buttons,
    //! painted here (no image file).
    QIcon UacShieldIcon();

    //! The notification area icon: a small green CPU meter.
    QIcon CpuTrayIcon(double fraction);

    //! The LED bar of "CPU Usage" and "Memory": two columns of 16 px wide
    //! segments, 2 px high with a 1 px gap; unlit segments are a dotted
    //! dark green, the value is printed below in green.
    class Meter : public QWidget
    {
        Q_OBJECT

        public:
            explicit Meter(QWidget *parent = nullptr);
            void SetValue(double fraction, const QString &text);
            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;

        private:
            double  m_fraction { 0.0 };
            QString m_text;
    };

    //! A scrolling history graph: black, a 12 px green grid that moves 2 px
    //! per sample with the data, 2 px wide lines, newest sample on the right.
    class HistoryGraph : public QWidget
    {
        Q_OBJECT

        public:
            struct Series
            {
                const HistoryBuffer *Buffer { nullptr };
                QColor Color;
                double Scale { 1.0 };   ///< multiplies the stored values
            };

            explicit HistoryGraph(QWidget *parent = nullptr);
            void SetSeries(const QVector<Series> &series);
            //! Values are plotted from 0 to this maximum (after Scale).
            void SetMaximum(double maximum);
            double Maximum() const { return this->m_maximum; }
            //! Labels drawn in a yellow column on the left (Networking tab):
            //! top, middle and bottom, e.g. "1 %", "0.50 %", "0 %".
            void SetScaleLabels(const QStringList &labels);
            //! Moves the grid one step; call once per new sample.
            void Advance();
            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;

        private:
            QVector<Series> m_series;
            QStringList     m_scaleLabels;
            double          m_maximum { 100.0 };
            quint64         m_ticks { 0 };
    };
}

#endif // WIN7_WIN7WIDGETS_H
