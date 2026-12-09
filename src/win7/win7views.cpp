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

#include "win7views.h"
#include "apptheme.h"
#include "win7widgets.h"

#include <QAbstractItemView>
#include <QContextMenuEvent>
#include <QEvent>
#include <QItemSelectionModel>
#include <QFontMetricsF>
#include <QLayout>
#include <QLinearGradient>
#include <QPainter>
#include <QPointer>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionHeaderV2>
#include <QStylePainter>
#include <QTableView>
#include <QTimer>
#include <QTreeView>

using namespace Win7;

namespace
{
    // Measured on Windows 7 Task Manager screenshots (docs/windows7.md)
    constexpr QRgb COLUMN_LINE = qRgb(235, 244, 254);
    constexpr QRgb SORTED_BORDER = qRgb(150, 217, 249);
    constexpr QRgb SORTED_TOP = qRgb(242, 249, 252);
    constexpr QRgb SORTED_BOTTOM_START = qRgb(225, 241, 249);
    constexpr QRgb SORTED_BOTTOM_END = qRgb(216, 236, 246);
    constexpr QRgb STATUS_LINE = qRgb(145, 145, 145);
    constexpr QRgb STATUS_BACKGROUND = qRgb(241, 237, 237);
    constexpr QRgb STATUS_SEPARATOR = qRgb(215, 215, 215);

    //! The sort arrow of a Windows 7 list header, ascending: 7 x 4 px with
    //! the point on top, copied pixel by pixel from a screenshot.
    struct ArrowPixel
    {
        int  Dx;
        int  Row;
        QRgb Color;
    };
    constexpr ArrowPixel SORT_ARROW[] = {
        {  0, 0, qRgb( 64,  98, 116) },
        { -1, 1, qRgb( 60,  94, 114) }, { 0, 1, qRgb( 86, 155, 192) }, { 1, 1, qRgb( 94, 136, 161) },
        { -2, 2, qRgb( 60,  89, 108) }, { -1, 2, qRgb( 97, 150, 182) }, { 0, 2, qRgb(134, 200, 235) },
        {  1, 2, qRgb(145, 203, 236) }, {  2, 2, qRgb(154, 182, 197) },
        { -3, 3, qRgb( 67,  95, 111) }, { -2, 3, qRgb(135, 177, 197) }, { -1, 3, qRgb(186, 226, 244) },
        {  0, 3, qRgb(181, 221, 242) }, {  1, 3, qRgb(196, 227, 244) }, {  2, 3, qRgb(202, 230, 245) },
        {  3, 3, qRgb(195, 228, 245) },
    };

    //! Kvantum's Windows 7 tab frame ([TabFrame] frame 4 px) puts the page
    //! 4 px inside the border line.
    constexpr int TAB_FRAME_INSET = 4;

    constexpr int SHIELD_SIZE = 16;

    void paintSortedBackground(QPainter *p, const QRect &r)
    {
        // 24 px high on Windows 7: a white line, 9 px of light blue, a
        // gradient down to the blue border line
        const int split = r.top() + qRound(r.height() * 10.0 / 24.0);
        p->fillRect(r, AppTheme::Adapt(QColor(SORTED_TOP)));
        QLinearGradient gradient(0, split, 0, r.bottom());
        gradient.setColorAt(0.0, AppTheme::Adapt(QColor(SORTED_BOTTOM_START)));
        gradient.setColorAt(1.0, AppTheme::Adapt(QColor(SORTED_BOTTOM_END)));
        p->fillRect(QRect(r.left(), split, r.width(), r.bottom() - split), gradient);
        p->fillRect(QRect(r.left(), r.top(), r.width(), 1), AppTheme::Adapt(QColor(Qt::white)));
        p->fillRect(QRect(r.left(), r.top(), 1, r.height()), AppTheme::Adapt(QColor(SORTED_BORDER)));
        p->fillRect(QRect(r.right(), r.top(), 1, r.height()), AppTheme::Adapt(QColor(SORTED_BORDER)));
        p->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), AppTheme::Adapt(QColor(SORTED_BORDER)));
    }

    void paintSortArrow(QPainter *p, const QRect &r, bool ascending)
    {
        const int cx = r.left() + (r.width() + 1) / 2;
        const int top = r.top() + 2;
        for (const ArrowPixel &px : SORT_ARROW)
        {
            const int row = ascending ? px.Row : 3 - px.Row;
            p->fillRect(QRect(cx + px.Dx, top + row, 1, 1), QColor(px.Color));
        }
    }

    QString withoutMnemonic(const QString &text)
    {
        QString out;
        out.reserve(text.size());
        for (int i = 0; i < text.size(); ++i)
        {
            if (text.at(i) == QLatin1Char('&'))
            {
                if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&'))
                {
                    out += QLatin1Char('&');
                    ++i;
                }
                continue;
            }
            out += text.at(i);
        }
        return out;
    }

    //! Paints the column lines under the items of a list.
    class ColumnLines : public QObject
    {
        public:
            ColumnLines(QAbstractItemView *view, QHeaderView *header) : QObject(view), m_view(view), m_header(header)
            {
                QWidget *viewport = view->viewport();
                viewport->installEventFilter(this);
                connect(header, &QHeaderView::sectionResized, viewport, [viewport]() { viewport->update(); });
                connect(header, &QHeaderView::sectionMoved, viewport, [viewport]() { viewport->update(); });
            }

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (event->type() != QEvent::Paint || !this->m_header || watched != this->m_view->viewport())
                    return false;
                QWidget *viewport = this->m_view->viewport();
                QPainter p(viewport);
                p.setPen(AppTheme::Adapt(QColor(COLUMN_LINE)));
                const int bottom = viewport->height() - 1;
                for (int visual = 0; visual < this->m_header->count(); ++visual)
                {
                    const int logical = this->m_header->logicalIndex(visual);
                    if (logical < 0 || this->m_header->isSectionHidden(logical))
                        continue;
                    const int x = this->m_header->sectionViewportPosition(logical) + this->m_header->sectionSize(logical) - 1;
                    if (x >= 0 && x < viewport->width())
                        p.drawLine(x, 0, x, bottom);
                }
                return false;
            }

        private:
            QAbstractItemView    *m_view;
            QPointer<QHeaderView> m_header;
    };

    //! Sizes the columns once, when the list is first shown.
    class ColumnFitter : public QObject
    {
        public:
            ColumnFitter(QAbstractItemView *view, QHeaderView *header, const QVector<ColumnWidth> &columns)
                : QObject(view), m_view(view), m_header(header), m_columns(columns)
            {
                view->installEventFilter(this);
                if (view->isVisible())
                    QTimer::singleShot(0, this, [this]() { this->fit(); });
            }

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (watched == this->m_view
                    && (event->type() == QEvent::Show || (event->type() == QEvent::Resize && this->m_view->isVisible())))
                    QTimer::singleShot(0, this, [this]() { this->fit(); });
                return false;
            }

        private:
            void fit()
            {
                if (this->m_done || !this->m_header || !this->m_view->isVisible())
                    return;
                // The viewport without scroll bars, less the width the
                // vertical scroll bar takes once rows fill the list
                const int scrollBar = this->m_view->verticalScrollBar()->sizeHint().width();
                const int available = this->m_view->maximumViewportSize().width() - scrollBar;
                if (available < 60)
                    return;
                this->m_done = true;

                QVector<ColumnWidth> sized;
                int total = 0;
                for (const ColumnWidth &c : this->m_columns)
                {
                    if (this->m_header->sectionResizeMode(c.Section) == QHeaderView::Stretch)
                        continue;
                    sized.append(c);
                    total += c.Win7Width;
                }
                if (sized.size() != this->m_columns.size())
                {
                    // A stretching column takes the rest: the others keep their Windows 7 size
                    for (const ColumnWidth &c : sized)
                        this->m_header->resizeSection(c.Section, Scaled(this->m_view, c.Win7Width));
                } else if (total > 0)
                {
                    // Windows 7 columns add up to the list width less a scroll bar
                    int used = 0;
                    for (int i = 0; i < sized.size(); ++i)
                    {
                        const bool last = i == sized.size() - 1;
                        const int width = last ? available - used : qRound(double(sized.at(i).Win7Width) * available / total);
                        this->m_header->resizeSection(sized.at(i).Section, qMax(this->m_header->minimumSectionSize(), width));
                        used += width;
                    }
                }
                this->m_view->removeEventFilter(this);
                this->deleteLater();
            }

            QAbstractItemView    *m_view;
            QPointer<QHeaderView> m_header;
            QVector<ColumnWidth>  m_columns;
            bool                  m_done { false };
    };

    // The Menu key and Shift+F10 open the menu at the selected row; with no
    // selection, at the top left corner of the list, off every row
    class KeyboardMenu : public QObject
    {
        public:
            explicit KeyboardMenu(QAbstractItemView *view) : QObject(view), m_view(view)
            {
                view->installEventFilter(this);
            }

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (watched != this->m_view || event->type() != QEvent::ContextMenu)
                    return false;
                if (static_cast<QContextMenuEvent *>(event)->reason() != QContextMenuEvent::Keyboard
                    || this->m_view->contextMenuPolicy() != Qt::CustomContextMenu)
                    return false;

                QModelIndex index = this->m_view->currentIndex();
                const QItemSelectionModel *selection = this->m_view->selectionModel();
                if (!selection)
                    return false;
                if (!index.isValid() || !selection->isSelected(index))
                {
                    const QModelIndexList selected = selection->selectedIndexes();
                    index = selected.isEmpty() ? QModelIndex() : selected.first();
                }
                // A cell of a hidden column (the process list keeps its
                // current index on PID) has no rectangle: use the row's
                // first visible column
                QHeaderView *header = nullptr;
                if (auto *tree = qobject_cast<QTreeView *>(this->m_view))
                    header = tree->header();
                else if (auto *table = qobject_cast<QTableView *>(this->m_view))
                    header = table->horizontalHeader();
                if (index.isValid() && header && header->isSectionHidden(index.column()))
                {
                    for (int visual = 0; visual < header->count(); ++visual)
                    {
                        const int logical = header->logicalIndex(visual);
                        if (!header->isSectionHidden(logical))
                        {
                            index = index.siblingAtColumn(logical);
                            break;
                        }
                    }
                }
                QPoint pos(-1, -1);
                if (index.isValid())
                {
                    this->m_view->scrollTo(index);
                    pos = this->m_view->visualRect(index).center();
                }
                emit this->m_view->customContextMenuRequested(pos);
                return true;
            }

        private:
            QAbstractItemView *m_view;
    };

    class PaneSeparator : public QWidget
    {
        public:
            explicit PaneSeparator(QWidget *parent) : QWidget(parent)
            {
                this->setFixedWidth(1);
            }

        protected:
            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                p.fillRect(this->rect(), AppTheme::Adapt(QColor(STATUS_SEPARATOR)));
            }
    };
}

// ── Sizes ─────────────────────────────────────────────────────────────────────

double Win7::Scale(const QWidget *widget)
{
    // Segoe UI: (2210 + 514) / 2048 em, 16 px at 9 pt and 96 dpi
    const double height = QFontMetricsF(widget ? widget->font() : QFont()).height();
    return qBound(0.75, height / 16.0, 3.0);
}

int Win7::Scaled(const QWidget *widget, int win7Pixels)
{
    return qRound(win7Pixels * Scale(widget));
}

void Win7::SetTabPageMargins(QLayout *layout, const QWidget *page, int left, int top, int right, int bottom)
{
    auto margin = [page](int px) { return qMax(0, Scaled(page, px) - TAB_FRAME_INSET); };
    layout->setContentsMargins(margin(left), margin(top), margin(right), margin(bottom));
}

void Win7::SetPageMargins(QLayout *layout, const QWidget *page)
{
    SetTabPageMargins(layout, page, 17, 16, 13, 15);
    layout->setSpacing(Scaled(page, 7));
}

void Win7::SetButtonRowSpacing(QLayout *layout, const QWidget *page)
{
    layout->setSpacing(Scaled(page, 8));
}

// ── Header ────────────────────────────────────────────────────────────────────

HeaderView::HeaderView(QWidget *parent) : QHeaderView(Qt::Horizontal, parent)
{
    this->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    this->setTextElideMode(Qt::ElideRight);
}

void HeaderView::SetSortPainter(const SortPainter &painter)
{
    this->m_sortPainter = painter;
    this->viewport()->update();
}

void HeaderView::copySettings(const QHeaderView *old)
{
    if (!old)
        return;
    this->setSectionsMovable(old->sectionsMovable());
    this->setSectionsClickable(old->sectionsClickable());
    this->setHighlightSections(old->highlightSections());
    this->setStretchLastSection(old->stretchLastSection());
}

HeaderView *HeaderView::Install(QTreeView *view)
{
    auto *header = new HeaderView(view);
    header->copySettings(view->header());
    view->setHeader(header);   // deletes the old header and reapplies sorting
    return header;
}

HeaderView *HeaderView::Install(QTableView *view)
{
    auto *header = new HeaderView(view);
    header->copySettings(view->horizontalHeader());
    view->setHorizontalHeader(header);   // deletes the old header and reapplies sorting
    return header;
}

void HeaderView::paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const
{
    if (!rect.isValid())
        return;
    QStyleOptionHeaderV2 opt;
    this->initStyleOption(&opt);
    this->initStyleOptionForIndex(&opt, logicalIndex);
    opt.rect = rect;
    const bool sorted = opt.sortIndicator != QStyleOptionHeader::None;
    const QString text = opt.text;
    opt.sortIndicator = QStyleOptionHeader::None;
    opt.text.clear();
    opt.icon = QIcon();

    QStyle *style = this->style();
    painter->save();
    painter->setClipRect(rect, Qt::IntersectClip);
    style->drawControl(QStyle::CE_HeaderSection, &opt, painter, this);
    // Hover and pressed keep the look of the theme
    const bool ascending = this->sortIndicatorOrder() == Qt::AscendingOrder;
    const bool own = sorted && this->m_sortPainter && this->m_sortPainter(painter, rect, logicalIndex, ascending);
    if (sorted && !own && !(opt.state & (QStyle::State_MouseOver | QStyle::State_Sunken)))
        paintSortedBackground(painter, rect);

    this->paintLabel(painter, rect, logicalIndex, opt, text);
    if (sorted && !own)
        paintSortArrow(painter, rect, ascending);
    painter->restore();
}

void HeaderView::paintLabel(QPainter *painter, const QRect &rect, int logicalIndex,
                            const QStyleOptionHeader &option, const QString &text) const
{
    // Windows 7 starts the label 6 px into the column and cuts it with "..."
    const int pad = this->visualIndex(logicalIndex) == 0 ? this->m_firstLabelPad : 6;
    const QRect textRect = rect.adjusted(Scaled(this, pad), 0, -Scaled(this, 4), 0);
    const QString shown = option.fontMetrics.elidedText(text, Qt::ElideRight, textRect.width());
    this->style()->drawItemText(painter, textRect, Qt::AlignLeft | Qt::AlignVCenter, option.palette, this->isEnabled(),
                                shown, QPalette::ButtonText);
}

// ── List helpers ──────────────────────────────────────────────────────────────

void Win7::ShowColumnLines(QAbstractItemView *view, QHeaderView *header)
{
    if (view && header)
        new ColumnLines(view, header);
}

QObject *Win7::FitColumnsWhenShown(QAbstractItemView *view, QHeaderView *header, const QVector<ColumnWidth> &columns)
{
    if (!view || !header || columns.isEmpty())
        return nullptr;
    return new ColumnFitter(view, header, columns);
}

void Win7::StopFittingColumns(QAbstractItemView *view)
{
    if (!view)
        return;
    const QObjectList children = view->children();
    for (QObject *child : children)
    {
        if (dynamic_cast<ColumnFitter *>(child))
            delete child;
    }
}

void Win7::OpenKeyboardMenusAtSelection(QAbstractItemView *view)
{
    if (view)
        new KeyboardMenu(view);
}

// ── Shield button ─────────────────────────────────────────────────────────────

ShieldButton::ShieldButton(const QString &text, QWidget *parent) : QPushButton(text, parent)
{}

QSize ShieldButton::sizeHint() const
{
    QSize size = QPushButton::sizeHint();
    size.rwidth() += SHIELD_SIZE + Scaled(this, 5);
    size.setHeight(qMax(size.height(), SHIELD_SIZE + 6));
    return size;
}

QSize ShieldButton::minimumSizeHint() const
{
    return this->sizeHint();
}

void ShieldButton::paintEvent(QPaintEvent *)
{
    static const QIcon shield = UacShieldIcon();

    QStylePainter p(this);
    QStyleOptionButton opt;
    this->initStyleOption(&opt);
    const QString text = opt.text;
    opt.text.clear();
    opt.icon = QIcon();
    p.drawControl(QStyle::CE_PushButton, opt);   // the button without its label

    // The shield and the label centred together, 5 px apart
    QStyle *style = this->style();
    QRect contents = style->subElementRect(QStyle::SE_PushButtonContents, &opt, this);
    if (opt.state & (QStyle::State_Sunken | QStyle::State_On))
        contents.translate(style->pixelMetric(QStyle::PM_ButtonShiftHorizontal, &opt, this),
                           style->pixelMetric(QStyle::PM_ButtonShiftVertical, &opt, this));
    const int gap = Scaled(this, 5);
    const int textWidth = this->fontMetrics().horizontalAdvance(withoutMnemonic(text));
    const int x = contents.left() + qMax(0, (contents.width() - (SHIELD_SIZE + gap + textWidth)) / 2);
    const int iconY = contents.top() + (contents.height() - SHIELD_SIZE) / 2;
    const QIcon::Mode mode = this->isEnabled() ? QIcon::Normal : QIcon::Disabled;
    p.drawPixmap(x, iconY, shield.pixmap(QSize(SHIELD_SIZE, SHIELD_SIZE), this->devicePixelRatioF(), mode));

    int flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic;
    if (!style->styleHint(QStyle::SH_UnderlineShortcut, &opt, this))
        flags |= Qt::TextHideMnemonic;
    const int textX = x + SHIELD_SIZE + gap;
    const QRect textRect(textX, contents.top(), qMax(0, contents.right() - textX + 1), contents.height());
    style->drawItemText(&p, textRect, flags, opt.palette, this->isEnabled(), text, QPalette::ButtonText);
}

// ── Status bar ────────────────────────────────────────────────────────────────

StatusBar::StatusBar(QWidget *parent) : QStatusBar(parent)
{}

QWidget *StatusBar::CreateSeparator(QWidget *parent)
{
    return new PaneSeparator(parent);
}

void StatusBar::paintEvent(QPaintEvent *event)
{
    {
        QPainter p(this);
        p.fillRect(this->rect(), AppTheme::Adapt(QColor(STATUS_BACKGROUND)));
        p.fillRect(QRect(0, 0, this->width(), 1), AppTheme::Adapt(QColor(STATUS_LINE)));
        p.fillRect(QRect(0, 1, this->width(), 1), AppTheme::Adapt(QColor(Qt::white)));
    }
    QStatusBar::paintEvent(event);
}
