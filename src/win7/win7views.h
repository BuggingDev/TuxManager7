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

#ifndef WIN7_WIN7VIEWS_H
#define WIN7_WIN7VIEWS_H

#include <QHeaderView>
#include <QPushButton>
#include <QStatusBar>
#include <QVector>

#include <functional>

class QAbstractItemView;
class QLayout;
class QStyleOptionHeader;
class QTableView;
class QTreeView;

//! The list views, buttons and status bar of the Windows 7 Task Manager.
//! Sizes and colours are measured on Windows 7 screenshots; docs/windows7.md
//! lists them with their sources.
namespace Win7
{
    //! The font in use compared with Windows 7's Segoe UI 9 pt, which has a
    //! 16 px line at 96 dpi: sizes measured on Windows 7 are multiplied by it.
    double Scale(const QWidget *widget);
    int Scaled(const QWidget *widget, int win7Pixels);

    //! The margins of the Applications, Processes, Services and Users pages:
    //! 17, 16, 13 and 15 px between the tab page border and the content,
    //! 7 px between the list and the buttons, 8 px between buttons.
    void SetPageMargins(QLayout *layout, const QWidget *page);
    void SetButtonRowSpacing(QLayout *layout, const QWidget *page);
    //! Margins in Windows 7 pixels around the content of a tab page, less
    //! the frame the tab widget style already leaves inside its border.
    void SetTabPageMargins(QLayout *layout, const QWidget *page, int left, int top, int right, int bottom);

    //! The header of the Windows 7 lists: labels on the left, cut with "..."
    //! when the column is narrow, the sorted column tinted light blue with a
    //! small arrow at the top centre (up when ascending).
    class HeaderView : public QHeaderView
    {
        Q_OBJECT

        public:
            explicit HeaderView(QWidget *parent = nullptr);
            //! Replaces the header of a view and keeps its sorting working.
            //! Call it before the header is set up or connected.
            static HeaderView *Install(QTreeView *view);
            static HeaderView *Install(QTableView *view);
            //! Where the first column's label starts, at 96 dpi (6 by default).
            void SetFirstLabelPad(int pixels) { this->m_firstLabelPad = pixels; }
            //! A layout's own look of the sorted column, called before the
            //! label is drawn: returns true when it drew the section's sort
            //! indicator, and then Windows 7's blue tint and arrow are left
            //! out; false keeps them.
            using SortPainter = std::function<bool(QPainter *painter, const QRect &rect, int logicalIndex, bool ascending)>;
            void SetSortPainter(const SortPainter &painter);

        protected:
            void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const override;
            //! Draws the label of a section over its background: by default
            //! Windows 7's, 6 px into the column, left-aligned and elided.
            virtual void paintLabel(QPainter *painter, const QRect &rect, int logicalIndex,
                                    const QStyleOptionHeader &option, const QString &text) const;
            void copySettings(const QHeaderView *old);

        private:
            int m_firstLabelPad { 6 };
            SortPainter m_sortPainter;
    };

    //! Draws the faint line Windows 7 lists have at the right edge of every
    //! column, from the header to the bottom of the list.
    void ShowColumnLines(QAbstractItemView *view, QHeaderView *header);

    struct ColumnWidth
    {
        int Section;     ///< logical column
        int Win7Width;   ///< width measured on Windows 7
    };
    //! The first time the view is shown, gives the columns the Windows 7
    //! proportions so they fill the list less the width of a scroll bar, as
    //! Windows 7 does. Columns in Stretch mode are left alone. Returns the
    //! helper doing it: delete it to cancel, e.g. after restoring saved widths.
    QObject *FitColumnsWhenShown(QAbstractItemView *view, QHeaderView *header, const QVector<ColumnWidth> &columns);
    //! Cancels every FitColumnsWhenShown of the view: its widths are final.
    void StopFittingColumns(QAbstractItemView *view);

    // The Menu key and Shift+F10 open the view's custom context menu at the
    // selected row (customContextMenuRequested, viewport coordinates)
    void OpenKeyboardMenusAtSelection(QAbstractItemView *view);

    //! A push button with the shield Windows 7 puts on buttons that need an
    //! administrator. The shield is drawn by the button itself: the Windows 7
    //! Kvantum theme hides icons on push buttons.
    class ShieldButton : public QPushButton
    {
        Q_OBJECT

        public:
            explicit ShieldButton(const QString &text, QWidget *parent = nullptr);
            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;
    };

    //! The status bar of Windows 7: a dark line at the top, a light warm
    //! grey background and 1 px separators between the panes.
    class StatusBar : public QStatusBar
    {
        Q_OBJECT

        public:
            explicit StatusBar(QWidget *parent = nullptr);
            //! The line between two panes.
            static QWidget *CreateSeparator(QWidget *parent);

        protected:
            void paintEvent(QPaintEvent *event) override;
    };
}

#endif // WIN7_WIN7VIEWS_H
