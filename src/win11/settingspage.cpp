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

#include "settingspage.h"
#include "win11widgets.h"
#include "../win7/apptheme.h"

#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QDesktopServices>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QStyleOptionFocusRect>
#include <QUrl>

#include <functional>

using namespace Win11;

namespace
{
    //! Windows 11 Task Manager's Settings page in pixels at 96 dpi, measured
    //! [TM11]: from the top left of the page (right of the navigation pane,
    //! below the search row) and of each card. A foot is the row below.
    namespace Layout
    {
        constexpr int Left = 25;
        constexpr int Right = 24;
        constexpr int TitleBaseline = 28;
        constexpr int TitleSize = 20;
        constexpr int FirstHeadingBaseline = 73;
        constexpr int HeadingSize = 14;
        constexpr int HeadingToCard = 14;     // a heading's baseline to the top of the card below
        constexpr int CardToHeading = 37;     // the foot of a card to the next heading's baseline
        constexpr int CardGap = 8;
        constexpr int CardHeight = 69;        // with its border
        constexpr int CardRadius = 4;
        constexpr int IconLeft = 23;
        constexpr int IconTop = 23;
        constexpr int IconSize = 20;
        constexpr int TextLeft = 66;
        constexpr int NameBaseline = 30;
        constexpr int DescriptionBaseline = 47;
        constexpr int NameSize = 14;
        constexpr int DescriptionSize = 12;
        constexpr int ControlRight = 33;
        constexpr int ControlTop = 17;
        constexpr int ControlHeight = 32;
        constexpr int ControlMinWidth = 130;
        constexpr int ChevronRight = 25;      // its middle from the right edge
        constexpr int RowHeight = 48;         // then a line of the face
        constexpr int CheckMiddle = 80;
        constexpr int CheckTextLeft = 102;
        constexpr int CheckBaseline = 28;
        constexpr int HeadingToButton = 21;
        constexpr int ButtonHeight = 32;
        constexpr int ButtonToHeading = 29;
        constexpr int ButtonPad = 12;
        constexpr int Bottom = 98;
    }

    // Light: Windows 7's white, in its group box border [W7C][F4]; dark:
    // Windows 11's cards, measured [TM11]
    QColor cardFill()   { return Colors::Pick(0xffffff, 0x2b2b2b); }
    QColor headerFill() { return Colors::Pick(0xffffff, 0x2d2d2d); }
    QColor cardBorder() { return Colors::Pick(0xd5dfe5, 0x1d1d1d); }

    //! The page under the cards: the title and the headings.
    class Content : public QWidget
    {
        public:
            struct Text
            {
                QString Words;
                int     Baseline;
                bool    Title;
            };

            using QWidget::QWidget;
            QVector<Text> Texts;

        protected:
            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                p.fillRect(this->rect(), Colors::Face());
                p.setPen(this->palette().color(QPalette::WindowText));
                for (const Text &text : std::as_const(this->Texts))
                {
                    p.setFont(UiFont(this, text.Title ? Layout::TitleSize : Layout::HeadingSize, QFont::Medium));
                    p.drawText(Px(this, Layout::Left), text.Baseline, text.Words);
                }
            }
    };

    //! A setting: its icon, name and description, and its control at the
    //! right. With rows, an expander: a chevron instead of the control, and
    //! the rows below when open.
    class SettingCard : public QWidget
    {
        public:
            SettingCard(const QString &icon, const QString &name, const QString &description, QWidget *parent)
                : QWidget(parent), m_icon(QIcon::fromTheme(icon)), m_name(name), m_description(description)
            {}

            void SetControl(QWidget *control)
            {
                this->m_control = control;
                control->setParent(this);
                control->setFixedHeight(Px(this, Layout::ControlHeight));
                this->placeChildren();
            }

            void AddRow(QWidget *row)
            {
                row->setParent(this);
                this->m_rows.append(row);
                this->placeChildren();
            }

            int Height() const
            {
                const int rows = this->m_expanded ? int(this->m_rows.size()) : 0;
                return Px(this, Layout::CardHeight) + rows * (Px(this, Layout::RowHeight) + 1) + (rows > 0 ? 1 : 0);
            }

            std::function<void()> Toggled;

        protected:
            void resizeEvent(QResizeEvent *) override
            {
                this->placeChildren();
            }

            void mouseReleaseEvent(QMouseEvent *event) override
            {
                if (this->m_rows.isEmpty() || event->button() != Qt::LeftButton
                    || event->position().y() >= Px(this, Layout::CardHeight))
                {
                    return;
                }
                this->m_expanded = !this->m_expanded;
                for (QWidget *row : std::as_const(this->m_rows))
                    row->setVisible(this->m_expanded);
                if (this->Toggled)
                    this->Toggled();
                this->update();
            }

            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                const int header = Px(this, Layout::CardHeight);
                const bool expander = !this->m_rows.isEmpty();
                const bool open = expander && this->m_expanded;
                const double radius = Px(this, Layout::CardRadius);
                QPainterPath outline;
                outline.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
                p.setRenderHint(QPainter::Antialiasing, true);
                p.fillPath(outline, cardFill());
                if (expander)
                {
                    p.save();
                    p.setClipPath(outline);
                    p.fillRect(QRect(0, 0, this->width(), open ? header - 1 : this->height()), headerFill());
                    p.restore();
                }
                p.setPen(QPen(cardBorder(), 1.0));
                p.setBrush(Qt::NoBrush);
                p.drawPath(outline);
                p.setRenderHint(QPainter::Antialiasing, false);
                if (open)
                {
                    // The header's foot in the border colour; a line of the face below each row
                    p.fillRect(QRect(1, header - 1, this->width() - 2, 1), cardBorder());
                    int top = header;
                    for (int i = 0; i < this->m_rows.size(); ++i)
                    {
                        top += Px(this, Layout::RowHeight);
                        p.fillRect(QRect(1, top, this->width() - 2, 1), Colors::Face());
                        ++top;
                    }
                }

                const int iconSize = Px(this, Layout::IconSize);
                this->m_icon.paint(&p, QRect(Px(this, Layout::IconLeft), Px(this, Layout::IconTop), iconSize, iconSize));
                const int textLeft = Px(this, Layout::TextLeft);
                const int textRight = (this->m_control ? this->m_control->x() : this->width() - Px(this, Layout::ChevronRight))
                                      - Px(this, 16);
                const QRect text(textLeft, 0, qMax(0, textRight - textLeft), header);
                p.setFont(UiFont(this, Layout::NameSize));
                p.setPen(this->palette().color(QPalette::WindowText));
                DrawTextAt(p, text, Px(this, Layout::NameBaseline), Qt::AlignLeft, this->m_name);
                p.setFont(UiFont(this, Layout::DescriptionSize));
                p.setPen(Colors::SecondaryText());
                DrawTextAt(p, text, Px(this, Layout::DescriptionBaseline), Qt::AlignLeft, this->m_description);

                if (expander)
                {
                    // A chevron 12 x 6, up when open
                    const double middle = this->width() - Px(this, Layout::ChevronRight) - 0.5;
                    const double top = Px(this, 32) + 0.5;
                    const double foot = Px(this, 37) + 0.5;
                    const double half = Px(this, 5.5);
                    QPolygonF chevron;
                    if (open)
                        chevron << QPointF(middle - half, foot) << QPointF(middle, top) << QPointF(middle + half, foot);
                    else
                        chevron << QPointF(middle - half, top) << QPointF(middle, foot) << QPointF(middle + half, top);
                    p.setRenderHint(QPainter::Antialiasing, true);
                    p.setPen(QPen(this->palette().color(QPalette::WindowText), 1.0));
                    p.drawPolyline(chevron);
                }
            }

        private:
            void placeChildren()
            {
                if (this->m_control)
                {
                    const int width = qMax(Px(this, Layout::ControlMinWidth), this->m_control->sizeHint().width());
                    this->m_control->setGeometry(this->width() - Px(this, Layout::ControlRight) - width,
                                                 Px(this, Layout::ControlTop), width, Px(this, Layout::ControlHeight));
                }
                int top = Px(this, Layout::CardHeight);
                for (QWidget *row : std::as_const(this->m_rows))
                {
                    row->setGeometry(1, top, qMax(0, this->width() - 2), Px(this, Layout::RowHeight));
                    top += Px(this, Layout::RowHeight) + 1;
                }
            }

            QIcon            m_icon;
            QString          m_name;
            QString          m_description;
            QWidget         *m_control { nullptr };
            QVector<QWidget *> m_rows;
            bool             m_expanded { true };
    };

    //! A row of an expander: Windows 7's check box where Windows 11 has
    //! its own, and the name after it [TM11].
    class CheckRow : public QAbstractButton
    {
        public:
            CheckRow(const QString &text, QWidget *parent) : QAbstractButton(parent)
            {
                this->setText(text);
                this->setCheckable(true);
                this->setAttribute(Qt::WA_Hover);
                this->setFocusPolicy(Qt::StrongFocus);
            }

        protected:
            bool hitButton(const QPoint &pos) const override
            {
                const QRect box = this->indicator();
                const int right = this->textLeft() + QFontMetrics(UiFont(this, Layout::NameSize)).horizontalAdvance(this->text());
                return QRect(box.left(), 0, right - box.left(), this->height()).contains(pos);
            }

            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                QStyleOptionButton option;
                option.initFrom(this);
                option.state |= this->isChecked() ? QStyle::State_On : QStyle::State_Off;
                if (this->isDown())
                    option.state |= QStyle::State_Sunken;
                option.rect = this->indicator();
                this->style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &option, &p, this);

                const QFont font = UiFont(this, Layout::NameSize);
                p.setFont(font);
                const QPalette::ColorGroup group = this->isEnabled() ? QPalette::Normal : QPalette::Disabled;
                p.setPen(this->palette().color(group, QPalette::WindowText));
                const int left = this->textLeft();
                const int baseline = Px(this, Layout::CheckBaseline);
                DrawTextAt(p, QRect(left, 0, qMax(0, this->width() - left), this->height()), baseline, Qt::AlignLeft, this->text());
                if (this->hasFocus())
                {
                    const QFontMetrics fm(font);
                    QStyleOptionFocusRect focus;
                    focus.initFrom(this);
                    focus.rect = QRect(left - 2, baseline - fm.ascent() - 1, fm.horizontalAdvance(this->text()) + 4, fm.height() + 2);
                    this->style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &p, this);
                }
            }

        private:
            // The row starts inside the card's border
            int textLeft() const
            {
                return Px(this, Layout::CheckTextLeft) - 1;
            }

            QRect indicator() const
            {
                QStyleOptionButton option;
                option.initFrom(this);
                const int w = this->style()->pixelMetric(QStyle::PM_IndicatorWidth, &option, this);
                const int h = this->style()->pixelMetric(QStyle::PM_IndicatorHeight, &option, this);
                return QRect(Px(this, Layout::CheckMiddle) - 1 - w / 2, (this->height() - h) / 2, w, h);
            }
    };

    //! Keeps a list and a group of checkable actions in step.
    void bindCombo(QComboBox *box, const QList<QAction *> &actions)
    {
        for (int i = 0; i < actions.size(); ++i)
        {
            QAction *action = actions.at(i);
            if (!action)
                continue;
            if (action->isChecked())
                box->setCurrentIndex(i);
            QObject::connect(action, &QAction::toggled, box, [box, i](bool on)
            {
                if (!on)
                    return;
                const QSignalBlocker blocker(box);
                box->setCurrentIndex(i);
            });
        }
        QObject::connect(box, &QComboBox::activated, box, [actions](int index)
        {
            if (index >= 0 && index < actions.size() && actions.at(index))
                actions.at(index)->trigger();
        });
    }

    CheckRow *boundRow(QAction *action, const QString &text, QWidget *parent)
    {
        auto *row = new CheckRow(text, parent);
        if (!action)
        {
            row->setEnabled(false);
            return row;
        }
        row->setChecked(action->isChecked());
        QObject::connect(row, &QAbstractButton::toggled, action, [action](bool on)
        {
            if (action->isChecked() != on)
                action->setChecked(on);
        });
        QObject::connect(action, &QAction::toggled, row, [row](bool on)
        {
            const QSignalBlocker blocker(row);
            row->setChecked(on);
        });
        return row;
    }
}

SettingsPage::SettingsPage(const SettingsActions &actions, const QStringList &pageNames, int startPage, QWidget *parent)
    : QScrollArea(parent), m_actions(actions)
{
    this->setFrameShape(QFrame::NoFrame);
    this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    this->viewport()->setAutoFillBackground(false);
    auto *content = new Content(this);
    this->m_content = content;
    this->setWidget(content);

    const auto heading = [this](const QString &text)
    {
        this->m_blocks.append({ Block::Heading, text, nullptr });
    };
    const auto card = [this, content](const QString &icon, const QString &name, const QString &description)
    {
        auto *setting = new SettingCard(icon, name, description, content);
        this->m_blocks.append({ Block::Card, QString(), setting });
        return setting;
    };
    const auto combo = [content](const QStringList &items)
    {
        auto *box = new QComboBox(content);
        box->addItems(items);
        box->setFont(UiFont(content, Layout::NameSize));
        return box;
    };
    const auto button = [this, content](const QString &text)
    {
        auto *push = new QPushButton(text, content);
        const QFont font = UiFont(content, Layout::NameSize);
        push->setFont(font);
        push->setFixedSize(QFontMetrics(font).horizontalAdvance(text) + 2 * Px(content, Layout::ButtonPad),
                           Px(content, Layout::ButtonHeight));
        this->m_blocks.append({ Block::Button, QString(), push });
        return push;
    };

    heading(tr("Appearance"));
    SettingCard *theme = card(QStringLiteral("preferences-desktop-theme"), tr("App theme"),
                              tr("Select which app theme to display"));
    this->m_theme = combo({ Win7::AppTheme::ModeName(Win7::AppTheme::ModeLight),
                            Win7::AppTheme::ModeName(Win7::AppTheme::ModeDark),
                            Win7::AppTheme::ModeName(Win7::AppTheme::ModeSystem) });
    bindCombo(this->m_theme, { actions.ThemeLight, actions.ThemeDark, actions.ThemeSystem });
    theme->SetControl(this->m_theme);

    SettingCard *layout = card(QStringLiteral("preferences-system-windows-actions"), tr("Layout"),
                               tr("Windows 11's navigation pane, or Windows 7's tabs and menus"));
    this->m_layout = combo({ tr("Windows 11"), tr("Windows 7") });
    connect(this->m_layout, &QComboBox::activated, this, [this](int index)
    {
        if (index != 1)
            return;
        {
            const QSignalBlocker blocker(this->m_layout);
            this->m_layout->setCurrentIndex(0);   // this page belongs to the Windows 11 layout
        }
        if (this->m_actions.SwitchLayout)
            this->m_actions.SwitchLayout->trigger();
    });
    layout->SetControl(this->m_layout);

    heading(tr("General"));
    SettingCard *start = card(QStringLiteral("user-home"), tr("Default start page"),
                              tr("Set which page is shown when Task Manager starts"));
    this->m_startPage = combo(pageNames);
    this->m_startPage->setCurrentIndex(qBound(0, startPage, int(pageNames.size()) - 1));
    connect(this->m_startPage, &QComboBox::currentIndexChanged, this, &SettingsPage::startPageChanged);
    start->SetControl(this->m_startPage);

    SettingCard *speed = card(QStringLiteral("view-refresh"), tr("Real time update speed"),
                              tr("Select how often the system resource usage report is updated"));
    this->m_speed = combo({ tr("High"), tr("Normal"), tr("Low"), tr("Paused") });
    bindCombo(this->m_speed, { actions.SpeedHigh, actions.SpeedNormal, actions.SpeedLow, actions.SpeedPaused });
    speed->SetControl(this->m_speed);

    SettingCard *windows = card(QStringLiteral("preferences-system-windows"), tr("Window management"),
                                tr("Set the default window behavior of Task Manager"));
    windows->AddRow(boundRow(actions.AlwaysOnTop, tr("Always on top"), windows));
    windows->AddRow(boundRow(actions.MinimizeOnUse, tr("Minimize on use"), windows));
    windows->AddRow(boundRow(actions.HideWhenMinimized, tr("Hide when minimized"), windows));
    windows->Toggled = [this] { this->relayout(); };

    heading(tr("Reset settings"));
    QPushButton *reset = button(tr("Reset all settings to default"));
    connect(reset, &QPushButton::clicked, this, &SettingsPage::resetAll);

    heading(tr("Feedback"));
    QPushButton *feedback = button(tr("Send feedback"));
    connect(feedback, &QPushButton::clicked, this, []
    {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/BuggingDev/TuxManager7/issues")));
    });

    connect(Win7::AppTheme::Instance(), &Win7::AppTheme::changed, this, [this]
    {
        this->m_content->update();
    });
}

int SettingsPage::StartPage() const
{
    return this->m_startPage->currentIndex();
}

void SettingsPage::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);
    this->relayout();
}

void SettingsPage::relayout()
{
    auto *content = static_cast<Content *>(this->m_content);
    const int width = this->viewport()->width();
    const int left = Px(this, Layout::Left);
    const int cardWidth = qMax(Px(this, 320), width - left - Px(this, Layout::Right));
    content->Texts.clear();
    content->Texts.append({ tr("Settings"), Px(this, Layout::TitleBaseline), true });

    int foot = 0;   // below the last card or button, or a heading's baseline
    Block::Kind last = Block::Heading;
    bool first = true;
    for (const Block &block : std::as_const(this->m_blocks))
    {
        switch (block.KindOf)
        {
            case Block::Heading:
                foot = first ? Px(this, Layout::FirstHeadingBaseline)
                             : foot + Px(this, last == Block::Button ? Layout::ButtonToHeading : Layout::CardToHeading);
                content->Texts.append({ block.Text, foot, false });
                break;
            case Block::Card:
            {
                auto *setting = static_cast<SettingCard *>(block.Widget);
                const int top = foot + Px(this, last == Block::Heading ? Layout::HeadingToCard : Layout::CardGap);
                setting->setGeometry(left, top, cardWidth, setting->Height());
                foot = top + setting->Height();
                break;
            }
            case Block::Button:
            {
                const int top = foot + Px(this, Layout::HeadingToButton);
                block.Widget->move(left, top);
                foot = top + block.Widget->height();
                break;
            }
        }
        last = block.KindOf;
        first = false;
    }
    content->resize(width, foot + Px(this, Layout::Bottom));
    content->update();
}

void SettingsPage::resetAll()
{
    // As a first start: light, Processes, normal speed, Windows 7's window options
    if (this->m_actions.ThemeLight && !this->m_actions.ThemeLight->isChecked())
        this->m_actions.ThemeLight->trigger();
    this->m_startPage->setCurrentIndex(0);
    if (this->m_actions.SpeedNormal && !this->m_actions.SpeedNormal->isChecked())
        this->m_actions.SpeedNormal->trigger();
    const QList<QPair<QAction *, bool>> windows = { { this->m_actions.AlwaysOnTop, true },
                                                    { this->m_actions.MinimizeOnUse, true },
                                                    { this->m_actions.HideWhenMinimized, false } };
    for (const auto &option : windows)
    {
        if (option.first && option.first->isChecked() != option.second)
            option.first->setChecked(option.second);
    }
}
