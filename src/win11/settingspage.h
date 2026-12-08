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

#ifndef WIN11_SETTINGSPAGE_H
#define WIN11_SETTINGSPAGE_H

#include <QScrollArea>
#include <QStringList>
#include <QVector>

class QAction;
class QComboBox;

namespace Win11
{
    //! The main window's actions that the Settings page changes; the page
    //! and the Windows 7 menus stay in step through them.
    struct SettingsActions
    {
        QAction *SpeedHigh { nullptr };
        QAction *SpeedNormal { nullptr };
        QAction *SpeedLow { nullptr };
        QAction *SpeedPaused { nullptr };
        QAction *AlwaysOnTop { nullptr };
        QAction *MinimizeOnUse { nullptr };
        QAction *HideWhenMinimized { nullptr };
        QAction *SwitchLayout { nullptr };
        QAction *ThemeLight { nullptr };
        QAction *ThemeDark { nullptr };
        QAction *ThemeSystem { nullptr };
    };

    //! The Settings page of Windows 11 Task Manager [B22557], placed as
    //! Windows 11 places it [TM11]: no card, a larger title, headings, and
    //! setting cards with an icon, a name, a description and a list at the
    //! right; Window management opens to its check boxes; the buttons to
    //! reset the settings and to send feedback at the foot. Drawn in Windows
    //! 7's colours and controls, or in Windows 11's dark colours.
    class SettingsPage : public QScrollArea
    {
        Q_OBJECT

        public:
            SettingsPage(const SettingsActions &actions, const QStringList &pageNames, int startPage, QWidget *parent = nullptr);
            int StartPage() const;

        signals:
            void startPageChanged(int page);

        protected:
            void resizeEvent(QResizeEvent *event) override;

        private:
            //! What the page shows, top to bottom.
            struct Block
            {
                enum Kind { Heading, Card, Button } KindOf;
                QString Text;          // a heading
                QWidget *Widget;       // a card, an expander or a button
            };

            void relayout();
            void resetAll();

            SettingsActions m_actions;
            QWidget        *m_content;
            QVector<Block>  m_blocks;
            QComboBox      *m_theme;
            QComboBox      *m_layout;
            QComboBox      *m_startPage;
            QComboBox      *m_speed;
    };
}

#endif // WIN11_SETTINGSPAGE_H
