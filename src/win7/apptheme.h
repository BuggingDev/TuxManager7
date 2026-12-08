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

#ifndef WIN7_APPTHEME_H
#define WIN7_APPTHEME_H

#include <QColor>
#include <QObject>
#include <QString>

namespace Win7
{
    //! Light or dark. Windows 7 had no dark mode: the dark theme is made
    //! from the light one on the user's machine, and the parts Task Manager
    //! paints itself take the colours of Windows 11 Task Manager's dark
    //! theme [TM11] (docs/windows7.md). Under Kvantum, a dark copy of the
    //! desktop's Kvantum theme is written to ~/.config/Kvantum/<theme>Dark
    //! the first time, and loaded with Kvantum's own "kvantum-dark" style;
    //! other styles get a dark palette. The choice is kept in [Win7] Theme.
    class AppTheme : public QObject
    {
        Q_OBJECT

        public:
            //! In the order of Windows 11 Task Manager's App theme list [TM11].
            enum Mode { ModeLight = 0, ModeDark, ModeSystem };

            static AppTheme *Instance();
            //! Whether the dark theme is the one in use.
            static bool IsDark() { return AppTheme::s_dark; }
            //! A colour of the light theme as the dark theme shows it: greys
            //! turned over (white surfaces dark, black text light), strong
            //! colours kept. The dark Kvantum theme is made with it.
            static QColor DarkVariant(const QColor &light);
            //! The colour to paint: as given, or its DarkVariant() in the dark theme.
            static QColor Adapt(const QColor &light) { return AppTheme::s_dark ? AppTheme::DarkVariant(light) : light; }
            //! The names of the modes, for menus and lists.
            static QString ModeName(Mode mode);

            //! Reads the saved choice and applies it; once, before the first
            //! window is shown.
            void Start();
            Mode CurrentMode() const { return this->m_mode; }
            //! Applies and saves the choice.
            void SetMode(Mode mode);

        signals:
            //! The theme in use changed: colours that are not repainted on
            //! their own (style sheets) should be set again.
            void changed();

        private:
            AppTheme();
            void apply();
            static bool ensureDarkKvantum(const QString &theme);

            static bool s_dark;
            Mode    m_mode { ModeLight };
            QString m_baseStyle;     // the style the desktop gave, lower case
            bool    m_started { false };
            bool    m_applied { false };
    };
}

#endif // WIN7_APPTHEME_H
