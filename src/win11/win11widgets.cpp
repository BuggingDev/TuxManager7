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

#include "win11widgets.h"

#include <QApplication>
#include <QFontDatabase>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStackedWidget>
#include <QStyleOption>
#include <QStyleOptionFrame>
#include <QStyleOptionHeader>
#include <QStyleOptionToolButton>
#include <QStyleOptionViewItem>
#include <QStylePainter>
#include <QTableView>
#include <QToolTip>
#include <QTreeView>
#include <QtMath>

#include <array>
#include <cmath>

using namespace Win11;

namespace
{
    QColor mix(const QColor &a, const QColor &b, double t)
    {
        return QColor(qRound(a.red() + (b.red() - a.red()) * t),
                      qRound(a.green() + (b.green() - a.green()) * t),
                      qRound(a.blue() + (b.blue() - a.blue()) * t));
    }

    const QString kSegoeVariable = QStringLiteral("Segoe UI Variable");

    QString uiFamily()
    {
        // Looked up once: the font database is not free to ask. Windows 11's
        // own type when the user has copied it from their Windows
        static const QString family = []()
        {
            for (const QString &name : { kSegoeVariable, QStringLiteral("Noto Sans") })
            {
                if (QFontDatabase::hasFamily(name))
                    return name;
            }
            return QApplication::font().family();
        }();
        return family;
    }

    // DirectWrite lays more ink than FreeType on the pixels a glyph's edge
    // crosses: the coverage Qt draws, in steps of 0.05, against the coverage
    // of the same glyphs on Windows 11 (docs/windows7.md)
    constexpr double kCoverage[] = { 0.000, 0.069, 0.165, 0.334, 0.399, 0.498, 0.598, 0.639, 0.683, 0.704, 0.750,
                                     0.806, 0.812, 0.830, 0.847, 0.898, 0.910, 0.932, 0.937, 0.994, 1.000 };

    const std::array<uchar, 256> &coverageTable()
    {
        static const std::array<uchar, 256> table = []()
        {
            std::array<uchar, 256> t {};
            for (int i = 0; i < 256; ++i)
            {
                const double x = i / 255.0 * 20.0;
                const int k = qMin(19, int(x));
                t[i] = uchar(qRound((kCoverage[k] + (kCoverage[k + 1] - kCoverage[k]) * (x - k)) * 255.0));
            }
            return t;
        }();
        return table;
    }

    void paintItemPanel(QPainter &p, const QWidget *widget, const QRect &rect, QStyle::State state)
    {
        Win11::PaintItemPanel(p, widget, rect, state);
    }

    //! The lists' headers: the plain lists (Details, Services), those with
    //! totals (Processes, Users, App history) and the short one (Startup apps).
    enum class HeaderKind { Plain, Totals, Short };

    //! Windows 11's 9 px sort chevron on the dark theme, where its glyphs are
    //! installed [TM11C]: the plain lists' at the top centre, the small one of
    //! the others centred left of a 12 px margin, or 11 px into a column of
    //! numbers, 2 px lower when descending. False: not drawn.
    bool paintSortChevron(QPainter *p, const QHeaderView *header, const QRect &rect, bool ascending, HeaderKind kind, bool numeric)
    {
        using namespace Win11;
        if (!Win7::AppTheme::IsDark() || !HasGlyphs())
            return false;
        const int size = Px(header, 9);
        QPointF origin;
        char16_t glyph;
        if (kind == HeaderKind::Plain)
        {
            origin = QPointF(rect.left() + (rect.width() - size) / 2 + Px(header, 1), rect.top() - Px(header, 2));
            glyph = ascending ? Glyph::SortUp : Glyph::SortDown;
        } else
        {
            const int left = numeric ? rect.left() + Px(header, 11) : rect.left() + (rect.width() - Px(header, 20)) / 2;
            const int top = (kind == HeaderKind::Short ? -2 : 4) + (ascending ? 0 : 2);
            origin = QPointF(left, rect.top() + Px(header, top));
            glyph = ascending ? Glyph::SortUpSmall : Glyph::SortDownSmall;
        }
        PaintGlyph(*p, header, origin, glyph, 9, header->palette().color(QPalette::ButtonText));
        return true;
    }
}

void Win11::PaintItemPanel(QPainter &p, const QWidget *widget, const QRect &rect, QStyle::State state)
{
    if (Win7::AppTheme::IsDark())
    {
        // Windows 11's flat fills with a 4 px corner, no border [TM11C]
        const bool selected = state & QStyle::State_Selected;
        const bool hover = state & QStyle::State_MouseOver;
        if (!selected && !hover)
            return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(selected && hover ? Colors::SubtleFillDeep() : Colors::SubtleFill());
        const double radius = Px(widget, Metrics::NavRadius);
        p.drawRoundedRect(QRectF(rect), radius, radius);
        p.restore();
        return;
    }
    QStyleOptionViewItem opt;
    opt.initFrom(widget);
    opt.rect = rect;
    opt.state = state | QStyle::State_Enabled | QStyle::State_Active;
    opt.viewItemPosition = QStyleOptionViewItem::OnlyOne;
    opt.showDecorationSelected = true;
    widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, &p, widget);
}

// ── Sizes and type ────────────────────────────────────────────────────────────

int Win11::Px(const QWidget *widget, double pixels)
{
    // The screen's dots per inch, not the font's: the layout keeps Windows
    // 11's proportions whatever the text size
    const double dpi = widget ? widget->logicalDpiY() : 96.0;
    return qRound(pixels * qBound(0.75, dpi / 96.0, 4.0));
}

QFont Win11::UiFont(const QWidget *widget, int pixels, QFont::Weight weight)
{
    QFont font(uiFamily());
    font.setPixelSize(Px(widget, pixels));
    font.setWeight(weight);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    if (font.family() == kSegoeVariable)
    {
        // Task Manager draws every size at the font's Text optical size, not
        // one that follows the size (docs/windows7.md); the weight as asked
        font.setVariableAxis(QFont::Tag("opsz"), 10.5f);
        font.setVariableAxis(QFont::Tag("wght"), float(qBound(300, int(weight), 700)));
    }
#endif
    return font;
}

bool Win11::HasGlyphs()
{
    // Looked up once, as the text font
    static const bool has = QFontDatabase::hasFamily(QStringLiteral("Segoe Fluent Icons"));
    return has;
}

void Win11::PaintGlyph(QPainter &p, const QWidget *widget, const QPointF &origin, char16_t glyph, double pixels, const QColor &color)
{
    QFont font(QStringLiteral("Segoe Fluent Icons"));
    font.setPixelSize(Px(widget, pixels));
    font.setStyleStrategy(QFont::NoFontMerging);
    // The glyph's coverage goes into a mask, is raised to Windows 11's and
    // then filled with the colour. The font's ascent is its em: the baseline
    // is a size below the top
    const int em = font.pixelSize();
    const QPoint corner(qFloor(origin.x()) - 2, qFloor(origin.y()) - 2);
    const qreal ratio = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    QImage mask(QSize(em + 4, em + 4) * ratio, QImage::Format_Alpha8);
    mask.setDevicePixelRatio(ratio);
    mask.fill(Qt::transparent);
    {
        QPainter m(&mask);
        m.setFont(font);
        m.setPen(Qt::black);
        m.drawText(origin - QPointF(corner) + QPointF(0, em), QString(QChar(glyph)));
    }
    const std::array<uchar, 256> &table = coverageTable();
    for (int y = 0; y < mask.height(); ++y)
    {
        uchar *line = mask.scanLine(y);
        for (int x = 0; x < mask.width(); ++x)
            line[x] = table[line[x]];
    }
    QImage ink(mask.size(), QImage::Format_ARGB32_Premultiplied);
    ink.setDevicePixelRatio(ratio);
    ink.fill(color);
    {
        QPainter i(&ink);
        i.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        i.drawImage(0, 0, mask);
    }
    p.drawImage(corner, ink);
}

// ── Painting ──────────────────────────────────────────────────────────────────

void Win11::DrawTextAt(QPainter &p, const QRect &rect, int baseline, Qt::Alignment align, const QString &text)
{
    const QFontMetrics fm(p.font());
    const QString shown = fm.elidedText(text, Qt::ElideRight, rect.width());
    const int width = fm.horizontalAdvance(shown);
    int x = rect.left();
    if (align & Qt::AlignRight)
        x = rect.right() + 1 - width;
    else if (align & Qt::AlignHCenter)
        x = rect.left() + (rect.width() - width) / 2;
    p.drawText(QPoint(x, baseline), shown);
}

QColor Win11::HeatColor(double fraction)
{
    // Windows shades cells from pale yellow through darker yellow to orange
    // and shows critical values in red [W8]; it does not publish the shades,
    // these are a choice (docs/windows7.md)
    const double f = qBound(0.0, fraction, 1.0);
    // Logarithmic, so that the few busy processes stand out from the many idle ones
    const double t = std::log10(1.0 + 99.0 * f) / 2.0;
    if (Win7::AppTheme::IsDark())
    {
        // Windows 11's dark theme shades cells from dark navy to blue,
        // measured [TM11]; the brighter blue and the red are a choice
        if (f >= 0.9)
            return QColor(0x8a, 0x2b, 0x2b);
        const QColor navy(0x11, 0x24, 0x3e);
        const QColor blue(0x08, 0x33, 0x6e);
        const QColor bright(0x1d, 0x5f, 0xb5);
        return t < 0.5 ? mix(navy, blue, t / 0.5) : mix(blue, bright, (t - 0.5) / 0.5);
    }
    if (f >= 0.9)
        return QColor(0xff, 0x8f, 0x7a);
    const QColor pale(0xff, 0xf4, 0xc4);
    const QColor yellow(0xff, 0xdc, 0x7a);
    const QColor orange(0xff, 0xa8, 0x50);
    return t < 0.5 ? mix(pale, yellow, t / 0.5) : mix(yellow, orange, (t - 0.5) / 0.5);
}

QFont Win11::GroupHeadingFont(const QFont &base)
{
    QFont font(base);
    if (base.pointSizeF() > 0)
        font.setPointSizeF(base.pointSizeF() * 11.0 / 9.0);
    else if (base.pixelSize() > 0)
        font.setPixelSize(qRound(base.pixelSize() * 11.0 / 9.0));
    return font;
}

void Win11::PaintExpander(QPainter &p, const QWidget *widget, double centre, double middle, bool expanded)
{
    if (!HasGlyphs())
    {
        PaintTriangle(p, centre - 3.0, middle + 0.5, expanded);
        return;
    }
    // A 12 px chevron, its box 7 px above the row's middle [TM11C]
    const QPointF origin(qRound(centre - Px(widget, 12) / 2.0), middle - Px(widget, 7));
    PaintGlyph(p, widget, origin, expanded ? Glyph::Expanded : Glyph::Collapsed, 12,
               widget->palette().color(QPalette::Text));
}

void Win11::PaintTriangle(QPainter &p, double left, double middle, bool expanded)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPolygonF triangle;
    if (expanded)
    {
        triangle << QPointF(left + 6, middle - 3) << QPointF(left + 6, middle + 3) << QPointF(left, middle + 3);
        p.setPen(Qt::NoPen);
        p.setBrush(Colors::GroupTriangle());
    } else
    {
        triangle << QPointF(left + 1.5, middle - 3.5) << QPointF(left + 5.5, middle + 0.5) << QPointF(left + 1.5, middle + 4.5);
        p.setPen(QPen(Colors::GroupTriangle(), 1.0));
        p.setBrush(Qt::NoBrush);
    }
    p.drawPolygon(triangle);
    p.restore();
}

void Win11::PaintGroupHeading(QPainter &p, const QRect &rect, const QFont &font, const QString &title, bool expanded)
{
    // Windows 7 Explorer [EXD]: a 6 x 6 triangle 14 px left of the title,
    // the title in #1e3287 and a #e2e2e2 rule from 7 px after it; a folded
    // group shows an outline triangle that points right
    p.save();
    const QFontMetrics fm(font);
    const int textTop = rect.top() + (rect.height() - fm.height()) / 2;
    const int middle = textTop + fm.height() / 2;
    const int triangleLeft = rect.left() + 6;
    const int titleLeft = triangleLeft + 14;
    PaintTriangle(p, triangleLeft, middle, expanded);
    p.setFont(font);
    p.setPen(Colors::GroupHeading());
    const QRect textRect(titleLeft, textTop, qMax(0, rect.right() - titleLeft), fm.height());
    const QString shown = fm.elidedText(title, Qt::ElideRight, textRect.width());
    p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, shown);
    const int ruleLeft = titleLeft + fm.horizontalAdvance(shown) + 7;
    const int ruleRight = rect.right() - 4;
    if (ruleLeft < ruleRight)
        p.fillRect(QRect(ruleLeft, middle + 1, ruleRight - ruleLeft, 1), Colors::GroupRule());
    p.restore();
}

// ── TreeWidget ────────────────────────────────────────────────────────────────

TreeWidget::TreeWidget(QWidget *parent) : QTreeWidget(parent)
{
    this->setTabKeyNavigation(false);
}

void TreeWidget::drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const
{
    // The row's own cell is the last indentation step left of the item
    if (!this->model() || !this->model()->hasChildren(index))
        return;
    const int indent = this->indentation();
    const QRect cell(rect.right() - indent + 1, rect.top(), indent, rect.height());
    PaintTriangle(*painter, cell.left() + (cell.width() - 6) / 2.0, cell.center().y() + 0.5, this->isExpanded(index));
}

// ── ListTree ──────────────────────────────────────────────────────────────────

ListTree::ListTree(QWidget *parent) : QTreeWidget(parent)
{
    // The first column draws the expander itself, where Windows 11 has it
    this->setIndentation(0);
    this->setRootIsDecorated(false);
    this->setUniformRowHeights(true);
    this->setAllColumnsShowFocus(true);
    this->setTabKeyNavigation(false);
    this->setFrameShape(QFrame::NoFrame);
    this->setIconSize(QSize(Px(this, 16), Px(this, 16)));
    this->setMouseTracking(true);
    this->setAnimated(false);
    this->setFont(UiFont(this, Metrics::TextSize));
    this->setItemDelegate(new ListDelegate(this));
}

QRect ListTree::ExpanderRect(const QModelIndex &index) const
{
    const QModelIndex first = index.siblingAtColumn(0);
    const QRect row = this->visualRect(first);
    const int level = qMax(0, first.data(LevelRole).toInt());
    const int centre = row.left() + Px(this, Metrics::ExpanderCentre + level * Metrics::RowIndent);
    const int half = Px(this, 8);
    return QRect(centre - half, row.top(), 2 * half + 1, row.height());
}

int ListTree::rowsBottom() const
{
    const int height = this->viewport()->height();
    if (this->indexAt(QPoint(1, height - 1)).isValid())
        return height - 1;
    // The list ends above the bottom: find its last row shown
    QModelIndex last;
    QModelIndex parent;
    for (;;)
    {
        int row = this->model()->rowCount(parent) - 1;
        while (row >= 0 && this->isRowHidden(row, parent))
            --row;
        if (row < 0)
            break;
        last = this->model()->index(row, 0, parent);
        if (!this->isExpanded(last) || this->model()->rowCount(last) == 0)
            break;
        parent = last;
    }
    return last.isValid() ? qMin(height - 1, this->visualRect(last).bottom()) : -1;
}

void ListTree::paintEvent(QPaintEvent *event)
{
    QTreeWidget::paintEvent(event);
    // Windows 11 runs the column dividers down the rows, over the cells, and
    // not into the room below the last one [TM11]
    QPainter p(this->viewport());
    const QRect area = event->rect();
    const int rows = this->rowsBottom();
    const int bottom = qMin(area.bottom(), rows);
    if (bottom >= area.top())
    {
        p.setPen(Colors::ColumnLine());
        const QHeaderView *header = this->header();
        for (int visual = 0; visual < header->count(); ++visual)
        {
            const int logical = header->logicalIndex(visual);
            if (logical < 0 || header->isSectionHidden(logical))
                continue;
            const int x = header->sectionViewportPosition(logical) + header->sectionSize(logical) - 1;
            if (x >= area.left() && x <= area.right())
                p.drawLine(x, area.top(), x, bottom);
        }
    }
    // An empty list says so, centred 20 px under the header [TM11]
    if (!this->m_emptyText.isEmpty() && rows < 0)
    {
        p.setFont(UiFont(this, Metrics::TextSize));
        p.setPen(Colors::GrayText());
        DrawTextAt(p, this->viewport()->rect(), Px(this, Metrics::EmptyBaseline), Qt::AlignHCenter, this->m_emptyText);
    }
}

void ListTree::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        const QModelIndex index = this->indexAt(event->position().toPoint());
        const QModelIndex first = index.siblingAtColumn(0);
        // Headings (a negative level) fold by a click anywhere; see their page
        if (first.isValid() && first.data(LevelRole).toInt() >= 0 && this->model()->hasChildren(first)
            && this->ExpanderRect(first).contains(event->position().toPoint()))
        {
            this->setExpanded(first, !this->isExpanded(first));
            event->accept();
            return;
        }
    }
    QTreeWidget::mousePressEvent(event);
}

// ── ListDelegate ──────────────────────────────────────────────────────────────

ListDelegate::ListDelegate(ListTree *tree) : QStyledItemDelegate(tree), m_tree(tree)
{
}

void ListDelegate::paintBackground(QPainter *painter, const QStyleOptionViewItem &option) const
{
    const QWidget *widget = option.widget ? option.widget : this->m_tree;
    widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, widget);
}

void ListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    this->initStyleOption(&opt, index);
    const bool selected = opt.state & QStyle::State_Selected;
    // The heat map behind the cell; the selection covers it
    const QVariant heat = index.data(HeatRole);
    if (heat.isValid() && !selected)
        painter->fillRect(opt.rect, HeatColor(heat.toDouble()));
    this->paintBackground(painter, opt);
    if (index.column() == 0)
    {
        this->paintName(painter, opt, index);
        return;
    }
    if (opt.text.isEmpty())
        return;
    const QRect text = opt.rect.adjusted(Px(this->m_tree, Metrics::CellPad), 0, -Px(this->m_tree, Metrics::CellPadRight), 0);
    const QPalette::ColorGroup group = (opt.state & QStyle::State_Enabled) ? QPalette::Normal : QPalette::Disabled;
    painter->setFont(opt.font);
    painter->setPen(opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text));
    DrawTextAt(*painter, text, this->baseline(opt.rect), opt.displayAlignment, opt.text);
}

int ListDelegate::baseline(const QRect &row) const
{
    return row.top() + Px(this->m_tree, Metrics::RowBaseline) + (row.height() - Px(this->m_tree, Metrics::Row)) / 2;
}

void ListDelegate::paintName(QPainter *painter, const QStyleOptionViewItem &opt, const QModelIndex &index) const
{
    const ListTree *tree = this->m_tree;
    const int level = qMax(0, index.data(LevelRole).toInt());
    const int shift = level * Metrics::RowIndent;
    const int iconLeft = opt.rect.left() + Px(tree, Metrics::RowIconLeft + shift);
    const int textLeft = opt.rect.left() + Px(tree, Metrics::RowTextLeft + shift);
    const int middle = opt.rect.top() + opt.rect.height() / 2;
    if (tree->model()->hasChildren(index))
    {
        const double centre = opt.rect.left() + Px(tree, Metrics::ExpanderCentre + shift) + 0.5;
        PaintExpander(*painter, tree, centre, middle, tree->isExpanded(index));
    }
    const QSize icon = tree->iconSize();
    if (!opt.icon.isNull())
    {
        const QIcon::Mode mode = (opt.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled;
        opt.icon.paint(painter, QRect(iconLeft, middle - icon.height() / 2, icon.width(), icon.height()), Qt::AlignCenter, mode);
    }
    const QRect text(textLeft, opt.rect.top(), opt.rect.right() - Px(tree, Metrics::CellPadRight) - textLeft + 1, opt.rect.height());
    if (text.width() <= 0 || opt.text.isEmpty())
        return;
    const bool selected = opt.state & QStyle::State_Selected;
    const QPalette::ColorGroup group = (opt.state & QStyle::State_Enabled) ? QPalette::Normal : QPalette::Disabled;
    painter->setFont(opt.font);
    painter->setPen(opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text));
    DrawTextAt(*painter, text, this->baseline(opt.rect), Qt::AlignLeft, opt.text);
}

QSize ListDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(Px(this->m_tree, Metrics::Row));
    return size;
}

// ── CommandButton ─────────────────────────────────────────────────────────────

CommandButton::CommandButton(const QIcon &icon, const QString &text, QWidget *parent) : QToolButton(parent)
{
    this->setIcon(icon);
    this->setText(text);
    this->setAutoRaise(true);
    this->setPopupMode(QToolButton::InstantPopup);
    this->setFocusPolicy(Qt::TabFocus);
    this->setFont(UiFont(this, Metrics::TextSize, QFont::Medium));
    if (text.isEmpty())
        this->setToolTip(tr("More"));
}

QSize CommandButton::sizeHint() const
{
    if (this->text().isEmpty())
        return QSize(Px(this, Metrics::MoreWidth), Px(this, Metrics::CommandHeight));
    const QFontMetrics fm(this->font());
    return QSize(2 * Px(this, Metrics::CommandPad) + Px(this, 16) + Px(this, Metrics::CommandGap) + fm.horizontalAdvance(this->text()),
                 Px(this, Metrics::CommandHeight));
}

QSize CommandButton::minimumSizeHint() const
{
    return this->sizeHint();
}

void CommandButton::paintEvent(QPaintEvent *)
{
    QStylePainter p(this);
    QStyleOptionToolButton opt;
    this->initStyleOption(&opt);
    // The theme's tool button glass while hovered, pressed or open; on the
    // dark theme Windows 11's fills
    const bool dark = Win7::AppTheme::IsDark();
    const bool lit = opt.state & (QStyle::State_MouseOver | QStyle::State_Sunken | QStyle::State_On);
    if (this->isEnabled() && lit && !dark)
        p.drawPrimitive(QStyle::PE_PanelButtonTool, opt);
    else if (this->isEnabled() && lit)
        PaintItemPanel(p, this, this->rect(), (opt.state & (QStyle::State_Sunken | QStyle::State_On))
                                                ? QStyle::State_Selected | QStyle::State_MouseOver : QStyle::State_MouseOver);

    const QColor color = this->isEnabled() ? Colors::CommandText()
                         : dark ? Colors::DisabledText() : this->palette().color(QPalette::Disabled, QPalette::ButtonText);
    const int middle = this->height() / 2;
    if (this->text().isEmpty())
    {
        // Three dots, 6.5 px apart
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        const double r = Px(this, 3) / 2.0;
        const double gap = Px(this, 13) / 2.0;
        const double centre = this->width() / 2.0;
        for (int i = -1; i <= 1; ++i)
            p.drawEllipse(QPointF(centre + i * gap, middle + 0.5), r, r);
        return;
    }
    const int pad = Px(this, Metrics::CommandPad);
    const int size = Px(this, 16);
    if (this->m_glyph && HasGlyphs())
        PaintGlyph(p, this, QPointF(pad, middle - size / 2), this->m_glyph, 16, color);
    else
        this->icon().paint(&p, QRect(pad, middle - size / 2, size, size), Qt::AlignCenter,
                           this->isEnabled() ? QIcon::Normal : QIcon::Disabled);
    const int left = pad + size + Px(this, Metrics::CommandGap);
    p.setPen(color);
    p.drawText(QRect(left, 0, this->width() - left, this->height()), Qt::AlignLeft | Qt::AlignVCenter, this->text());
}

// ── CommandSeparator ──────────────────────────────────────────────────────────

CommandSeparator::CommandSeparator(QWidget *parent, bool beforeMore) : QWidget(parent), m_beforeMore(beforeMore)
{
}

QSize CommandSeparator::sizeHint() const
{
    return QSize(Px(this, this->m_beforeMore ? Metrics::SeparatorBeforeMore : Metrics::SeparatorWidth),
                 Px(this, Metrics::CommandHeight));
}

void CommandSeparator::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const int height = Px(this, Metrics::SeparatorHeight);
    p.fillRect(QRect(Px(this, Metrics::SeparatorWidth) / 2, (this->height() - height) / 2, 1, height), Colors::Rule());
}

// ── SearchBox ─────────────────────────────────────────────────────────────────

SearchBox::SearchBox(QWidget *parent) : QLineEdit(parent)
{
    this->m_icon = QIcon::fromTheme(QStringLiteral("edit-find"));
    this->setFont(UiFont(this, Metrics::NavTextSize));
    this->setPlaceholderText(tr("Type a name, publisher, or PID to search"));
    this->setClearButtonEnabled(true);
    this->setAttribute(Qt::WA_Hover);
    connect(this, &QLineEdit::textChanged, this, &SearchBox::updateLook);
    connect(Win7::AppTheme::Instance(), &Win7::AppTheme::changed, this, &SearchBox::updateLook);
    this->updateLook();
}

void SearchBox::resizeEvent(QResizeEvent *event)
{
    QLineEdit::resizeEvent(event);
    this->placeText();
}

void SearchBox::placeText()
{
    QStyleOptionFrame opt;
    this->initStyleOption(&opt);
    const QRect contents = this->style()->subElementRect(QStyle::SE_LineEditContents, &opt, this);
    const QFontMetrics fm(this->font());
    // QLineEdit puts the text 2 px into its contents and centres the line;
    // a margin of twice the difference moves it onto Windows 11's baseline
    const int left = qMax(0, Px(this, Metrics::SearchTextLeft) - contents.left() - 2);
    const int natural = contents.y() + (contents.height() - fm.height() + 1) / 2 + fm.ascent();
    const int shift = natural - Px(this, Metrics::SearchBaseline);
    const QMargins margins(left, shift < 0 ? -2 * shift : 0, 0, shift > 0 ? 2 * shift : 0);
    if (this->textMargins() != margins)
        this->setTextMargins(margins);
}

void SearchBox::paintEvent(QPaintEvent *event)
{
    if (Win7::AppTheme::IsDark())
    {
        // Windows 11's box: a fill with 4 px corners inside a hairline whose
        // top row is lighter, white at 6 %, 7 % and 9 % over the face; 8 %
        // hovered; typed in, Windows' darker fill and its accent along the
        // bottom. The resting box is measured [TM11C]
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF outer(this->rect());
        const double radius = Px(this, 4);
        QPainterPath edge;
        edge.addRoundedRect(outer, radius, radius);
        QPainterPath inside;
        inside.addRoundedRect(outer.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
        QLinearGradient line(0, outer.top() + 0.5, 0, outer.top() + 1.5);
        line.setColorAt(0, QColor(255, 255, 255, 24));
        line.setColorAt(1, QColor(255, 255, 255, 18));
        p.fillPath(edge.subtracted(inside), line);
        const bool typing = this->hasFocus();
        p.fillPath(inside, typing ? QColor(30, 30, 30, 179) : QColor(255, 255, 255, this->underMouse() ? 21 : 15));
        if (typing)
        {
            p.setClipPath(edge);
            p.fillRect(QRectF(outer.left(), outer.bottom() - 1, outer.width(), 2), Colors::Accent());
        }
    }
    QLineEdit::paintEvent(event);
    QPainter p(this);
    if (HasGlyphs())
    {
        // Windows 11's 12 px magnifier, its box 15 px in and 10 px down [TM11C]
        PaintGlyph(p, this, QPointF(Px(this, 15), Px(this, 10)), Glyph::Search, 12,
                   this->palette().color(QPalette::PlaceholderText));
        return;
    }
    const int size = Px(this, 16);
    const int centre = Px(this, Metrics::SearchIconCentre);
    this->m_icon.paint(&p, QRect(centre - size / 2, (this->height() - size) / 2, size, size), Qt::AlignCenter,
                       this->isEnabled() ? QIcon::Normal : QIcon::Disabled);
}

void SearchBox::updateLook()
{
    // Windows 7's search prompt is in italics, the text typed is not;
    // Windows 11's, which the dark theme follows, is upright
    const bool dark = Win7::AppTheme::IsDark();
    const bool italic = this->text().isEmpty() && !dark;
    QFont font = this->font();
    if (font.italic() != italic)
    {
        font.setItalic(italic);
        this->setFont(font);
    }
    // The dark theme draws Windows 11's box itself (paintEvent), with its
    // text white and its prompt and magnifier white at 77 % [TM11C]. A style
    // sheet keeps the widget style's own box out: Kvantum draws it even
    // without a frame
    if (this->styleSheet().isEmpty() == dark)
    {
        QPalette palette;
        if (dark)
        {
            palette = this->palette();
            palette.setColor(QPalette::Text, Qt::white);
            palette.setColor(QPalette::PlaceholderText, QColor(255, 255, 255, 197));
        }
        this->setPalette(palette);
        this->setStyleSheet(dark ? QStringLiteral("QLineEdit { background: transparent; border: none; }") : QString());
        this->placeText();
    }
}

// ── NavigationPane ────────────────────────────────────────────────────────────

NavigationPane::NavigationPane(QWidget *parent) : QWidget(parent)
{
    this->setMouseTracking(true);
    // Reached with Tab; a click does not leave a focus frame behind
    this->setFocusPolicy(Qt::TabFocus);
    this->setFont(UiFont(this, Metrics::NavTextSize));
}

void NavigationPane::AddEntry(int id, const QIcon &icon, char16_t glyph, const QString &text, bool bottom)
{
    this->m_entries.append({ id, icon, glyph, text, bottom });
    this->update();
}

int NavigationPane::indexOf(int id) const
{
    for (int i = 0; i < this->m_entries.size(); ++i)
    {
        if (this->m_entries.at(i).Id == id)
            return i;
    }
    return -1;
}

void NavigationPane::SetCurrent(int id)
{
    if (this->m_current == id)
        return;
    this->m_current = id;
    this->update();
}

void NavigationPane::SetExpanded(bool expanded)
{
    if (this->m_expanded == expanded)
        return;
    this->m_expanded = expanded;
    this->updateGeometry();
    this->update();
}

QSize NavigationPane::sizeHint() const
{
    return QSize(Px(this, this->m_expanded ? Metrics::NavExpanded : Metrics::NavCompact), Px(this, 400));
}

QRect NavigationPane::menuRect() const
{
    return QRect(Px(this, Metrics::NavItemLeft), Px(this, Metrics::NavFirstTop), Px(this, Metrics::NavPitch), Px(this, Metrics::NavItemHeight));
}

QRect NavigationPane::entryRect(int index) const
{
    const Entry &entry = this->m_entries.at(index);
    const int width = this->m_expanded ? Px(this, Metrics::NavItemWidth) : Px(this, Metrics::NavPitch);
    int top = 0;
    if (!entry.Bottom)
    {
        int position = 1;   // after the menu button
        for (int i = 0; i < index; ++i)
            position += this->m_entries.at(i).Bottom ? 0 : 1;
        top = Px(this, Metrics::NavFirstTop + position * Metrics::NavPitch);
    } else
    {
        int after = 0;      // bottom entries below this one
        for (int i = index + 1; i < this->m_entries.size(); ++i)
            after += this->m_entries.at(i).Bottom ? 1 : 0;
        top = this->height() - Px(this, Metrics::NavBottomGap + Metrics::NavItemHeight + after * Metrics::NavPitch);
    }
    return QRect(Px(this, Metrics::NavItemLeft), top, width, Px(this, Metrics::NavItemHeight));
}

int NavigationPane::hitTest(const QPoint &pos) const
{
    if (this->menuRect().contains(pos))
        return -1;
    for (int i = 0; i < this->m_entries.size(); ++i)
    {
        if (this->entryRect(i).contains(pos))
            return i;
    }
    return -2;
}

void NavigationPane::paintItem(QPainter &p, const QRect &rect, bool current, bool hover, bool pressed)
{
    if (!current && !hover && !pressed)
        return;
    QStyle::State state = QStyle::State_None;
    if (current)
        state |= QStyle::State_Selected;
    if (hover || pressed)
        state |= QStyle::State_MouseOver;
    paintItemPanel(p, this, rect, state);
}

void NavigationPane::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(this->rect(), Colors::Face());

    // The menu button: Windows 11's three lines as its animated icon leaves
    // them, 14.7 px long and 0.87 px thick, from 12.7 px into the button and
    // 13.1, 17.7 and 22.1 px down [TM11C]
    const QRect menu = this->menuRect();
    this->paintItem(p, menu, false, this->m_hover == -1, this->m_pressed == -1);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(Colors::CommandText());
    const double scale = Px(this, 1000) / 1000.0;
    for (double top : { 13.063, 17.749, 22.063 })
        p.drawRect(QRectF(menu.left() + 12.676 * scale, menu.top() + top * scale, 14.719 * scale, 0.874 * scale));
    p.restore();

    const int iconSize = Px(this, 16);
    const bool glyphs = HasGlyphs();
    for (int i = 0; i < this->m_entries.size(); ++i)
    {
        const Entry &entry = this->m_entries.at(i);
        const QRect rect = this->entryRect(i);
        const bool current = entry.Id == this->m_current;
        this->paintItem(p, rect, current, this->m_hover == i, this->m_pressed == i);
        const int middle = rect.top() + rect.height() / 2;
        if (current)
        {
            // Windows 11's bar on the current page, in Windows 7's selection blue
            p.save();
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(Colors::Accent());
            const QRectF pill(rect.left(), middle - Px(this, Metrics::PillHeight) / 2.0, Px(this, Metrics::PillWidth), Px(this, Metrics::PillHeight));
            p.drawRoundedRect(pill, pill.width() / 2.0, pill.width() / 2.0);
            p.restore();
        }
        if (glyphs && entry.Glyph == Glyph::Settings)
        {
            // Windows 11 animates its gear: 15 px is nearest, a pixel left
            PaintGlyph(p, this, QPointF(Px(this, Metrics::NavIconLeft - 1), middle - iconSize / 2), entry.Glyph, 15, Colors::CommandText());
        } else if (glyphs && entry.Glyph)
        {
            PaintGlyph(p, this, QPointF(Px(this, Metrics::NavIconLeft), middle - iconSize / 2), entry.Glyph, 16, Colors::CommandText());
        } else
        {
            entry.Icon.paint(&p, QRect(Px(this, Metrics::NavIconLeft), middle - iconSize / 2, iconSize, iconSize));
        }
        if (!this->m_expanded)
            continue;
        const int textLeft = Px(this, Metrics::NavTextLeft);
        const QRect text(textLeft, rect.top(), rect.right() - Px(this, 8) - textLeft, rect.height());
        p.setPen(this->palette().color(QPalette::WindowText));
        DrawTextAt(p, text, rect.top() + Px(this, Metrics::NavTextBaseline), Qt::AlignLeft, entry.Text);
    }

    if (this->hasFocus())
    {
        const int index = this->indexOf(this->m_current);
        if (index >= 0)
        {
            QStyleOptionFocusRect focus;
            focus.initFrom(this);
            focus.rect = this->entryRect(index).adjusted(1, 1, -1, -1);
            this->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &p, this);
        }
    }
}

void NavigationPane::mouseMoveEvent(QMouseEvent *event)
{
    const int hover = this->hitTest(event->position().toPoint());
    if (hover != this->m_hover)
    {
        this->m_hover = hover;
        this->update();
    }
}

void NavigationPane::leaveEvent(QEvent *)
{
    if (this->m_hover != -2)
    {
        this->m_hover = -2;
        this->update();
    }
}

void NavigationPane::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    this->m_pressed = this->hitTest(event->position().toPoint());
    this->update();
}

void NavigationPane::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const int pressed = this->m_pressed;
    this->m_pressed = -2;
    this->update();
    if (pressed != this->hitTest(event->position().toPoint()))
        return;
    if (pressed == -1)
    {
        emit this->menuButtonClicked();
        return;
    }
    if (pressed < 0)
        return;
    const int id = this->m_entries.at(pressed).Id;
    if (id != this->m_current)
    {
        this->SetCurrent(id);
        emit this->pageChosen(id);
    }
}

void NavigationPane::keyPressEvent(QKeyEvent *event)
{
    const int count = this->m_entries.size();
    if (count == 0)
    {
        QWidget::keyPressEvent(event);
        return;
    }
    int index = this->indexOf(this->m_current);
    switch (event->key())
    {
        case Qt::Key_Up:   index = (index + count - 1) % count; break;
        case Qt::Key_Down: index = (index + 1) % count; break;
        case Qt::Key_Home: index = 0; break;
        case Qt::Key_End:  index = count - 1; break;
        default:
            QWidget::keyPressEvent(event);
            return;
    }
    if (index < 0 || index >= count)
        return;
    const int id = this->m_entries.at(index).Id;
    this->SetCurrent(id);
    emit this->pageChosen(id);
}

bool NavigationPane::event(QEvent *event)
{
    // Folded, the names come as tooltips
    if (event->type() == QEvent::ToolTip)
    {
        auto *help = static_cast<QHelpEvent *>(event);
        const int index = this->hitTest(help->pos());
        if (index == -1)
            QToolTip::showText(help->globalPos(), this->m_expanded ? tr("Collapse navigation") : tr("Expand navigation"), this);
        else if (index >= 0 && !this->m_expanded)
            QToolTip::showText(help->globalPos(), this->m_entries.at(index).Text, this);
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

// ── Plain lists ───────────────────────────────────────────────────────────────

PlainDelegate::PlainDelegate(QTableView *view, const QIcon &fallback, const QSet<int> &leftColumns)
    : QStyledItemDelegate(view), m_view(view), m_fallback(fallback), m_leftColumns(leftColumns)
{}

QSize PlainDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(Px(this->m_view, Metrics::PlainRow));
    return size;
}

void PlainDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem opt(option);
    this->initStyleOption(&opt, index);
    const QString text = opt.text;
    QIcon icon = opt.icon;
    opt.text.clear();
    opt.icon = QIcon();
    opt.features &= ~QStyleOptionViewItem::HasDecoration;
    const QWidget *widget = this->m_view;
    widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, widget);

    // The column line: two pixels, the outer one a shade
    const QRect r = option.rect;
    painter->fillRect(QRect(r.right() - 1, r.top(), 1, r.height()), Colors::ListLine());
    painter->fillRect(QRect(r.right(), r.top(), 1, r.height()), Colors::ListLineShade());

    // The first column shown has the icon
    const QHeaderView *header = this->m_view->horizontalHeader();
    int first = -1;
    for (int visual = 0; visual < header->count() && first < 0; ++visual)
    {
        const int logical = header->logicalIndex(visual);
        if (!header->isSectionHidden(logical))
            first = logical;
    }
    int left = r.left() + Px(widget, Metrics::CellPad);
    if (index.column() == first)
    {
        if (icon.isNull())
            icon = this->m_fallback;
        const int size = Px(widget, 16);
        icon.paint(painter, QRect(r.left() + Px(widget, Metrics::PlainIconLeft), r.top() + Px(widget, Metrics::PlainIconTop), size, size));
        left = r.left() + Px(widget, Metrics::PlainTextLeft);
    }
    if (text.isEmpty())
        return;
    const int right = r.right() + 1 - Px(widget, Metrics::CellPadRight);
    const bool selected = opt.state & QStyle::State_Selected;
    const QPalette::ColorGroup group = (opt.state & QStyle::State_Enabled) ? QPalette::Normal : QPalette::Disabled;
    Qt::Alignment alignment = opt.displayAlignment;
    if (this->m_leftColumns.contains(index.column()))
        alignment = (alignment & ~Qt::AlignHorizontal_Mask) | Qt::AlignLeft;
    painter->setFont(opt.font);
    painter->setPen(opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text));
    DrawTextAt(*painter, QRect(left, r.top(), qMax(0, right - left), r.height()), r.top() + Px(widget, Metrics::PlainBaseline),
               alignment, text);
}

void Win11::StylePlainTable(QTableView *view, const QIcon &fallback, int firstLabelPad, const QSet<int> &leftColumns)
{
    const QFont font = UiFont(view, Metrics::TextSize);
    view->setFont(font);
    QHeaderView *header = view->horizontalHeader();
    header->setFont(font);
    header->setFixedHeight(Px(view, Metrics::PlainHeader));
    if (auto *win7 = qobject_cast<Win7::HeaderView *>(header))
    {
        win7->SetFirstLabelPad(firstLabelPad);
        win7->SetSortPainter([win7](QPainter *p, const QRect &rect, int, bool ascending)
        {
            return paintSortChevron(p, win7, rect, ascending, HeaderKind::Plain, false);
        });
    }
    QHeaderView *rows = view->verticalHeader();
    rows->setMinimumSectionSize(Px(view, Metrics::PlainRow));
    rows->setDefaultSectionSize(Px(view, Metrics::PlainRow));
    view->setIconSize(QSize(Px(view, 16), Px(view, 16)));
    view->setShowGrid(false);
    view->setItemDelegate(new PlainDelegate(view, fallback, leftColumns));
}

// ── Card ──────────────────────────────────────────────────────────────────────

Card::Card(QWidget *parent) : QWidget(parent)
{
    this->m_title = new QLabel(this);
    this->m_title->setFont(UiFont(this, Metrics::TitleSize, QFont::Medium));
    // The widget style draws labels in its own colour, whatever the palette says
    const auto colourTitle = [this]
    {
        this->m_title->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(Colors::MainInstruction().name()));
    };
    colourTitle();
    connect(Win7::AppTheme::Instance(), &Win7::AppTheme::changed, this, colourTitle);
    this->m_title->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    this->m_commands = new QStackedWidget(this);
    this->m_pages = new QStackedWidget(this);
    connect(this->m_commands, &QStackedWidget::currentChanged, this, &Card::relayout);
}

void Card::resizeEvent(QResizeEvent *)
{
    this->relayout();
}

void Card::SetPlain(bool plain)
{
    if (this->m_plain == plain)
        return;
    this->m_plain = plain;
    this->m_title->setVisible(!plain);
    this->m_commands->setVisible(!plain);
    this->relayout();
    this->update();
}

void Card::relayout()
{
    const int w = this->width();
    const int h = this->height();
    if (this->m_plain)
    {
        this->m_pages->setGeometry(0, 0, w, h);
        return;
    }
    const int row = Px(this, Metrics::HeaderRow);
    QWidget *commands = this->m_commands->currentWidget();
    const int commandsWidth = commands ? qMin(commands->sizeHint().width(), w / 2 + w / 4) : 0;
    const int commandsHeight = Px(this, Metrics::CommandHeight);
    const int commandsLeft = w - Px(this, Metrics::CommandsRight) - commandsWidth;
    this->m_commands->setGeometry(commandsLeft, 1 + (row - commandsHeight) / 2, commandsWidth, commandsHeight);
    const int titleLeft = Px(this, Metrics::TitleLeft);
    this->m_title->setGeometry(titleLeft, 1, qMax(0, commandsLeft - titleLeft), row);
    const int top = Px(this, Metrics::ListTop);
    const int left = Px(this, Metrics::ListLeft);
    this->m_pages->setGeometry(left, top, qMax(0, w - left), qMax(0, h - top));
}

void Card::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (this->m_plain)
    {
        p.fillRect(this->rect(), Colors::Face());
        return;
    }
    const double w = this->width();
    const double h = this->height();
    const double r = Px(this, Metrics::CardRadius);
    // White inside the border; the face shows outside the rounded corner
    QPainterPath edge;
    edge.moveTo(0.5, h);
    edge.lineTo(0.5, r + 0.5);
    edge.arcTo(QRectF(0.5, 0.5, 2 * r, 2 * r), 180.0, -90.0);
    edge.lineTo(w, 0.5);
    QPainterPath fill(edge);
    fill.lineTo(w, h);
    fill.closeSubpath();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillPath(fill, Colors::Content());
    p.setPen(QPen(Colors::CardBorder(), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(edge);
    p.setRenderHint(QPainter::Antialiasing, false);
    // Below the title and commands: a rule, then a line of the face
    const int rule = 1 + Px(this, Metrics::HeaderRow);
    p.fillRect(QRect(1, rule, this->width() - 1, 1), Colors::Rule());
    p.fillRect(QRect(1, rule + 1, this->width() - 1, 1), Colors::Face());
}

// ── TotalsHeader ──────────────────────────────────────────────────────────────

TotalsHeader::TotalsHeader(QWidget *parent) : Win7::HeaderView(parent)
{
    this->setFont(UiFont(this, Metrics::TextSize));
    this->SetSortPainter([this](QPainter *p, const QRect &rect, int logicalIndex, bool ascending)
    {
        const HeaderKind kind = this->m_height <= Metrics::ShortHeader ? HeaderKind::Short : HeaderKind::Totals;
        return paintSortChevron(p, this, rect, ascending, kind, this->m_numeric.contains(logicalIndex));
    });
}

TotalsHeader *TotalsHeader::Install(QTreeView *view)
{
    auto *header = new TotalsHeader(view);
    header->copySettings(view->header());
    view->setHeader(header);   // deletes the old header and reapplies sorting
    return header;
}

void TotalsHeader::SetTotal(int section, const QString &text, double fraction)
{
    this->m_numeric.insert(section);
    if (this->m_totals.value(section) == text && qAbs(this->m_fractions.value(section, -1.0) - fraction) < 0.005)
        return;
    this->m_totals.insert(section, text);
    this->m_fractions.insert(section, fraction);
    this->viewport()->update();
}

void TotalsHeader::SetMetrics(int height, int nameBaseline)
{
    this->m_height = height;
    this->m_nameBaseline = nameBaseline;
    this->updateGeometry();
    this->viewport()->update();
}

void TotalsHeader::SetNumeric(int section)
{
    this->m_numeric.insert(section);
}

void TotalsHeader::paintEvent(QPaintEvent *event)
{
    Win7::HeaderView::paintEvent(event);
    // Windows 11 closes the header with a line across the whole list
    QPainter p(this->viewport());
    p.fillRect(QRect(0, this->viewport()->height() - 1, this->viewport()->width(), 1), Colors::HeaderLine());
}

QSize TotalsHeader::sizeHint() const
{
    QSize size = Win7::HeaderView::sizeHint();
    size.setHeight(Px(this, this->m_height));
    return size;
}

void TotalsHeader::paintLabel(QPainter *painter, const QRect &rect, int logicalIndex,
                              const QStyleOptionHeader &option, const QString &text) const
{
    const bool numeric = this->m_numeric.contains(logicalIndex);
    const double fraction = this->m_fractions.value(logicalIndex, -1.0);
    // A critical total turns the header red [W8]
    if (fraction >= 0.9)
        painter->fillRect(rect.adjusted(1, 1, -1, -2), HeatColor(fraction));

    const int pad = Px(this, this->visualIndex(logicalIndex) == 0 ? this->m_firstPad : Metrics::HeaderPad);
    const int left = rect.left() + pad;
    const int right = rect.right() + 1 - Px(this, Metrics::CellPadRight);
    if (right <= left)
        return;
    painter->save();
    painter->setPen(option.palette.color(QPalette::ButtonText));
    const QFontMetrics fm(this->font());
    const QString name = fm.elidedText(text, Qt::ElideRight, right - left);
    painter->setFont(this->font());
    painter->drawText(QPoint(numeric ? right - fm.horizontalAdvance(name) : left, rect.top() + Px(this, this->m_nameBaseline)), name);

    const QString total = this->m_totals.value(logicalIndex);
    if (!total.isEmpty())
    {
        const QFont big = UiFont(this, Metrics::TotalSize);
        const QFontMetrics bfm(big);
        painter->setFont(big);
        const QString shown = bfm.elidedText(total, Qt::ElideRight, right - left);
        painter->drawText(QPoint(numeric ? right - bfm.horizontalAdvance(shown) : left, rect.top() + Px(this, Metrics::HeaderTotalBaseline)), shown);
    }
    painter->restore();
}
