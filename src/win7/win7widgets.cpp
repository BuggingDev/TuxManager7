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

#include "win7widgets.h"
#include "../historybuffer.h"

#include <QFontMetrics>
#include <QIcon>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygon>

using namespace Win7;

QRect Win7::DrawSunkenBox(QPainter &p, const QRect &r)
{
    const int l = r.left(), t = r.top(), rt = r.right(), b = r.bottom();
    p.setPen(Colors::EdgeShadow());
    p.drawLine(l, t, rt - 1, t);
    p.drawLine(l, t, l, b - 1);
    p.setPen(Colors::EdgeDarkShadow());
    p.drawLine(l + 1, t + 1, rt - 2, t + 1);
    p.drawLine(l + 1, t + 1, l + 1, b - 2);
    p.setPen(Colors::EdgeLight());
    p.drawLine(l + 1, b - 1, rt - 1, b - 1);
    p.drawLine(rt - 1, t + 1, rt - 1, b - 1);
    p.setPen(Colors::EdgeHighlight());
    p.drawLine(l, b, rt, b);
    p.drawLine(rt, t, rt, b);
    return r.adjusted(2, 2, -2, -2);
}

QIcon Win7::UacShieldIcon()
{
    QIcon icon;
    for (int size : { 16, 24, 32, 48 })
    {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        const double s = size;
        // A heater shield: flat top, straight sides, rounded point at the bottom
        QPainterPath shield;
        shield.moveTo(s * 0.50, s * 0.04);
        shield.cubicTo(s * 0.66, s * 0.12, s * 0.80, s * 0.14, s * 0.92, s * 0.14);
        shield.lineTo(s * 0.92, s * 0.50);
        shield.cubicTo(s * 0.92, s * 0.76, s * 0.70, s * 0.88, s * 0.50, s * 0.97);
        shield.cubicTo(s * 0.30, s * 0.88, s * 0.08, s * 0.76, s * 0.08, s * 0.50);
        shield.lineTo(s * 0.08, s * 0.14);
        shield.cubicTo(s * 0.20, s * 0.14, s * 0.34, s * 0.12, s * 0.50, s * 0.04);
        shield.closeSubpath();

        const QColor blue(38, 92, 196), yellow(250, 196, 30);
        const QRectF quadrants[4] = { QRectF(0, 0, s / 2, s / 2), QRectF(s / 2, 0, s / 2, s / 2),
                                      QRectF(0, s / 2, s / 2, s / 2), QRectF(s / 2, s / 2, s / 2, s / 2) };
        const QColor fills[4] = { blue, yellow, yellow, blue };
        for (int i = 0; i < 4; ++i)
        {
            p.save();
            p.setClipRect(quadrants[i]);
            p.fillPath(shield, fills[i]);
            p.restore();
        }
        // a soft highlight on the upper half
        QLinearGradient shine(0, 0, 0, s * 0.55);
        shine.setColorAt(0.0, QColor(255, 255, 255, 110));
        shine.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillPath(shield, shine);
        p.setPen(QPen(QColor(60, 60, 60, 200), qMax(1.0, s / 24.0)));
        p.drawPath(shield);
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

QIcon Win7::CpuTrayIcon(double fraction)
{
    fraction = qBound(0.0, fraction, 1.0);
    QIcon icon;
    for (int size : { 16, 22, 24, 32 })
    {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        const QRect frame(1, 0, size - 2, size);
        p.fillRect(frame, Colors::GraphBackground());
        p.setPen(QColor(160, 160, 160));
        p.drawRect(frame.adjusted(0, 0, -1, -1));
        // LED rows from the bottom, lit up to the CPU usage
        const QRect inner = frame.adjusted(2, 2, -2, -2);
        const int rows = qMax(1, (inner.height() + 1) / 2);
        const int lit = qRound(fraction * rows);
        for (int r = 0; r < rows; ++r)
        {
            const int y = inner.bottom() - r * 2;
            p.fillRect(QRect(inner.left(), y, inner.width(), 1), r < lit ? Colors::MeterLit() : Colors::MeterUnlit());
        }
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

// ── Meter ─────────────────────────────────────────────────────────────────────

Meter::Meter(QWidget *parent) : QWidget(parent)
{
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void Meter::SetValue(double fraction, const QString &text)
{
    fraction = qBound(0.0, fraction, 1.0);
    if (qFuzzyCompare(fraction + 1.0, this->m_fraction + 1.0) && text == this->m_text)
        return;
    this->m_fraction = fraction;
    this->m_text = text;
    this->update();
}

QSize Meter::sizeHint() const
{
    return QSize(64, 140);
}

QSize Meter::minimumSizeHint() const
{
    return QSize(56, 48);
}

void Meter::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect inner = DrawSunkenBox(p, this->rect());
    p.fillRect(inner, Colors::GraphBackground());

    const QFontMetrics fm(this->font());
    const int capHeight = qMax(6, static_cast<int>(fm.capHeight()));
    const int textBaseline = inner.bottom() - 6;
    const int segTop = inner.top() + 4;
    const int segBottom = textBaseline - capHeight - 6;   // last row of the lowest segment

    constexpr int columnWidth = 16;
    constexpr int blockWidth = columnWidth * 2 + 1;
    const int x0 = inner.left() + (inner.width() - blockWidth) / 2;
    const int segments = qMax(0, (segBottom - segTop + 2) / 3);
    const int lit = qBound(0, qRound(this->m_fraction * segments), segments);

    for (int k = 0; k < segments; ++k)
    {
        const int yLow = segBottom - 3 * k;        // lower row of segment k (k = 0 is the bottom one)
        const int yHigh = yLow - 1;
        for (int column = 0; column < 2; ++column)
        {
            const int cx = x0 + column * (columnWidth + 1);
            if (k < lit)
            {
                p.fillRect(cx, yHigh, columnWidth, 2, Colors::MeterLit());
            } else
            {
                p.setPen(Colors::MeterUnlit());
                for (int i = 0; i < columnWidth; i += 2)
                {
                    p.drawPoint(cx + i, yHigh);
                    p.drawPoint(cx + i + 1, yLow);
                }
            }
        }
    }

    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setPen(Colors::MeterText());
    p.setFont(this->font());
    const int textWidth = fm.horizontalAdvance(this->m_text);
    p.drawText(inner.left() + (inner.width() - textWidth) / 2, textBaseline, this->m_text);
}

// ── HistoryGraph ──────────────────────────────────────────────────────────────

HistoryGraph::HistoryGraph(QWidget *parent) : QWidget(parent)
{
    this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void HistoryGraph::SetSeries(const QVector<Series> &series)
{
    this->m_series = series;
    this->update();
}

void HistoryGraph::SetMaximum(double maximum)
{
    this->m_maximum = maximum > 0.0 ? maximum : 1.0;
    this->update();
}

void HistoryGraph::SetScaleLabels(const QStringList &labels)
{
    if (labels == this->m_scaleLabels)
        return;
    this->m_scaleLabels = labels;
    this->update();
}

void HistoryGraph::Advance()
{
    ++this->m_ticks;
    this->update();
}

QSize HistoryGraph::sizeHint() const
{
    return QSize(200, 140);
}

QSize HistoryGraph::minimumSizeHint() const
{
    return QSize(40, 40);
}

void HistoryGraph::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QRect inner = DrawSunkenBox(p, this->rect());
    p.fillRect(inner, Colors::GraphBackground());

    QRect plot = inner;
    const bool networkStyle = !this->m_scaleLabels.isEmpty();
    if (networkStyle)
    {
        // Yellow scale column with a yellow axis line (Networking tab)
        const QFontMetrics fm(this->font());
        int labelWidth = 0;
        for (const QString &label : this->m_scaleLabels)
            labelWidth = qMax(labelWidth, fm.horizontalAdvance(label));
        const int axisX = inner.left() + qMax(34, labelWidth + 10);
        p.setPen(Colors::ScaleText());
        p.setFont(this->font());
        p.setRenderHint(QPainter::TextAntialiasing, true);
        const int n = this->m_scaleLabels.size();
        for (int i = 0; i < n; ++i)
        {
            const QString &label = this->m_scaleLabels.at(i);
            const int x = axisX - 1 - fm.horizontalAdvance(label);
            int baseline;
            if (i == 0)
                baseline = inner.top() + 1 + fm.ascent();
            else if (i == n - 1)
                baseline = inner.bottom() - 1 - fm.descent() + 1;
            else
                baseline = inner.top() + (inner.height() * i) / (n - 1) + fm.capHeight() / 2;
            p.drawText(x, baseline, label);
        }
        p.drawLine(axisX, inner.top(), axisX, inner.bottom());
        plot.setLeft(axisX + 1);
    }

    // Grid: vertical lines every 12 px moving with the data (2 px per sample)
    p.setPen(Colors::GraphGrid());
    const int phase = static_cast<int>((this->m_ticks * 2) % 12);
    for (int x = plot.right() - phase; x >= plot.left(); x -= 12)
        p.drawLine(x, plot.top(), x, plot.bottom());
    if (networkStyle)
    {
        // seven bands counted from the bottom
        const int pitch = qMax(12, plot.height() / 7);
        for (int y = plot.bottom() - pitch; y > plot.top(); y -= pitch)
            p.drawLine(plot.left(), y, plot.right(), y);
    } else
    {
        // every 12 px counted from the edge above the plot
        for (int y = plot.top() - 1 + 12; y <= plot.bottom(); y += 12)
            p.drawLine(plot.left(), y, plot.right(), y);
    }

    // Series: 2 px lines, newest sample on the right edge
    p.setClipRect(plot);
    const int plotHeight = plot.height();
    for (const Series &s : this->m_series)
    {
        if (!s.Buffer || s.Buffer->IsEmpty())
            continue;
        const int count = s.Buffer->Size();
        QPolygon line;
        line.reserve(qMin(count, plot.width() / 2 + 2));
        for (int age = 0; age < count; ++age)
        {
            const int x = plot.right() - 1 - 2 * age;
            if (x < plot.left() - 2)
                break;
            const double value = qBound(0.0, s.Buffer->At(count - 1 - age) * s.Scale / this->m_maximum, 1.0);
            const int y = plot.bottom() - 1 - qRound(value * (plotHeight - 2));
            line << QPoint(x, y);
        }
        if (line.size() == 1)
            line << QPoint(line.first().x() + 1, line.first().y());
        p.setPen(QPen(s.Color, 1));
        p.drawPolyline(line);
        line.translate(0, 1);
        p.drawPolyline(line);
        line.translate(1, -1);
        p.drawPolyline(line);
    }
}
