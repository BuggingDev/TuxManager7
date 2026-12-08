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

#include "perfpage.h"

#include "win11widgets.h"
#include "../configuration.h"
#include "../historybuffer.h"
#include "../metrics.h"
#include "../win7/apptheme.h"

#include <QAction>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>

#include <cmath>

using namespace Win11;

namespace
{
    // Windows 11's Performance page at 96 dpi [TM11]
    namespace Geo
    {
        // The list of parts
        constexpr int ListWidth = 237;          // to the graphs' left edge
        constexpr int ItemLeft = 3;
        constexpr int ItemTop = 7;
        constexpr int ItemWidth = 204;
        constexpr int ItemHeight = 60;          // with one line under the title
        constexpr int ItemHeightTwo = 66;       // with two
        constexpr int MiniLeft = 10;
        constexpr int MiniTop = 10;
        constexpr int MiniWidth = 60;
        constexpr int TextLeft = 80;
        constexpr int TextRight = 8;
        constexpr int TitleBaseline = 22;
        constexpr int TitleSize = 15;
        constexpr int LineBaseline = 38;
        constexpr int LineStep = 15;
        constexpr int LineSize = 12;
        // The selected part
        constexpr int DetailRight = 24;
        constexpr int HeadingBaseline = 41;
        constexpr int HeadingSize = 28;
        constexpr int HeadingLeft = -2;         // the glyph's bearing meets the graph's edge
        constexpr int SpecSize = 15;
        constexpr int SpecGap = 16;
        constexpr int CaptionBaseline = 64;
        constexpr int CaptionSize = 11;
        constexpr int CaptionToGraph = 5;       // a caption's baseline to its graph
        constexpr int GraphToTime = 14;         // a graph's bottom to the time labels' baseline
        constexpr int TimeToCaption = 23;       // the time labels to the next graph's caption
        constexpr int CompositionBaseline = 33; // below the graph
        constexpr int BarTop = 40;
        constexpr int BarHeight = 52;
        constexpr int StatsAfterBar = 128;      // the graph's bottom to the first figure's name
        constexpr int StatsAfterGraph = 51;     // the same without the bar
        constexpr int StatRow = 51;
        constexpr int StatValue = 27;           // a name's baseline to its value's
        constexpr int StatGap = 20;
        constexpr int StatLabelSize = 12;
        constexpr int StatValueSize = 21;
        constexpr int FactsGap = 50;
        constexpr int FactRow = 18;
        constexpr int FactValueGap = 15;
        constexpr int Bottom = 24;              // below the last value's baseline
        constexpr int GridRows = 10;
        constexpr int GridStep = 3;             // samples between two vertical grid lines
        constexpr int MinGraph = 40;
    }

    // ── Colours ───────────────────────────────────────────────────────────────

    struct Palette
    {
        QRgb LightLine;
        QRgb DarkLine;
        QRgb DarkFill;   ///< laid over the graph at 37.5 %
    };

    const Palette &paletteOf(PerformancePage::Kind kind)
    {
        // Sampled from Windows 11 in dark mode [TM11]; in light mode the
        // lines of Windows 10 (docs/windows7.md)
        static const Palette palettes[] = {
            { 0x117dbb, 0x39b8e3, 0x005974 },   // CPU
            { 0x8b12ae, 0x5c9efa, 0x002461 },   // Memory
            { 0x4da60c, 0x84c718, 0x4e7c00 },   // Disk
            { 0xa74f01, 0xf5628e, 0x890031 },   // Ethernet, Wi-Fi
            { 0x8e2ec0, 0xde68f2, 0x840091 },   // GPU
        };
        return palettes[qBound(0, int(kind), 4)];
    }

    QColor lineColour(PerformancePage::Kind kind)
    {
        const Palette &p = paletteOf(kind);
        return Colors::Pick(p.LightLine, p.DarkLine);
    }

    QColor fillColour(PerformancePage::Kind kind)
    {
        const bool dark = Win7::AppTheme::IsDark();
        QColor fill = dark ? QColor(paletteOf(kind).DarkFill) : lineColour(kind);
        fill.setAlphaF(dark ? 0.375 : 0.1);
        return fill;
    }

    //! Light: the line over white at the given share
    QColor tint(PerformancePage::Kind kind, double share)
    {
        const QColor line = lineColour(kind);
        const auto mix = [share](int c) { return qRound(255.0 + (c - 255.0) * share); };
        return QColor(mix(line.red()), mix(line.green()), mix(line.blue()));
    }

    QColor frameColour(PerformancePage::Kind kind)
    {
        return Win7::AppTheme::IsDark() ? QColor(0x757575) : lineColour(kind);
    }

    QColor gridColour(PerformancePage::Kind kind)
    {
        return Win7::AppTheme::IsDark() ? QColor(0x2c2c2c) : tint(kind, 0.15);
    }

    QColor miniBackground()
    {
        return Colors::Pick(0xffffff, 0x292929);
    }

    // ── Numbers as Windows 11 writes them ─────────────────────────────────────

    QString number(double value, int decimals)
    {
        return QLocale().toString(value, 'f', decimals);
    }

    QString percent(double value)
    {
        return QStringLiteral("%1%").arg(qRound(qBound(0.0, value, 100.0)));
    }

    //! 962 MB, 1.2 GB, 31.9 GB
    QString sizeText(double bytes)
    {
        const double kb = 1024.0;
        if (bytes < kb * kb)
            return QStringLiteral("%1 KB").arg(number(bytes / kb, 0));
        if (bytes < kb * kb * kb)
            return QStringLiteral("%1 MB").arg(number(bytes / (kb * kb), 0));
        if (bytes < kb * kb * kb * kb)
            return QStringLiteral("%1 GB").arg(number(bytes / (kb * kb * kb), 1));
        return QStringLiteral("%1 TB").arg(number(bytes / (kb * kb * kb * kb), 1));
    }

    //! Caches: 480 KB, 7.5 MB, 18.0 MB
    QString cacheText(qint64 bytes)
    {
        if (bytes < 1024 * 1024)
            return QStringLiteral("%1 KB").arg(number(double(bytes) / 1024.0, 0));
        return QStringLiteral("%1 MB").arg(number(double(bytes) / (1024.0 * 1024.0), 1));
    }

    //! 0 KB/s, 12.3 KB/s, 7.6 MB/s
    QString rateText(double bytesPerSecond)
    {
        const double kb = 1024.0;
        if (bytesPerSecond < kb * kb)
        {
            const double value = bytesPerSecond / kb;
            return QStringLiteral("%1 KB/s").arg(value < 0.05 ? QStringLiteral("0") : number(value, 1));
        }
        if (bytesPerSecond < kb * kb * kb)
            return QStringLiteral("%1 MB/s").arg(number(bytesPerSecond / (kb * kb), 1));
        return QStringLiteral("%1 GB/s").arg(number(bytesPerSecond / (kb * kb * kb), 1));
    }

    //! Bits per second in one unit for several values: Kbps, Mbps or Gbps
    struct BitUnit
    {
        double  Divisor;
        QString Name;
    };

    BitUnit bitUnitFor(double bytesPerSecond)
    {
        const double bits = bytesPerSecond * 8.0;
        if (bits < 1000.0 * 1000.0)
            return { 1000.0, QStringLiteral("Kbps") };
        if (bits < 1000.0 * 1000.0 * 1000.0)
            return { 1000.0 * 1000.0, QStringLiteral("Mbps") };
        return { 1000.0 * 1000.0 * 1000.0, QStringLiteral("Gbps") };
    }

    QString bitsValue(double bytesPerSecond, const BitUnit &unit)
    {
        const double value = bytesPerSecond * 8.0 / unit.Divisor;
        return value < 0.05 ? QStringLiteral("0") : number(value, 1);
    }

    QString bitsText(double bytesPerSecond)
    {
        const BitUnit unit = bitUnitFor(bytesPerSecond);
        return bitsValue(bytesPerSecond, unit) + QLatin1Char(' ') + unit.Name;
    }

    //! The smallest 1, 2 or 5 times a power of ten that holds the value
    double niceCeiling(double value)
    {
        if (value <= 1.0)
            return 1.0;
        const double power = std::pow(10.0, std::floor(std::log10(value)));
        for (double step : { 1.0, 2.0, 5.0, 10.0 })
        {
            if (step * power >= value)
                return step * power;
        }
        return 10.0 * power;
    }

    //! The largest value of the series in the graph's time window
    double peak(const HistoryBuffer *const series[2], int samples)
    {
        double most = 0.0;
        for (int s = 0; s < 2; ++s)
        {
            const HistoryBuffer *history = series[s];
            if (!history)
                continue;
            const int count = qMin(history->Size(), samples);
            for (int k = 0; k < count; ++k)
                most = qMax(most, history->At(history->Size() - 1 - k));
        }
        return most;
    }

    //! A transfer graph's scale: 100 KB/s at least, else 1-2-5 steps
    double rateCeiling(double bytesPerSecond, QString *text)
    {
        const double kb = 1024.0;
        double ceiling = 0.0;
        if (bytesPerSecond <= 100.0 * kb)
        {
            ceiling = 100.0 * kb;
            *text = QStringLiteral("100 KB/s");
        } else if (bytesPerSecond < kb * kb * kb)
        {
            const bool mb = bytesPerSecond >= kb * kb;
            const double unit = mb ? kb * kb : kb;
            const double value = niceCeiling(bytesPerSecond / unit);
            ceiling = value * unit;
            *text = QStringLiteral("%1 %2").arg(number(value, 0), mb ? QStringLiteral("MB/s") : QStringLiteral("KB/s"));
        } else
        {
            const double value = niceCeiling(bytesPerSecond / (kb * kb * kb));
            ceiling = value * kb * kb * kb;
            *text = QStringLiteral("%1 GB/s").arg(number(value, 0));
        }
        return ceiling;
    }

    //! A throughput graph's scale: 100 Kbps at least, else 1-2-5 steps
    double bitsCeiling(double bytesPerSecond, QString *text)
    {
        const double bits = qMax(bytesPerSecond * 8.0, 100.0 * 1000.0);
        const BitUnit unit = bitUnitFor(bits / 8.0);
        const double value = niceCeiling(bits / unit.Divisor);
        *text = QStringLiteral("%1 %2").arg(number(value, 0), unit.Name);
        return value * unit.Divisor / 8.0;
    }

    //! Days:hours:minutes:seconds, e.g. 0:12:08:21
    QString uptimeText(qint64 seconds)
    {
        return QStringLiteral("%1:%2:%3:%4")
            .arg(seconds / 86400)
            .arg((seconds / 3600) % 24, 2, 10, QLatin1Char('0'))
            .arg((seconds / 60) % 60, 2, 10, QLatin1Char('0'))
            .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }

    // ── What /proc and /sys say ───────────────────────────────────────────────

    QByteArray readFirstLine(const QString &path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return QByteArray();
        return file.readLine().trimmed();
    }

    //! /proc/meminfo in KB
    QHash<QByteArray, qint64> readMeminfo()
    {
        QHash<QByteArray, qint64> values;
        QFile file(QStringLiteral("/proc/meminfo"));
        if (!file.open(QIODevice::ReadOnly))
            return values;
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (const QByteArray &line : lines)
        {
            const int colon = line.indexOf(':');
            if (colon <= 0)
                continue;
            const QList<QByteArray> parts = line.mid(colon + 1).simplified().split(' ');
            values.insert(line.left(colon), parts.value(0).toLongLong());
        }
        return values;
    }

    //! What the CPU page lists right of the figures; read once
    struct CpuFacts
    {
        enum Virtualization { VirtUnknown = 0, VirtEnabled, VirtDisabled, VirtNotCapable };
        int            Sockets { 0 };
        int            Cores { 0 };
        qint64         L1 { 0 };
        qint64         L2 { 0 };
        qint64         L3 { 0 };
        Virtualization Virt { VirtUnknown };
    };

    qint64 cacheBytes(const QByteArray &size)
    {
        // "48K", "1280K", "18432K"
        const QByteArray digits = size.trimmed();
        if (digits.isEmpty())
            return 0;
        const char unit = digits.at(digits.size() - 1);
        const qint64 value = (unit >= '0' && unit <= '9') ? digits.toLongLong() : digits.left(digits.size() - 1).toLongLong();
        switch (unit)
        {
            case 'K': return value * 1024;
            case 'M': return value * 1024 * 1024;
            case 'G': return value * 1024 * 1024 * 1024;
            default:  return value;
        }
    }

    const CpuFacts &cpuFacts()
    {
        static const CpuFacts facts = []()
        {
            CpuFacts f;
            QSet<QByteArray> packages;
            QSet<QByteArray> cores;
            QSet<QByteArray> caches;
            const QDir cpus(QStringLiteral("/sys/devices/system/cpu"));
            const QStringList names = cpus.entryList({ QStringLiteral("cpu[0-9]*") }, QDir::Dirs);
            for (const QString &name : names)
            {
                const QString base = cpus.filePath(name);
                const QByteArray package = readFirstLine(base + QStringLiteral("/topology/physical_package_id"));
                if (!package.isEmpty())
                {
                    packages.insert(package);
                    cores.insert(package + ':' + readFirstLine(base + QStringLiteral("/topology/core_id")));
                }
                // Each cache once: the CPUs that share it list the same ones
                const QDir cacheDir(base + QStringLiteral("/cache"));
                const QStringList indexes = cacheDir.entryList({ QStringLiteral("index*") }, QDir::Dirs);
                for (const QString &index : indexes)
                {
                    const QString path = cacheDir.filePath(index);
                    const QByteArray level = readFirstLine(path + QStringLiteral("/level"));
                    const QByteArray key = level + '/' + readFirstLine(path + QStringLiteral("/type")) + '/'
                                           + readFirstLine(path + QStringLiteral("/shared_cpu_list"));
                    if (caches.contains(key))
                        continue;
                    caches.insert(key);
                    const qint64 bytes = cacheBytes(readFirstLine(path + QStringLiteral("/size")));
                    if (level == "1")
                        f.L1 += bytes;
                    else if (level == "2")
                        f.L2 += bytes;
                    else if (level == "3")
                        f.L3 += bytes;
                }
            }
            f.Sockets = packages.size();
            f.Cores = cores.size();

            // Virtualization: usable when KVM is there, else whether the CPU could
            QFile cpuinfo(QStringLiteral("/proc/cpuinfo"));
            if (cpuinfo.open(QIODevice::ReadOnly))
            {
                while (!cpuinfo.atEnd())
                {
                    const QByteArray line = cpuinfo.readLine();
                    if (!line.startsWith("flags"))
                        continue;
                    const QList<QByteArray> flags = line.mid(line.indexOf(':') + 1).simplified().split(' ');
                    const bool capable = flags.contains("vmx") || flags.contains("svm");
                    if (QFile::exists(QStringLiteral("/dev/kvm")))
                        f.Virt = CpuFacts::VirtEnabled;
                    else
                        f.Virt = capable ? CpuFacts::VirtDisabled : CpuFacts::VirtNotCapable;
                    break;
                }
            }
            return f;
        }();
        return facts;
    }

    // ── Painting ──────────────────────────────────────────────────────────────

    //! A graph as Windows 11 draws it: the grid of a big graph, the first
    //! series filled, the second dashed, the newest sample at the right
    void paintGraph(QPainter &p, const QWidget *widget, const QRect &frame, PerformancePage::Kind kind,
                    const HistoryBuffer *const series[2], double max, bool grid, quint64 tick, bool mini)
    {
        p.fillRect(frame, mini ? miniBackground() : Colors::Content());
        const QRect inner = frame.adjusted(1, 1, -1, -1);
        if (inner.width() < 2 || inner.height() < 2)
            return;
        const int samples = qMax(2, CFG->PerfGraphWindowSec);
        const double step = double(inner.width()) / double(samples - 1);
        const double right = inner.left() + inner.width();
        const double bottom = inner.top() + inner.height();

        if (grid)
        {
            const QColor colour = gridColour(kind);
            for (int i = 1; i < Geo::GridRows; ++i)
            {
                const int y = inner.top() + qRound(double(inner.height()) * i / Geo::GridRows);
                p.fillRect(QRect(inner.left(), y, inner.width(), 1), colour);
            }
            // The vertical lines move left with the samples
            for (int k = int(tick % Geo::GridStep); k < samples; k += Geo::GridStep)
            {
                const int x = qRound(right - k * step);
                if (x > inner.left() && x < inner.right())
                    p.fillRect(QRect(x, inner.top(), 1, inner.height()), colour);
            }
        }

        if (max > 0.0)
        {
            p.save();
            p.setClipRect(inner);
            p.setRenderHint(QPainter::Antialiasing, true);
            for (int s = 0; s < 2; ++s)
            {
                const HistoryBuffer *history = series[s];
                if (!history || history->IsEmpty())
                    continue;
                const int count = qMin(history->Size(), samples);
                QPolygonF line;
                line.reserve(count + 2);
                for (int k = count - 1; k >= 0; --k)
                {
                    const double value = qBound(0.0, history->At(history->Size() - 1 - k) / max, 1.0);
                    line << QPointF(right - k * step, bottom - value * inner.height() + 0.5);
                }
                if (s == 0)
                {
                    QPolygonF area = line;
                    area << QPointF(line.last().x(), bottom) << QPointF(line.first().x(), bottom);
                    p.setPen(Qt::NoPen);
                    p.setBrush(fillColour(kind));
                    p.drawPolygon(area);
                }
                QPen pen(lineColour(kind), Px(widget, 1));
                if (s == 1)
                    pen.setDashPattern({ 3.0, 3.0 });
                p.setPen(pen);
                p.setBrush(Qt::NoBrush);
                p.drawPolyline(line);
            }
            p.restore();
        }

        const QColor edge = frameColour(kind);
        p.fillRect(QRect(frame.left(), frame.top(), frame.width(), 1), edge);
        p.fillRect(QRect(frame.left(), frame.bottom(), frame.width(), 1), edge);
        p.fillRect(QRect(frame.left(), frame.top(), 1, frame.height()), edge);
        p.fillRect(QRect(frame.right(), frame.top(), 1, frame.height()), edge);
    }

    //! Memory composition: in use and modified filled, standby and free
    //! empty, a line between each [TM11]
    void paintComposition(QPainter &p, const QRect &bar, PerformancePage::Kind kind, const double shares[4])
    {
        p.fillRect(bar, Colors::Content());
        const QColor line = lineColour(kind);
        const QColor fill = fillColour(kind);
        const QRect inner = bar.adjusted(1, 1, -1, -1);
        double total = 0.0;
        for (int i = 0; i < 4; ++i)
            total += qMax(0.0, shares[i]);
        if (total > 0.0 && inner.width() > 4)
        {
            // Three lines inside the bar part it
            const int room = inner.width() - 3;
            int x = inner.left();
            double done = 0.0;
            for (int i = 0; i < 4; ++i)
            {
                done += qMax(0.0, shares[i]);
                const int end = inner.left() + qRound(room * done / total) + i;
                const int width = qMax(0, end - x);
                if (i < 2)
                    p.fillRect(QRect(x, inner.top(), width, inner.height()), fill);
                x += width;
                if (i < 3)
                {
                    p.fillRect(QRect(x, inner.top(), 1, inner.height()), line);
                    ++x;
                }
            }
        }
        p.fillRect(QRect(bar.left(), bar.top(), bar.width(), 1), line);
        p.fillRect(QRect(bar.left(), bar.bottom(), bar.width(), 1), line);
        p.fillRect(QRect(bar.left(), bar.top(), 1, bar.height()), line);
        p.fillRect(QRect(bar.right(), bar.top(), 1, bar.height()), line);
    }

    int itemHeight(const PerformancePage::Part &part)
    {
        return part.Lines.size() > 1 ? Geo::ItemHeightTwo : Geo::ItemHeight;
    }

    // ── The list of parts ─────────────────────────────────────────────────────

    class PartList : public QWidget
    {
        public:
            explicit PartList(PerformancePage *page) : QWidget(nullptr), m_page(page)
            {
                this->setMouseTracking(true);
                this->setFocusPolicy(Qt::StrongFocus);
                this->setAttribute(Qt::WA_OpaquePaintEvent);
            }

            int ContentHeight() const
            {
                int height = 2 * Geo::ItemTop;
                for (const PerformancePage::Part &part : this->m_page->Parts())
                    height += itemHeight(part);
                return Px(this, height);
            }

            QRect ItemRect(int index) const
            {
                const QVector<PerformancePage::Part> &parts = this->m_page->Parts();
                int top = Geo::ItemTop;
                for (int i = 0; i < index && i < parts.size(); ++i)
                    top += itemHeight(parts.at(i));
                if (index < 0 || index >= parts.size())
                    return QRect();
                return QRect(Px(this, Geo::ItemLeft), Px(this, top), Px(this, Geo::ItemWidth),
                             Px(this, itemHeight(parts.at(index))));
            }

        protected:
            void paintEvent(QPaintEvent *event) override
            {
                QPainter p(this);
                p.fillRect(event->rect(), Colors::Content());
                const QVector<PerformancePage::Part> &parts = this->m_page->Parts();
                const QColor text = this->palette().color(QPalette::WindowText);
                const QColor info = Colors::InfoText();
                const QFont titleFont = UiFont(this, Geo::TitleSize);
                const QFont lineFont = UiFont(this, Geo::LineSize);
                for (int i = 0; i < parts.size(); ++i)
                {
                    const QRect r = this->ItemRect(i);
                    if (!r.intersects(event->rect()))
                        continue;
                    const PerformancePage::Part &part = parts.at(i);
                    QStyle::State state = QStyle::State_None;
                    if (i == this->m_page->CurrentPart())
                        state |= QStyle::State_Selected;
                    if (i == this->m_hover)
                        state |= QStyle::State_MouseOver;
                    if (state != QStyle::State_None)
                        PaintItemPanel(p, this, r, state);

                    // The small graph: 40 px tall, 46 with two lines
                    const QRect mini(r.left() + Px(this, Geo::MiniLeft), r.top() + Px(this, Geo::MiniTop),
                                     Px(this, Geo::MiniWidth), r.height() - Px(this, 2 * Geo::MiniTop));
                    paintGraph(p, this, mini, part.Type, part.Mini, part.MiniMax, false, 0, true);

                    const int left = r.left() + Px(this, Geo::TextLeft);
                    const QRect textRect(left, r.top(), r.right() - Px(this, Geo::TextRight) - left, r.height());
                    p.setPen(text);
                    p.setFont(titleFont);
                    DrawTextAt(p, textRect, r.top() + Px(this, Geo::TitleBaseline), Qt::AlignLeft, part.Title);
                    p.setPen(info);
                    p.setFont(lineFont);
                    for (int l = 0; l < part.Lines.size() && l < 2; ++l)
                    {
                        DrawTextAt(p, textRect, r.top() + Px(this, Geo::LineBaseline + l * Geo::LineStep), Qt::AlignLeft,
                                   part.Lines.at(l));
                    }
                }
            }

            void mouseMoveEvent(QMouseEvent *event) override
            {
                this->setHover(this->hitTest(event->position().toPoint()));
            }

            void leaveEvent(QEvent *) override
            {
                this->setHover(-1);
            }

            void mousePressEvent(QMouseEvent *event) override
            {
                if (event->button() != Qt::LeftButton)
                    return;
                const int index = this->hitTest(event->position().toPoint());
                if (index >= 0)
                    this->m_page->SetCurrentPart(index);
            }

            void keyPressEvent(QKeyEvent *event) override
            {
                const int count = this->m_page->Parts().size();
                int index = this->m_page->CurrentPart();
                switch (event->key())
                {
                    case Qt::Key_Up:   index = qMax(0, index - 1); break;
                    case Qt::Key_Down: index = qMin(count - 1, index + 1); break;
                    case Qt::Key_Home: index = 0; break;
                    case Qt::Key_End:  index = count - 1; break;
                    default:
                        QWidget::keyPressEvent(event);
                        return;
                }
                if (index >= 0)
                    this->m_page->SetCurrentPart(index);
            }

        private:
            int hitTest(const QPoint &pos) const
            {
                for (int i = 0; i < this->m_page->Parts().size(); ++i)
                {
                    if (this->ItemRect(i).contains(pos))
                        return i;
                }
                return -1;
            }

            void setHover(int index)
            {
                if (this->m_hover == index)
                    return;
                this->m_hover = index;
                this->update();
            }

            PerformancePage *m_page;
            int              m_hover { -1 };
    };

    // ── The selected part ─────────────────────────────────────────────────────

    class PartDetail : public QWidget
    {
        public:
            explicit PartDetail(PerformancePage *page) : QWidget(page), m_page(page)
            {
                this->setAttribute(Qt::WA_OpaquePaintEvent);
            }

        protected:
            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                p.fillRect(this->rect(), Colors::Content());
                const QVector<PerformancePage::Part> &parts = this->m_page->Parts();
                if (parts.isEmpty())
                    return;
                const PerformancePage::Part &part = parts.at(qBound(0, this->m_page->CurrentPart(), parts.size() - 1));
                const QColor text = this->palette().color(QPalette::WindowText);
                const QColor info = Colors::InfoText();
                const int right = this->width() - Px(this, Geo::DetailRight);
                const int full = this->height();

                // The part and its model
                const QFont headingFont = UiFont(this, Geo::HeadingSize);
                p.setFont(headingFont);
                p.setPen(text);
                const int headingLeft = Px(this, Geo::HeadingLeft);
                DrawTextAt(p, QRect(headingLeft, 0, right - headingLeft, full), Px(this, Geo::HeadingBaseline), Qt::AlignLeft,
                           part.Title);
                const int specLeft = headingLeft + QFontMetrics(headingFont).horizontalAdvance(part.Title) + Px(this, Geo::SpecGap);
                p.setFont(UiFont(this, Geo::SpecSize));
                DrawTextAt(p, QRect(specLeft, 0, qMax(0, right - specLeft), full), Px(this, Geo::HeadingBaseline), Qt::AlignRight,
                           part.Spec);

                // The graphs fill what the figures leave
                // The figures, or the facts beside them when they are longer
                const int rows = part.Stats.size();
                const int statsHeight = qMax(rows > 0 ? (rows - 1) * Geo::StatRow + Geo::StatValue : 0,
                                             qMax(0, int(part.Facts.size()) - 1) * Geo::FactRow);
                const int afterGraph = part.Composition ? Geo::StatsAfterBar : Geo::StatsAfterGraph;
                const int count = part.Graphs.size();
                const int firstTop = Px(this, Geo::CaptionBaseline + Geo::CaptionToGraph);
                const int between = Px(this, Geo::GraphToTime + Geo::TimeToCaption + Geo::CaptionToGraph);
                int lastBottom = full - Px(this, Geo::Bottom + statsHeight + afterGraph);
                int weights = 0;
                for (const PerformancePage::Graph &graph : part.Graphs)
                    weights += qMax(1, graph.Weight);
                const int room = qMax(count * Px(this, Geo::MinGraph), lastBottom - firstTop - (count - 1) * between);
                const QFont captionFont = UiFont(this, Geo::CaptionSize);
                const QString window = PerformancePage::tr("%n seconds", nullptr, CFG->PerfGraphWindowSec);
                int top = firstTop;
                int used = 0;
                for (int g = 0; g < count; ++g)
                {
                    const PerformancePage::Graph &graph = part.Graphs.at(g);
                    const int height = g == count - 1 ? room - used : room * qMax(1, graph.Weight) / qMax(1, weights);
                    used += height;
                    const QRect frame(0, top, right, height + 1);
                    p.setFont(captionFont);
                    p.setPen(info);
                    const int caption = top - Px(this, Geo::CaptionToGraph);
                    DrawTextAt(p, QRect(0, 0, right, full), caption, Qt::AlignLeft, graph.Caption);
                    DrawTextAt(p, QRect(0, 0, right, full), caption, Qt::AlignRight, graph.MaxText);
                    paintGraph(p, this, frame, part.Type, graph.Series, graph.Max, true, this->m_page->Tick(), false);
                    p.setFont(captionFont);
                    p.setPen(info);
                    const int time = frame.bottom() + Px(this, Geo::GraphToTime);
                    DrawTextAt(p, QRect(0, 0, right, full), time, Qt::AlignLeft, window);
                    DrawTextAt(p, QRect(0, 0, right, full), time, Qt::AlignRight, QStringLiteral("0"));
                    lastBottom = frame.bottom();
                    top = frame.bottom() + between;
                }

                if (part.Composition)
                {
                    p.setFont(captionFont);
                    p.setPen(info);
                    DrawTextAt(p, QRect(0, 0, right, full), lastBottom + Px(this, Geo::CompositionBaseline), Qt::AlignLeft,
                               PerformancePage::tr("Memory composition"));
                    paintComposition(p, QRect(0, lastBottom + Px(this, Geo::BarTop), right, Px(this, Geo::BarHeight)), part.Type,
                                     part.Shares);
                }

                // The figures: name over value, side by side
                const int statsTop = lastBottom + Px(this, afterGraph);
                const QFont labelFont = UiFont(this, Geo::StatLabelSize);
                const QFont valueFont = UiFont(this, Geo::StatValueSize);
                const QFontMetrics labelMetrics(labelFont);
                const QFontMetrics valueMetrics(valueFont);
                int widest = 0;
                for (int r = 0; r < rows; ++r)
                {
                    int x = 0;
                    const int baseline = statsTop + r * Px(this, Geo::StatRow);
                    for (const PerformancePage::Stat &stat : part.Stats.at(r))
                    {
                        const int width = qMax(labelMetrics.horizontalAdvance(stat.Label), valueMetrics.horizontalAdvance(stat.Value));
                        p.setFont(labelFont);
                        p.setPen(info);
                        DrawTextAt(p, QRect(x, 0, width + 1, full), baseline, Qt::AlignLeft, stat.Label);
                        p.setFont(valueFont);
                        p.setPen(text);
                        DrawTextAt(p, QRect(x, 0, width + 1, full), baseline + Px(this, Geo::StatValue), Qt::AlignLeft, stat.Value);
                        x += width + Px(this, Geo::StatGap);
                    }
                    widest = qMax(widest, x - Px(this, Geo::StatGap));
                }

                // The facts: "name: value" right of the figures
                if (part.Facts.isEmpty())
                    return;
                const int factsLeft = widest + Px(this, Geo::FactsGap);
                int labelWidth = 0;
                for (const PerformancePage::Stat &fact : part.Facts)
                    labelWidth = qMax(labelWidth, labelMetrics.horizontalAdvance(fact.Label));
                const int valueLeft = factsLeft + labelWidth + Px(this, Geo::FactValueGap);
                p.setFont(labelFont);
                for (int i = 0; i < part.Facts.size(); ++i)
                {
                    const int baseline = statsTop + i * Px(this, Geo::FactRow);
                    p.setPen(info);
                    DrawTextAt(p, QRect(factsLeft, 0, labelWidth + 1, full), baseline, Qt::AlignLeft, part.Facts.at(i).Label);
                    p.setPen(text);
                    DrawTextAt(p, QRect(valueLeft, 0, qMax(0, right - valueLeft), full), baseline, Qt::AlignLeft,
                               part.Facts.at(i).Value);
                }
            }

        private:
            PerformancePage *m_page;
    };

    bool listedNetwork(const Network::NetworkInfo &adapter)
    {
        // Windows lists the adapters, not the loopback
        return adapter.Name != QLatin1String("lo") && !adapter.Name.startsWith(QLatin1String("loopback"))
               && !adapter.Type.contains(QLatin1String("Loopback"), Qt::CaseInsensitive);
    }
}

// ── PerformancePage ───────────────────────────────────────────────────────────

PerformancePage::PerformancePage(QWidget *parent) : QWidget(parent)
{
    this->m_scroll = new QScrollArea(this);
    this->m_scroll->setFrameShape(QFrame::NoFrame);
    this->m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->m_scroll->setWidgetResizable(true);
    this->m_list = new PartList(this);
    this->m_scroll->setWidget(this->m_list);
    this->m_scroll->viewport()->setAutoFillBackground(false);
    this->m_detail = new PartDetail(this);
    this->setFocusProxy(this->m_list);

    // Ctrl+C copies what the page shows, as in Windows
    auto *copy = new QAction(this);
    copy->setShortcut(QKeySequence::Copy);
    copy->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(copy, &QAction::triggered, this, &PerformancePage::Copy);
    this->addAction(copy);

    connect(::Metrics::Get(), &::Metrics::updated, this, &PerformancePage::onSample);
    connect(Win7::AppTheme::Instance(), &Win7::AppTheme::changed, this, [this]()
    {
        this->m_list->update();
        this->m_detail->update();
    });
    this->rebuildParts();
}

void PerformancePage::Copy() const
{
    if (this->m_current < 0 || this->m_current >= this->m_parts.size())
        return;
    // As Windows copies it: the title, the model, the facts, then the
    // figures, one per line, the values after a tab
    const Part &part = this->m_parts.at(this->m_current);
    QString text = part.Title + QLatin1String("\n\n");
    if (!part.Spec.isEmpty())
        text += QLatin1Char('\t') + part.Spec + QLatin1String("\n\n");
    for (const Stat &fact : part.Facts)
        text += QLatin1Char('\t') + fact.Label + QLatin1Char('\t') + fact.Value + QLatin1Char('\n');
    if (!part.Facts.isEmpty())
        text += QLatin1Char('\n');
    for (const QVector<Stat> &row : part.Stats)
    {
        for (const Stat &stat : row)
            text += QLatin1Char('\t') + stat.Label + QLatin1Char('\t') + stat.Value + QLatin1Char('\n');
    }
    QGuiApplication::clipboard()->setText(text);
}

void PerformancePage::SetActive(bool active)
{
    if (this->m_active == active)
        return;
    this->m_active = active;
    // Processes and threads need a walk of /proc: only for the CPU page
    ::Metrics::Get()->SetProcessStatsEnabled(active && !this->m_parts.isEmpty()
                                             && this->m_parts.at(this->m_current).Type == KindCpu);
    if (active)
        this->RefreshNow();
}

void PerformancePage::RefreshNow()
{
    this->rebuildParts();
    this->updateList();
    this->updateDetail();
}

void PerformancePage::SetCurrentPart(int index)
{
    if (index < 0 || index >= this->m_parts.size() || index == this->m_current)
        return;
    this->m_current = index;
    ::Metrics::Get()->SetProcessStatsEnabled(this->m_active && this->m_parts.at(index).Type == KindCpu);
    auto *list = static_cast<PartList *>(this->m_list);
    this->m_scroll->ensureVisible(0, list->ItemRect(index).center().y(), 0, list->ItemRect(index).height() / 2);
    this->updateDetail();
    this->m_list->update();
}

void PerformancePage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    this->layoutChildren();
}

void PerformancePage::layoutChildren()
{
    const int list = qMin(this->width(), Px(this, Geo::ListWidth));
    this->m_scroll->setGeometry(0, 0, list, this->height());
    this->m_detail->setGeometry(list, 0, qMax(0, this->width() - list), this->height());
}

void PerformancePage::onSample()
{
    ++this->m_tick;
    if (!this->m_active || !this->isVisible())
        return;
    this->rebuildParts();
    this->updateList();
    this->updateDetail();
}

void PerformancePage::rebuildParts()
{
    Storage *storage = ::Metrics::GetStorage();
    Network *network = ::Metrics::GetNetwork();
    GPU *gpu = ::Metrics::GetGPU();
    // Only when a disk, an adapter or a GPU comes or goes
    const int disks = storage->DiskCount();
    const int networks = network->NetworkCount();
    const int gpus = gpu->GpuCount();
    if (!this->m_parts.isEmpty() && disks == this->m_disks && networks == this->m_networks && gpus == this->m_gpus)
        return;
    this->m_disks = disks;
    this->m_networks = networks;
    this->m_gpus = gpus;

    // The same part stays selected
    Kind kind = KindCpu;
    int index = 0;
    if (!this->m_parts.isEmpty())
    {
        kind = this->m_parts.at(this->m_current).Type;
        index = this->m_parts.at(this->m_current).Index;
    }

    QVector<Part> parts;
    Part cpu;
    cpu.Type = KindCpu;
    cpu.Title = tr("CPU");
    parts.append(cpu);
    Part memory;
    memory.Type = KindMemory;
    memory.Title = tr("Memory");
    memory.Composition = true;
    parts.append(memory);
    for (int i = 0; i < disks; ++i)
    {
        Part disk;
        disk.Type = KindDisk;
        disk.Index = i;
        disk.Title = tr("Disk %1 (%2)").arg(i).arg(storage->FromIndex(i).Name);
        parts.append(disk);
    }
    for (int i = 0; i < networks; ++i)
    {
        const Network::NetworkInfo &adapter = network->FromIndex(i);
        if (!listedNetwork(adapter))
            continue;
        Part net;
        net.Type = KindNetwork;
        net.Index = i;
        net.Title = adapter.Type.startsWith(QLatin1String("Wi"), Qt::CaseInsensitive) ? tr("Wi-Fi") : tr("Ethernet");
        parts.append(net);
    }
    for (int i = 0; i < gpus; ++i)
    {
        Part card;
        card.Type = KindGpu;
        card.Index = i;
        card.Title = tr("GPU %1").arg(i);
        parts.append(card);
    }

    this->m_parts = parts;
    this->m_current = 0;
    for (int i = 0; i < parts.size(); ++i)
    {
        if (parts.at(i).Type == kind && parts.at(i).Index == index)
            this->m_current = i;
    }
    this->updateList();
    this->m_list->setMinimumHeight(static_cast<PartList *>(this->m_list)->ContentHeight());
    this->m_list->update();
}

void PerformancePage::updateList()
{
    const int samples = qMax(2, CFG->PerfGraphWindowSec);
    for (Part &part : this->m_parts)
    {
        part.Lines.clear();
        part.Mini[0] = nullptr;
        part.Mini[1] = nullptr;
        part.MiniMax = 100.0;
        switch (part.Type)
        {
            case KindCpu:
            {
                CPU *cpu = ::Metrics::GetCPU();
                QString line = percent(cpu->CpuPercent());
                if (cpu->CpuCurrentMhz() > 0.0)
                    line += QStringLiteral(" %1 GHz").arg(number(cpu->CpuCurrentMhz() / 1000.0, 2));
                part.Lines << line;
                part.Mini[0] = &cpu->CpuHistory();
                break;
            }
            case KindMemory:
            {
                Memory *memory = ::Metrics::GetMemory();
                const double total = double(memory->MemTotalKb()) * 1024.0;
                const double used = double(qMax<qint64>(0, memory->MemTotalKb() - memory->MemAvailKb())) * 1024.0;
                const double gb = 1024.0 * 1024.0 * 1024.0;
                part.Lines << QStringLiteral("%1/%2 GB (%3)").arg(number(used / gb, 1), number(total / gb, 1),
                                                                  percent(total > 0.0 ? used * 100.0 / total : 0.0));
                part.Mini[0] = &memory->MemHistory();
                break;
            }
            case KindDisk:
            {
                const Storage::DiskInfo &disk = ::Metrics::GetStorage()->FromIndex(part.Index);
                part.Lines << (disk.Type.isEmpty() ? tr("Unknown") : disk.Type) << percent(disk.ActivePct);
                part.Mini[0] = &disk.ActiveHistory;
                break;
            }
            case KindNetwork:
            {
                const Network::NetworkInfo &adapter = ::Metrics::GetNetwork()->FromIndex(part.Index);
                const BitUnit unit = bitUnitFor(qMax(adapter.TxBps, adapter.RxBps));
                part.Lines << adapter.Name
                           << tr("S: %1 R: %2 %3").arg(bitsValue(adapter.TxBps, unit), bitsValue(adapter.RxBps, unit), unit.Name);
                part.Mini[0] = &adapter.RxHistory;
                part.Mini[1] = &adapter.TxHistory;
                QString unused;
                part.MiniMax = bitsCeiling(peak(part.Mini, samples), &unused);
                break;
            }
            case KindGpu:
            {
                const GPU::GPUInfo &card = ::Metrics::GetGPU()->FromIndex(part.Index);
                QString line = percent(card.UtilPct);
                if (card.TemperatureC >= 0)
                    line += QStringLiteral(" (%1 °C)").arg(card.TemperatureC);
                part.Lines << (card.Name.isEmpty() ? tr("GPU") : card.Name) << line;
                part.Mini[0] = &card.UtilHistory;
                break;
            }
        }
    }
    this->m_list->update();
}

void PerformancePage::updateDetail()
{
    if (this->m_parts.isEmpty())
        return;
    Part &part = this->m_parts[this->m_current];
    const int samples = qMax(2, CFG->PerfGraphWindowSec);
    part.Graphs.clear();
    part.Stats.clear();
    part.Facts.clear();
    const auto graph = [](const QString &caption, const QString &maxText, const HistoryBuffer *first,
                          const HistoryBuffer *second, double max, int weight)
    {
        Graph g;
        g.Caption = caption;
        g.MaxText = maxText;
        g.Series[0] = first;
        g.Series[1] = second;
        g.Max = max;
        g.Weight = weight;
        return g;
    };

    switch (part.Type)
    {
        case KindCpu:
        {
            CPU *cpu = ::Metrics::GetCPU();
            Kernel *kernel = ::Metrics::GetKernel();
            part.Spec = cpu->CpuModelName();
            part.Graphs << graph(tr("% Utilization"), QStringLiteral("100%"), &cpu->CpuHistory(), nullptr, 100.0, 1);
            const QString speed = cpu->CpuCurrentMhz() > 0.0 ? tr("%1 GHz").arg(number(cpu->CpuCurrentMhz() / 1000.0, 2))
                                                             : QStringLiteral("—");
            const QByteArray handles = readFirstLine(QStringLiteral("/proc/sys/fs/file-nr")).simplified().split(' ').value(0);
            const qint64 uptime = qint64(readFirstLine(QStringLiteral("/proc/uptime")).split(' ').value(0).toDouble());
            part.Stats << QVector<Stat> { { tr("Utilization"), percent(cpu->CpuPercent()) }, { tr("Speed"), speed } }
                       << QVector<Stat> { { tr("Processes"), QString::number(kernel->ProcessCount()) },
                                          { tr("Threads"), QString::number(kernel->ThreadCount()) },
                                          { tr("Handles"), QString::fromLatin1(handles) } }
                       << QVector<Stat> { { tr("Up time"), uptimeText(uptime) } };
            const CpuFacts &facts = cpuFacts();
            if (cpu->CpuBaseMhz() > 0.0)
                part.Facts << Stat { tr("Base speed:"), tr("%1 GHz").arg(number(cpu->CpuBaseMhz() / 1000.0, 2)) };
            if (facts.Sockets > 0)
                part.Facts << Stat { tr("Sockets:"), QString::number(facts.Sockets) };
            if (facts.Cores > 0)
                part.Facts << Stat { tr("Cores:"), QString::number(facts.Cores) };
            part.Facts << Stat { tr("Logical processors:"), QString::number(cpu->CpuLogicalCount()) };
            if (cpu->CpuIsVirtualMachine())
            {
                part.Facts << Stat { tr("Virtual machine:"), tr("Yes") };
            } else if (facts.Virt != CpuFacts::VirtUnknown)
            {
                const QString virt = facts.Virt == CpuFacts::VirtEnabled ? tr("Enabled")
                                     : facts.Virt == CpuFacts::VirtDisabled ? tr("Disabled") : tr("Not capable");
                part.Facts << Stat { tr("Virtualization:"), virt };
            }
            if (facts.L1 > 0)
                part.Facts << Stat { tr("L1 cache:"), cacheText(facts.L1) };
            if (facts.L2 > 0)
                part.Facts << Stat { tr("L2 cache:"), cacheText(facts.L2) };
            if (facts.L3 > 0)
                part.Facts << Stat { tr("L3 cache:"), cacheText(facts.L3) };
            break;
        }
        case KindMemory:
        {
            Memory *memory = ::Metrics::GetMemory();
            const QHash<QByteArray, qint64> mi = readMeminfo();
            const double kb = 1024.0;
            const double total = double(mi.value("MemTotal")) * kb;
            const double available = double(mi.value("MemAvailable")) * kb;
            const double free = double(mi.value("MemFree")) * kb;
            const double modified = double(mi.value("Dirty") + mi.value("Writeback")) * kb;
            const double standby = qMax(0.0, available - free);
            const double inUse = qMax(0.0, total - free - standby - modified);
            part.Shares[0] = inUse;
            part.Shares[1] = qMin(modified, qMax(0.0, total - free - standby));
            part.Shares[2] = standby;
            part.Shares[3] = free;
            part.Spec = sizeText(total);
            part.Graphs << graph(tr("Memory usage"), sizeText(total), &memory->MemHistory(), nullptr, 100.0, 1);

            const double gb = kb * kb * kb;
            const double compressed = double(memory->HasCompressedMemory() ? memory->CompressedRamUsedKb() : 0) * kb;
            // Nothing compressed reads "0 MB", as in Windows
            const QString compressedText = compressed < kb * kb ? QStringLiteral("0 MB") : sizeText(compressed);
            const double cached = double(qMax<qint64>(0, mi.value("Cached") + mi.value("Buffers") + mi.value("SReclaimable")
                                                          - mi.value("Shmem"))) * kb;
            // Windows' commit limit is RAM plus page files: here RAM plus swap
            const double committed = double(mi.value("Committed_AS")) * kb;
            const double limit = double(mi.value("MemTotal") + mi.value("SwapTotal")) * kb;
            part.Stats << QVector<Stat> { { tr("In use (Compressed)"),
                                            QStringLiteral("%1 (%2)").arg(sizeText(qMax(0.0, total - available)), compressedText) },
                                          { tr("Available"), sizeText(available) } }
                       << QVector<Stat> { { tr("Committed"), QStringLiteral("%1/%2 GB").arg(number(committed / gb, 1), number(limit / gb, 1)) },
                                          { tr("Cached"), sizeText(cached) } }
                       // Reclaimable kernel caches can be given back like paged pool; the rest stays resident
                       << QVector<Stat> { { tr("Paged pool"), sizeText(double(mi.value("SReclaimable")) * kb) },
                                          { tr("Non-paged pool"), sizeText(double(mi.value("SUnreclaim") + mi.value("KernelStack")
                                                                                  + mi.value("PageTables")) * kb) } };
            if (memory->MemSpeedMtps() > 0)
                part.Facts << Stat { tr("Speed:"), tr("%1 MT/s").arg(memory->MemSpeedMtps()) };
            if (memory->MemDimmSlotsTotal() > 0)
                part.Facts << Stat { tr("Slots used:"), tr("%1 of %2").arg(memory->MemDimmSlotsUsed()).arg(memory->MemDimmSlotsTotal()) };
            break;
        }
        case KindDisk:
        {
            const Storage::DiskInfo &disk = ::Metrics::GetStorage()->FromIndex(part.Index);
            part.Spec = disk.Model;
            const HistoryBuffer *transfer[2] = { &disk.ReadHistory, &disk.WriteHistory };
            QString maxText;
            const double max = rateCeiling(peak(transfer, samples), &maxText);
            part.Graphs << graph(tr("Active time"), QStringLiteral("100%"), &disk.ActiveHistory, nullptr, 100.0, 2)
                        << graph(tr("Disk transfer rate"), maxText, &disk.ReadHistory, &disk.WriteHistory, max, 1);
            part.Stats << QVector<Stat> { { tr("Active time"), percent(disk.ActivePct) },
                                          { tr("Average response time"), tr("%1 ms").arg(number(disk.AvgResponseMs, 1)) } }
                       << QVector<Stat> { { tr("Read speed"), rateText(disk.ReadBps) }, { tr("Write speed"), rateText(disk.WriteBps) } };
            if (disk.CapacityBytes > 0)
                part.Facts << Stat { tr("Capacity:"), sizeText(double(disk.CapacityBytes)) };
            if (disk.FormattedBytes > 0)
                part.Facts << Stat { tr("Formatted:"), sizeText(double(disk.FormattedBytes)) };
            part.Facts << Stat { tr("System disk:"), disk.IsSystemDisk ? tr("Yes") : tr("No") }
                       << Stat { tr("Page file:"), disk.HasSwapDevice ? tr("Yes") : tr("No") };
            if (!disk.Type.isEmpty())
                part.Facts << Stat { tr("Type:"), disk.Type };
            break;
        }
        case KindNetwork:
        {
            const Network::NetworkInfo &adapter = ::Metrics::GetNetwork()->FromIndex(part.Index);
            part.Spec = adapter.Name;
            const HistoryBuffer *traffic[2] = { &adapter.RxHistory, &adapter.TxHistory };
            QString maxText;
            const double max = bitsCeiling(peak(traffic, samples), &maxText);
            part.Graphs << graph(tr("Throughput"), maxText, &adapter.RxHistory, &adapter.TxHistory, max, 1);
            part.Stats << QVector<Stat> { { tr("Send"), bitsText(adapter.TxBps) }, { tr("Receive"), bitsText(adapter.RxBps) } };
            part.Facts << Stat { tr("Adapter name:"), adapter.Name };
            if (!adapter.Type.isEmpty())
                part.Facts << Stat { tr("Connection type:"), adapter.Type };
            if (!adapter.IPv4.isEmpty())
                part.Facts << Stat { tr("IPv4 address:"), adapter.IPv4 };
            if (!adapter.IPv6.isEmpty())
                part.Facts << Stat { tr("IPv6 address:"), adapter.IPv6.first() };
            if (adapter.LinkSpeedMbps > 0)
                part.Facts << Stat { tr("Link speed:"), tr("%1 Mbps").arg(adapter.LinkSpeedMbps) };
            break;
        }
        case KindGpu:
        {
            const GPU::GPUInfo &card = ::Metrics::GetGPU()->FromIndex(part.Index);
            const double mib = 1024.0 * 1024.0;
            const double gb = mib * 1024.0;
            part.Spec = card.Name;
            part.Graphs << graph(tr("Utilization"), QStringLiteral("100%"), &card.UtilHistory, nullptr, 100.0, 3);
            if (card.MemTotalMiB > 0)
            {
                part.Graphs << graph(tr("Dedicated GPU memory usage"), sizeText(double(card.MemTotalMiB) * mib),
                                     &card.MemUsageHistory, nullptr, 100.0, 1);
            }
            if (card.SharedMemTotalMiB > 0)
            {
                part.Graphs << graph(tr("Shared GPU memory usage"), sizeText(double(card.SharedMemTotalMiB) * mib),
                                     &card.SharedMemHistory, nullptr, 100.0, 1);
            }
            const auto usage = [gb, mib](qint64 used, qint64 total)
            {
                return QStringLiteral("%1/%2 GB").arg(number(double(used) * mib / gb, 1), number(double(total) * mib / gb, 1));
            };
            QVector<Stat> first { { tr("Utilization"), percent(card.UtilPct) } };
            if (card.MemTotalMiB > 0)
                first << Stat { tr("Dedicated GPU memory"), usage(card.MemUsedMiB, card.MemTotalMiB) };
            part.Stats << first;
            QVector<Stat> second;
            if (card.SharedMemTotalMiB > 0)
                second << Stat { tr("Shared GPU memory"), usage(card.SharedMemUsedMiB, card.SharedMemTotalMiB) };
            if (card.MemTotalMiB > 0 || card.SharedMemTotalMiB > 0)
            {
                second << Stat { tr("GPU Memory"), usage(card.MemUsedMiB + card.SharedMemUsedMiB,
                                                         card.MemTotalMiB + card.SharedMemTotalMiB) };
            }
            if (!second.isEmpty())
                part.Stats << second;
            if (card.TemperatureC >= 0)
                part.Stats << QVector<Stat> { { tr("GPU temperature"), QStringLiteral("%1 °C").arg(card.TemperatureC) } };
            if (!card.DriverVersion.isEmpty())
                part.Facts << Stat { tr("Driver version:"), card.DriverVersion };
            if (card.CoreClockMHz > 0)
                part.Facts << Stat { tr("Clock:"), tr("%1 MHz").arg(card.CoreClockMHz) };
            break;
        }
    }
    this->m_detail->update();
}
