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

#ifndef WIN11_WIN11WIDGETS_H
#define WIN11_WIN11WIDGETS_H

#include "../win7/apptheme.h"
#include "../win7/win7views.h"

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QLineEdit>
#include <QSet>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QTreeWidget>
#include <QVector>
#include <QWidget>

class QLabel;
class QStackedWidget;
class QTableView;
class QTreeView;

//! The Windows 11 layout of Task Manager, placed to the pixel as Windows 11's
//! Task Manager places it, and drawn with Windows 7's colours and theme
//! (the window face, white content, the theme's selection, buttons, list
//! header and scroll bars). docs/windows7.md lists the sources.
namespace Win11
{
    //! Windows 7's colours; in the dark theme, those of Windows 11 Task
    //! Manager's dark theme, measured [TM11].
    namespace Colors
    {
        inline QColor Pick(QRgb light, QRgb dark) { return QColor(Win7::AppTheme::IsDark() ? dark : light); }
        // Windows 7's default system colours: the window face (COLOR_3DFACE),
        // content (COLOR_WINDOW), selection (COLOR_HIGHLIGHT) [W7C]
        inline QColor Face()            { return Pick(0xf0f0f0, 0x202020); }
        inline QColor Content()         { return Pick(0xffffff, 0x191919); }
        inline QColor Accent()          { return Pick(0x3399ff, 0x4cc2ff); }
        // Windows 7 Task Manager's tab page border, measured [F2]; the dark
        // card's is Windows 11's card stroke, black at 10 % on the face [TM11C]
        inline QColor CardBorder()      { return Pick(0x898c95, 0x1d1d1d); }
        // Windows 7 Task Manager's group box border, measured [F4]
        inline QColor Rule()            { return Pick(0xd5dfe5, 0x2c2c2c); }
        // The dividers of the theme's list header, measured
        inline QColor HeaderLine()      { return Pick(0xd5d5d5, 0x2d2d2d); }
        // Windows 7 Task Manager's column lines, measured [F2]
        inline QColor ColumnLine()      { return Pick(0xebf4fe, 0x2d2d2d); }
        // The plain lists (Details, Services): header dividers and the two
        // pixels of a column line; light ones are a choice
        inline QColor ListHeaderLine()  { return Pick(0xd5d5d5, 0x636363); }
        inline QColor ListLine()        { return Pick(0xe3e8ee, 0x3b3b3b); }
        inline QColor ListLineShade()   { return Pick(0xf3f8fe, 0x17202a); }
        // Windows 7 Explorer, measured on [HB]
        inline QColor CommandText()     { return Pick(0x1e395b, 0xffffff); }
        inline QColor PaneDivider()     { return Pick(0xd6e5f5, 0x2d2d2d); }
        inline QColor GroupHeading()    { return Pick(0x1e3287, 0x99ccff); }
        inline QColor GroupRule()       { return Pick(0xe2e2e2, 0x3b3b3b); }
        inline QColor GroupTriangle()   { return Pick(0x262626, 0xd9d9d9); }
        inline QColor InfoText()        { return Pick(0x5a6779, 0xcfcfcf); }
        // Windows 7's main instruction [UXF] and grey text (COLOR_GRAYTEXT) [W7C]
        inline QColor MainInstruction() { return Pick(0x003399, 0xffffff); }
        inline QColor GrayText()        { return Pick(0x6d6d6d, 0x707070); }
        // Secondary text: list header names, descriptions
        inline QColor SecondaryText()   { return Pick(0x4c607a, 0xcccccc); }
        // Links (Windows 7: COLOR_HOTLIGHT [W7C])
        inline QColor Link()            { return Pick(0x0066cc, 0x99ebff); }
        // The dark theme's subtle fills, white at 6 % (hover, the current
        // page) and 4 % (both, pressed), and its disabled text, white at
        // 36 %: Windows 11's, measured on the face and the card [TM11C]
        inline QColor SubtleFill()      { return QColor(255, 255, 255, 15); }
        inline QColor SubtleFillDeep()  { return QColor(255, 255, 255, 10); }
        inline QColor DisabledText()    { return QColor(255, 255, 255, 93); }
    }

    //! Windows 11 Task Manager's icons: glyphs of the Segoe Fluent Icons
    //! font, each found by matching the font's glyphs against the reference
    //! shots [TM11C]. They are drawn where that font is installed (copied
    //! from a Windows installation, as Win7Nux's "win7nux fonts" does; it is
    //! never shipped); elsewhere the theme's icons stand in.
    namespace Glyph
    {
        // Navigation pane, 16 px
        constexpr char16_t Processes = 0xECAA;
        constexpr char16_t Performance = 0xE9D9;
        constexpr char16_t AppHistory = 0xE81C;
        constexpr char16_t Startup = 0xEC4A;
        constexpr char16_t Users = 0xE716;
        constexpr char16_t Details = 0xE8FD;
        constexpr char16_t Services = 0xEA86;
        constexpr char16_t Settings = 0xE713;   // 15 px: Windows 11 animates its own
        // Commands, 16 px
        constexpr char16_t RunTask = 0xEFDA;
        constexpr char16_t EndTask = 0xE733;    // also Disable
        constexpr char16_t Efficiency = 0xEC0A;
        constexpr char16_t Start = 0xE768;
        constexpr char16_t Stop = 0xE71A;
        constexpr char16_t Restart = 0xE777;
        constexpr char16_t OpenServices = 0xE7C5;
        constexpr char16_t Enable = 0xF78C;
        constexpr char16_t Properties = 0xE679;
        constexpr char16_t Disconnect = 0xF69B;
        constexpr char16_t ManageAccounts = 0xE716;
        // The search box's magnifier, 12 px
        constexpr char16_t Search = 0xE71E;
        // Sort chevrons, 9 px: the plain lists' (Details, Services) and the
        // small ones of the other lists
        constexpr char16_t SortUp = 0xE70E;
        constexpr char16_t SortDown = 0xE70D;
        constexpr char16_t SortUpSmall = 0xE96D;
        constexpr char16_t SortDownSmall = 0xE96E;
        // Row expanders, 12 px
        constexpr char16_t Collapsed = 0xE970;
        constexpr char16_t Expanded = 0xE96E;
    }
    //! Whether Segoe Fluent Icons is installed.
    bool HasGlyphs();
    //! Draws a glyph with its em box's top left at origin, the size in
    //! pixels at 96 dpi; origin is in device pixels.
    void PaintGlyph(QPainter &p, const QWidget *widget, const QPointF &origin, char16_t glyph, double pixels, const QColor &color);

    //! Windows 11 Task Manager's geometry in pixels at 96 dpi, measured on a
    //! 1530 x 870 window [TM11]. Coordinates are from the top left of the
    //! client area unless the name says otherwise.
    namespace Metrics
    {
        constexpr int TitleRow = 51;          // the search row; the content card's border follows
        constexpr int SearchWidth = 515;
        constexpr int SearchHeight = 32;
        constexpr int SearchTop = 9;
        constexpr int SearchShift = 9;        // left of the centre
        constexpr int SearchRadius = 4;
        constexpr int SearchIconCentre = 20;  // from the box's left
        constexpr int SearchTextLeft = 47;
        constexpr int SearchBaseline = 21;    // from the box's top

        constexpr int NavExpanded = 240;
        constexpr int NavCompact = 48;
        constexpr int NavExpandBreak = 1008;  // narrower windows fold the pane
        constexpr int NavItemLeft = 4;
        constexpr int NavItemWidth = 232;
        constexpr int NavItemHeight = 36;
        constexpr int NavPitch = 40;
        constexpr int NavFirstTop = 6;        // the menu button; the pages follow, from the pane's top
        constexpr int NavBottomGap = 6;       // below Settings
        constexpr int NavIconLeft = 16;
        constexpr int NavTextLeft = 49;
        constexpr int NavTextBaseline = 24;   // from the item's top
        constexpr int NavRadius = 4;
        constexpr int PillWidth = 3;
        constexpr int PillHeight = 16;

        constexpr int CardRadius = 8;
        constexpr int HeaderRow = 49;         // page title and commands, inside the card's border
        constexpr int TitleLeft = 18;         // from the card's border
        constexpr int ListTop = 52;           // from the card's border: the rule, a line of face, then the list
        constexpr int ListLeft = 2;
        constexpr int CommandHeight = 40;
        constexpr int CommandPad = 12;
        constexpr int CommandGap = 8;         // icon to text
        constexpr int SeparatorWidth = 5;     // the line in the middle
        constexpr int SeparatorBeforeMore = 3; // the line at the right
        constexpr int SeparatorHeight = 32;
        constexpr int MoreWidth = 48;
        constexpr int CommandsRight = 2;      // from the window's right edge

        constexpr int ListHeader = 51;        // with the line that closes it
        constexpr int HeaderNameBaseline = 43;
        constexpr int HeaderTotalBaseline = 22;
        constexpr int HeaderPad = 6;
        constexpr int HeaderFirstPad = 15;
        constexpr int Row = 28;
        constexpr int RowBaseline = 18;       // from the row's top
        constexpr int ExpanderCentre = 21;
        constexpr int RowIconLeft = 36;
        constexpr int RowTextLeft = 58;
        constexpr int RowIndent = 22;         // per level: a child's icon under its parent's name
        constexpr int CellPad = 6;
        constexpr int CellPadRight = 7;
        // Lists without totals (Startup apps, App history): a 27 px header
        // with the name 19 px down, under a note
        constexpr int ShortHeader = 27;
        constexpr int ShortHeaderNameBaseline = 19;
        constexpr int StartupNote = 53;       // the last BIOS time
        constexpr int StartupNoteBaseline = 28;
        constexpr int HistoryNote = 62;       // the caption and its link
        constexpr int HistoryCaptionBaseline = 24;
        constexpr int HistoryLinkBaseline = 41;
        constexpr int NoteLeft = 15;          // as the first header label
        constexpr int NoteRight = 18;         // from the card's right edge
        constexpr int NoteGap = 5;            // a label to its value
        constexpr int EmptyBaseline = 20;     // "No data", under the header
        // The plain lists of Details and Services: a 25 px header, 25 px
        // rows, a 16 px icon 8 px into the first column, its text at 30
        constexpr int PlainHeader = 25;
        constexpr int PlainRow = 25;
        constexpr int PlainBaseline = 17;
        constexpr int PlainIconLeft = 8;
        constexpr int PlainIconTop = 3;
        constexpr int PlainTextLeft = 30;

        // Text sizes in pixels
        constexpr int TextSize = 12;
        constexpr int NavTextSize = 14;
        constexpr int TitleSize = 14;
        constexpr int TotalSize = 15;
    }

    //! The layout's typeface: Noto Sans, which reads well on Linux at these
    //! sizes and comes with KDE Plasma, else the desktop's own. Windows 11's
    //! semibold is Noto Sans Medium here: as dark at 12 px (docs/windows7.md).
    QFont UiFont(const QWidget *widget, int pixels, QFont::Weight weight = QFont::Normal);
    //! Pixels at 96 dpi to this widget's screen.
    int Px(const QWidget *widget, double pixels);

    //! Draws one line of text with its baseline where Windows 11 puts it,
    //! whatever the font's own ascent and descent; elided to the rectangle.
    void DrawTextAt(QPainter &p, const QRect &rect, int baseline, Qt::Alignment align, const QString &text);
    //! The theme's item view background: hover, selection, or both.
    void PaintItemPanel(QPainter &p, const QWidget *widget, const QRect &rect, QStyle::State state);

    //! The heat map shade of a cell [W8]: pale yellow for little use,
    //! darker yellow and orange for more, red once it is critical.
    QColor HeatColor(double fraction);
    //! Data role of a cell's share (0 to 1) for the heat map.
    constexpr int HeatRole = Qt::UserRole + 21;
    //! Data role of a row's level for ListTree (0 for top rows).
    constexpr int LevelRole = Qt::UserRole + 22;

    //! Windows 7 Explorer's group heading: a triangle, the title in blue and
    //! a grey rule to the right edge.
    void PaintGroupHeading(QPainter &p, const QRect &rect, const QFont &font, const QString &title, bool expanded);
    //! The font of group headings: 11 pt where the text is 9 pt.
    QFont GroupHeadingFont(const QFont &base);
    //! Windows 7 Explorer's expand triangle, 6 px wide from left: filled and
    //! pointing down-right when expanded, an outline pointing right when not.
    void PaintTriangle(QPainter &p, double left, double middle, bool expanded);
    //! A row's expander: Windows 11's chevron where its glyphs are
    //! installed, else Windows 7 Explorer's triangle; centre is the
    //! expander's centre (Metrics::ExpanderCentre), middle the row's.
    void PaintExpander(QPainter &p, const QWidget *widget, double centre, double middle, bool expanded);

    //! A tree with Windows 7 Explorer's triangles and no branch lines.
    class TreeWidget : public QTreeWidget
    {
        Q_OBJECT

        public:
            explicit TreeWidget(QWidget *parent = nullptr);

        protected:
            void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override;
    };

    //! The list of Windows 11's Processes, Users, App history and Startup
    //! apps pages: 28 px rows, the expander, icon and name where Windows 11
    //! puts them (room for the expander on every page), the heat map. Rows
    //! are drawn by ListDelegate; the level of a row (LevelRole) moves its
    //! icon and name.
    class ListTree : public QTreeWidget
    {
        Q_OBJECT

        public:
            explicit ListTree(QWidget *parent = nullptr);
            //! The rectangle of a row's expander, in viewport coordinates.
            QRect ExpanderRect(const QModelIndex &index) const;
            //! Shown under the header while no row is (App history: "No data").
            void SetEmptyText(const QString &text) { this->m_emptyText = text; this->viewport()->update(); }

        protected:
            void mousePressEvent(QMouseEvent *event) override;
            void paintEvent(QPaintEvent *event) override;
            void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}

        private:
            //! The bottom of the last row shown, -1 without rows.
            int rowsBottom() const;

            QString m_emptyText;
    };

    //! Rows of a ListTree: the theme's hover and selection, the heat map
    //! behind cells with a HeatRole value, text padded as in Windows 11.
    class ListDelegate : public QStyledItemDelegate
    {
        public:
            explicit ListDelegate(ListTree *tree);
            void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
            QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

        protected:
            //! The first column: expander, icon and name.
            void paintName(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const;
            void paintBackground(QPainter *painter, const QStyleOptionViewItem &option) const;
            //! Windows 11's baseline in a row.
            int baseline(const QRect &row) const;
            ListTree *m_tree;
    };

    //! Rows of the plain lists (Details, Services) as Windows 11 draws them
    //! [TM11]: an icon in the first column (the model's, or the fallback),
    //! text on Windows 11's baseline, the two-pixel column line.
    class PlainDelegate : public QStyledItemDelegate
    {
        public:
            PlainDelegate(QTableView *view, const QIcon &fallback, const QSet<int> &leftColumns);
            void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
            QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

        private:
            QTableView *m_view;
            QIcon       m_fallback;
            QSet<int>   m_leftColumns;   ///< numbers Windows 11 puts on the left (PID)
    };

    //! Gives a Windows 7 table Windows 11's plain list metrics [TM11]: the
    //! first column's label starts firstLabelPad px in; leftColumns are
    //! left-aligned whatever the model says.
    void StylePlainTable(QTableView *view, const QIcon &fallback, int firstLabelPad, const QSet<int> &leftColumns);

    //! A command of a page: a 16 px icon and its name, 12 px either side, on
    //! the theme's tool button glass while hovered. Without text it is the
    //! "More" button: three dots.
    class CommandButton : public QToolButton
    {
        Q_OBJECT

        public:
            CommandButton(const QIcon &icon, const QString &text, QWidget *parent = nullptr);
            QSize sizeHint() const override;
            QSize minimumSizeHint() const override;
            //! Windows 11's glyph, drawn in place of the icon where it is installed.
            void SetGlyph(char16_t glyph) { this->m_glyph = glyph; this->update(); }

        protected:
            void paintEvent(QPaintEvent *event) override;

        private:
            char16_t m_glyph { 0 };
    };

    //! The line between the first command and the others.
    class CommandSeparator : public QWidget
    {
        public:
            //! beforeMore: the separator right before "More", 2 px nearer it.
            explicit CommandSeparator(QWidget *parent = nullptr, bool beforeMore = false);
            QSize sizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;

        private:
            bool m_beforeMore;
    };

    //! The search box of the search row: the magnifier where Windows 11 has
    //! it, before the text, in Windows 7's text box in the light theme and in
    //! Windows 11's in the dark one.
    class SearchBox : public QLineEdit
    {
        Q_OBJECT

        public:
            explicit SearchBox(QWidget *parent = nullptr);

        protected:
            void paintEvent(QPaintEvent *event) override;
            void resizeEvent(QResizeEvent *event) override;

        private:
            void updateLook();
            //! The text where Windows 11 has it: after the magnifier, on its baseline.
            void placeText();
            QIcon m_icon;
    };

    //! The navigation pane: the menu button, the pages, and Settings at the
    //! foot; drawn directly (no list widget), the current page with the
    //! theme's selection and a blue bar. Folded, it shows only the icons.
    class NavigationPane : public QWidget
    {
        Q_OBJECT

        public:
            explicit NavigationPane(QWidget *parent = nullptr);
            //! glyph: Windows 11's, drawn in place of the icon where it is installed.
            void AddEntry(int id, const QIcon &icon, char16_t glyph, const QString &text, bool bottom = false);
            void SetCurrent(int id);
            int Current() const { return this->m_current; }
            void SetExpanded(bool expanded);
            bool IsExpanded() const { return this->m_expanded; }
            QSize sizeHint() const override;

        signals:
            void pageChosen(int id);
            void menuButtonClicked();

        protected:
            void paintEvent(QPaintEvent *event) override;
            void mouseMoveEvent(QMouseEvent *event) override;
            void mousePressEvent(QMouseEvent *event) override;
            void mouseReleaseEvent(QMouseEvent *event) override;
            void leaveEvent(QEvent *event) override;
            void keyPressEvent(QKeyEvent *event) override;
            bool event(QEvent *event) override;

        private:
            struct Entry
            {
                int      Id;
                QIcon    Icon;
                char16_t Glyph;
                QString  Text;
                bool     Bottom;
            };
            //! -1 is the menu button, -2 nothing; otherwise an entry's index.
            int hitTest(const QPoint &pos) const;
            QRect entryRect(int index) const;
            QRect menuRect() const;
            void paintItem(QPainter &p, const QRect &rect, bool current, bool hover, bool pressed);
            int indexOf(int id) const;

            QVector<Entry> m_entries;
            int  m_current { -1 };
            int  m_hover { -2 };
            int  m_pressed { -2 };
            bool m_expanded { true };
    };

    //! The white content card: a border on the left and top with Windows 11's
    //! rounded corner, the page title and commands, the rule below them.
    class Card : public QWidget
    {
        Q_OBJECT

        public:
            explicit Card(QWidget *parent = nullptr);
            QLabel *Title() const { return this->m_title; }
            QStackedWidget *Commands() const { return this->m_commands; }
            QStackedWidget *Pages() const { return this->m_pages; }
            //! No card: the page lies on the face and has the whole area,
            //! as Windows 11's Settings page [TM11].
            void SetPlain(bool plain);

        protected:
            void paintEvent(QPaintEvent *event) override;
            void resizeEvent(QResizeEvent *event) override;

        private:
            void relayout();

            QLabel         *m_title;
            QStackedWidget *m_commands;
            QStackedWidget *m_pages;
            bool            m_plain { false };
    };

    //! A Windows 7 list header, 50 px high as Windows 11's: names at the
    //! foot, and above the names of numeric columns their total ("12%").
    class TotalsHeader : public Win7::HeaderView
    {
        Q_OBJECT

        public:
            explicit TotalsHeader(QWidget *parent = nullptr);
            //! Replaces the header of a view, keeping its sorting working.
            static TotalsHeader *Install(QTreeView *view);
            //! A right-aligned column with a total ("12%") above its name.
            void SetTotal(int section, const QString &text, double fraction);
            void SetNumeric(int section);
            //! The first column's name starts further in, over the icons.
            void SetFirstPad(int pixels) { this->m_firstPad = pixels; }
            //! The height with the closing line, and the names' baseline, at 96 dpi.
            void SetMetrics(int height, int nameBaseline);
            QSize sizeHint() const override;

        protected:
            void paintEvent(QPaintEvent *event) override;
            void paintLabel(QPainter *painter, const QRect &rect, int logicalIndex,
                            const QStyleOptionHeader &option, const QString &text) const override;

        private:
            QHash<int, QString> m_totals;
            QHash<int, double>  m_fractions;
            QSet<int>           m_numeric;
            int                 m_firstPad { Metrics::HeaderFirstPad };
            int                 m_height { Metrics::ListHeader };
            int                 m_nameBaseline { Metrics::HeaderNameBaseline };
    };
}

#endif // WIN11_WIN11WIDGETS_H
