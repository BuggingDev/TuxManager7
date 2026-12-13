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

#include "apptheme.h"
#include "../configuration.h"
#include "../logger.h"

#include <QApplication>
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QPalette>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <cmath>

using namespace Win7;

bool AppTheme::s_dark = false;

namespace
{
    // Raised when the way a dark Kvantum theme is made changes, so that a
    // theme made by an older Task Manager is made again
    constexpr int DARK_THEME_VERSION = 2;
    const QLatin1String MADE_BY("; Made by Task Manager (TuxManager7)");

    double toLinear(double c)
    {
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    }

    double toGamma(double c)
    {
        c = qBound(0.0, c, 1.0);
        return c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
    }

    double smoothStep(double from, double to, double x)
    {
        const double t = qBound(0.0, (x - from) / (to - from), 1.0);
        return t * t * (3.0 - 2.0 * t);
    }

    //! The dark variant of a colour, worked out in OKLab [OKL], where the
    //! lightness is the one the eye sees: greys turn over (white to the dark
    //! face, black to light text); strong colours keep their lightness; pale
    //! tints turn dark like greys and keep their hue, a little stronger so
    //! that it still shows. Alpha is kept.
    QRgb darkRgb(QRgb rgb)
    {
        const double r = toLinear(qRed(rgb) / 255.0);
        const double g = toLinear(qGreen(rgb) / 255.0);
        const double b = toLinear(qBlue(rgb) / 255.0);
        const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
        const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
        const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
        double lightness = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
        double greenRed = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
        double blueYellow = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;

        const double colour = smoothStep(0.03, 0.13, std::hypot(greenRed, blueYellow));
        const double grey = 0.24 + (1.0 - lightness) * 0.70;
        lightness = grey + (lightness - grey) * colour;
        const double boost = 1.8 - 0.8 * colour;
        greenRed *= boost;
        blueYellow *= boost;

        const double l2 = lightness + 0.3963377774 * greenRed + 0.2158037573 * blueYellow;
        const double m2 = lightness - 0.1055613458 * greenRed - 0.0638541728 * blueYellow;
        const double s2 = lightness - 0.0894841775 * greenRed - 1.2914855480 * blueYellow;
        const double l3 = l2 * l2 * l2;
        const double m3 = m2 * m2 * m2;
        const double s3 = s2 * s2 * s2;
        const double r2 = 4.0767416621 * l3 - 3.3077115913 * m3 + 0.2309699292 * s3;
        const double g2 = -1.2684380046 * l3 + 2.6097574011 * m3 - 0.3413193965 * s3;
        const double b2 = -0.0041960863 * l3 - 0.7034186147 * m3 + 1.7076147010 * s3;
        return qRgba(qRound(toGamma(r2) * 255.0), qRound(toGamma(g2) * 255.0), qRound(toGamma(b2) * 255.0),
                     qAlpha(rgb));
    }

    //! Replaces each match of re with what replacement returns for it.
    template <typename Replacement>
    QString replaceEach(const QString &text, const QRegularExpression &re, Replacement replacement)
    {
        QString out;
        out.reserve(text.size());
        qsizetype last = 0;
        QRegularExpressionMatchIterator it = re.globalMatch(text);
        while (it.hasNext())
        {
            const QRegularExpressionMatch match = it.next();
            out += QStringView(text).mid(last, match.capturedStart() - last);
            out += replacement(match);
            last = match.capturedEnd();
        }
        out += QStringView(text).mid(last);
        return out;
    }

    //! A colour as SVG and Kvantum write it: #rgb, #rrggbb, #rrggbbaa
    //! (alpha last, as in Kvantum), white or black. Invalid when it is none.
    bool parseColour(const QString &text, QRgb &rgb)
    {
        if (text == QLatin1String("white"))
            rgb = qRgb(255, 255, 255);
        else if (text == QLatin1String("black"))
            rgb = qRgb(0, 0, 0);
        else if (text.size() == 9)
        {
            bool ok = false;
            const uint value = QStringView(text).mid(1).toUInt(&ok, 16);
            if (!ok)
                return false;
            rgb = qRgba(int(value >> 24), int((value >> 16) & 0xff), int((value >> 8) & 0xff), int(value & 0xff));
        } else
        {
            const QColor colour(text);
            if (!colour.isValid())
                return false;
            rgb = colour.rgb();
        }
        return true;
    }

    QString writeColour(QRgb rgb, bool alpha)
    {
        QString text = QStringLiteral("#%1%2%3").arg(qRed(rgb), 2, 16, QLatin1Char('0'))
                                               .arg(qGreen(rgb), 2, 16, QLatin1Char('0'))
                                               .arg(qBlue(rgb), 2, 16, QLatin1Char('0'));
        if (alpha)
            text += QStringLiteral("%1").arg(qAlpha(rgb), 2, 16, QLatin1Char('0'));
        return text;
    }

    //! A picture of the theme (PNG or JPEG in base64) in dark colours;
    //! empty when it cannot be read.
    QString darkPicture(QStringView base64, QHash<QRgb, QRgb> &cache)
    {
        QImage image;
        static const QRegularExpression breaks(QStringLiteral("&#(?:10|13|x[aAdD]);|\\s"));
        if (!image.loadFromData(QByteArray::fromBase64(base64.toString().remove(breaks).toLatin1())))
            return QString();
        image = image.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < image.height(); ++y)
        {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x)
            {
                const QRgb pixel = line[x];
                if (qAlpha(pixel) == 0)
                    continue;
                const QRgb opaque = pixel | 0xff000000u;
                auto known = cache.constFind(opaque);
                if (known == cache.constEnd())
                    known = cache.insert(opaque, darkRgb(opaque));
                line[x] = (known.value() & 0x00ffffffu) | (pixel & 0xff000000u);
            }
        }
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!image.save(&buffer, "PNG"))
            return QString();
        return QString::fromLatin1(png.toBase64());
    }

    //! The theme's SVG in dark colours: the colours of fills, strokes,
    //! gradient stops and filters, and the pictures inside it.
    QString darkSvg(const QString &svg)
    {
        static const QRegularExpression colourRe(QStringLiteral(
            "((?:fill|stroke|stop-color|flood-color|lighting-color|color)\\s*[:=]\\s*[\"']?\\s*)"
            "(#[0-9a-fA-F]{6}\\b|#[0-9a-fA-F]{3}\\b|white\\b|black\\b)"));
        // Inkscape breaks the base64 lines with &#10;
        static const QRegularExpression pictureRe(QStringLiteral(
            "(data:image/(?:png|jpeg|jpg);base64,)((?:[A-Za-z0-9+/=\\s]|&#(?:10|13|x[aAdD]);)+)"));
        QHash<QRgb, QRgb> cache;
        const QString recoloured = replaceEach(svg, colourRe, [&cache](const QRegularExpressionMatch &match)
        {
            QRgb rgb;
            if (!parseColour(match.captured(2), rgb))
                return match.captured(0);
            auto known = cache.constFind(rgb);
            if (known == cache.constEnd())
                known = cache.insert(rgb, darkRgb(rgb));
            return match.captured(1) + writeColour(known.value(), false);
        });
        return replaceEach(recoloured, pictureRe, [&cache](const QRegularExpressionMatch &match)
        {
            const QString picture = darkPicture(match.capturedView(2), cache);
            return picture.isEmpty() ? match.captured(0) : match.captured(1) + picture;
        });
    }

    //! The theme's settings in dark colours. The main colours are set to
    //! those of Windows 11 Task Manager's dark theme [TM11], so that the
    //! lists and pages match the parts Task Manager paints itself.
    QString darkConfig(const QString &config, const QString &firstLine)
    {
        static const QRegularExpression colourRe(QStringLiteral(
            "(=\\s*)(#[0-9a-fA-F]{8}\\b|#[0-9a-fA-F]{6}\\b|#[0-9a-fA-F]{3}\\b|white\\b|black\\b)"));
        const QHash<QString, QString> main = {
            { QStringLiteral("window.color"), QStringLiteral("#202020") },
            { QStringLiteral("base.color"), QStringLiteral("#191919") },
            { QStringLiteral("alt.base.color"), QStringLiteral("#202020") },
            { QStringLiteral("text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("inactive.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("window.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("inactive.window.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("button.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("highlight.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("inactive.highlight.text.color"), QStringLiteral("#ffffff") },
            { QStringLiteral("disabled.text.color"), QStringLiteral("#ffffff5d") },
            { QStringLiteral("link.color"), QStringLiteral("#99ebff") },
            { QStringLiteral("link.visited.color"), QStringLiteral("#d7b8ff") },
        };
        QStringList lines = config.split(QLatin1Char('\n'));
        QString section;
        for (QString &line : lines)
        {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1Char('[')))
            {
                section = trimmed;
                continue;
            }
            const qsizetype equals = trimmed.indexOf(QLatin1Char('='));
            if (section == QLatin1String("[GeneralColors]") && equals > 0)
            {
                const QString key = trimmed.left(equals).trimmed();
                if (main.contains(key))
                {
                    line = key + QLatin1Char('=') + main.value(key);
                    continue;
                }
            }
            line = replaceEach(line, colourRe, [](const QRegularExpressionMatch &match)
            {
                QRgb rgb;
                if (!parseColour(match.captured(2), rgb))
                    return match.captured(0);
                return match.captured(1) + writeColour(darkRgb(rgb), match.captured(2).size() == 9);
            });
        }
        return firstLine + QLatin1Char('\n') + lines.join(QLatin1Char('\n'));
    }

    bool writeFile(const QString &path, const QByteArray &data)
    {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write(data);
        return file.commit();
    }

    //! The dark palette for styles other than Kvantum: Windows 11 Task
    //! Manager's dark colours [TM11].
    QPalette darkPalette()
    {
        QPalette p;
        p.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20));
        p.setColor(QPalette::WindowText, Qt::white);
        p.setColor(QPalette::Base, QColor(0x19, 0x19, 0x19));
        p.setColor(QPalette::AlternateBase, QColor(0x20, 0x20, 0x20));
        p.setColor(QPalette::Text, Qt::white);
        p.setColor(QPalette::Button, QColor(0x2d, 0x2d, 0x2d));
        p.setColor(QPalette::ButtonText, Qt::white);
        p.setColor(QPalette::Light, QColor(0x45, 0x45, 0x45));
        p.setColor(QPalette::Midlight, QColor(0x35, 0x35, 0x35));
        p.setColor(QPalette::Mid, QColor(0x2b, 0x2b, 0x2b));
        p.setColor(QPalette::Dark, QColor(0x1a, 0x1a, 0x1a));
        p.setColor(QPalette::Shadow, Qt::black);
        p.setColor(QPalette::Highlight, QColor(0x33, 0x99, 0xff));
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Link, QColor(0x99, 0xeb, 0xff));
        p.setColor(QPalette::LinkVisited, QColor(0xd7, 0xb8, 0xff));
        p.setColor(QPalette::ToolTipBase, QColor(0x2b, 0x2b, 0x2b));
        p.setColor(QPalette::ToolTipText, Qt::white);
        p.setColor(QPalette::PlaceholderText, QColor(0xff, 0xff, 0xff, 0x8a));
        for (QPalette::ColorRole role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
            p.setColor(QPalette::Disabled, role, QColor(0x78, 0x78, 0x78));
        return p;
    }

    //! The Kvantum theme the desktop uses, from ~/.config/Kvantum/kvantum.kvconfig.
    QString kvantumTheme()
    {
        const QString path = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                             + QStringLiteral("/Kvantum/kvantum.kvconfig");
        const QSettings settings(path, QSettings::IniFormat);
        return settings.value(QStringLiteral("theme")).toString().trimmed();
    }
}

AppTheme *AppTheme::Instance()
{
    static AppTheme *instance = new AppTheme();
    return instance;
}

AppTheme::AppTheme() : QObject(qApp)
{}

QColor AppTheme::DarkVariant(const QColor &light)
{
    return QColor::fromRgba(darkRgb(light.rgba()));
}

QString AppTheme::ModeName(Mode mode)
{
    switch (mode)
    {
        case ModeDark:
            return tr("Dark");
        case ModeSystem:
            return tr("Use system setting");
        case ModeLight:
        default:
            return tr("Light");
    }
}

void AppTheme::Start()
{
    if (this->m_started)
        return;
    this->m_started = true;
    this->m_baseStyle = QApplication::style()->name().toLower();
    QSettings settings;
    const QString saved = settings.value(QStringLiteral("Win7/Theme")).toString();
    this->m_mode = saved == QLatin1String("Dark") ? ModeDark
                 : saved == QLatin1String("System") ? ModeSystem : ModeLight;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this]
    {
        if (this->m_mode == ModeSystem)
            this->apply();
    });
#endif
    this->apply();
}

void AppTheme::SetMode(Mode mode)
{
    QSettings settings;
    settings.setValue(QStringLiteral("Win7/Theme"), mode == ModeDark ? QStringLiteral("Dark")
                                                    : mode == ModeSystem ? QStringLiteral("System")
                                                                         : QStringLiteral("Light"));
    this->m_mode = mode;
    this->apply();
}

void AppTheme::apply()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const bool systemDark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    // Qt 6.4 (Debian 12) has no color scheme query; the default palette's
    // window colour is the system's own light/dark choice there.
    const bool systemDark = QGuiApplication::palette().color(QPalette::Window).lightness() < 128;
#endif
    const bool dark = this->m_mode == ModeDark
                      || (this->m_mode == ModeSystem && systemDark);
    const bool first = !this->m_applied;
    this->m_applied = true;
    if (dark == AppTheme::s_dark && (!first || !dark))
        return;   // nothing to change; at start, light is the desktop's own style
    AppTheme::s_dark = dark;

    QStyle *style = nullptr;
    bool palette = false;
    if (this->m_baseStyle.startsWith(QLatin1String("kvantum")))
    {
        if (!dark || AppTheme::ensureDarkKvantum(kvantumTheme()))
            style = QStyleFactory::create(dark ? QStringLiteral("kvantum-dark") : QStringLiteral("kvantum"));
        if (!style && dark)
        {
            // No dark Kvantum theme could be made: a plain dark look
            style = QStyleFactory::create(QStringLiteral("Fusion"));
            palette = true;
        }
    } else
    {
        // Other styles draw with the palette
        palette = dark;
    }
    if (style)
        QApplication::setStyle(style);
    QApplication::setPalette(palette ? darkPalette() : QPalette());
    CFG->ReloadColorScheme();
    LOG_INFO(QString("Theme: %1 (%2)").arg(dark ? "dark" : "light", QApplication::style()->name()));
    emit this->changed();
}

bool AppTheme::ensureDarkKvantum(const QString &theme)
{
    if (theme.isEmpty())
        return false;
    // Kvantum's own name for the dark variant of a theme
    const QString dark = theme.endsWith(QLatin1Char('#')) ? theme.chopped(1) + QStringLiteral("Dark#")
                                                          : theme + QStringLiteral("Dark");
    const QString userRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                             + QStringLiteral("/Kvantum");
    const QString darkDir = userRoot + QLatin1Char('/') + dark;
    const QString darkKvconfig = darkDir + QLatin1Char('/') + dark + QStringLiteral(".kvconfig");
    const QString darkSvgPath = darkDir + QLatin1Char('/') + dark + QStringLiteral(".svg");

    QString firstLine;
    {
        QFile file(darkKvconfig);
        if (file.open(QIODevice::ReadOnly))
            firstLine = QString::fromUtf8(file.readLine()).trimmed();
    }
    const bool ours = firstLine.startsWith(MADE_BY);
    const QString shipped = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                                   QStringLiteral("Kvantum/%1/%1.kvconfig").arg(dark));
    // A dark variant that came with the theme, or the user's own, is used as it is
    if (!ours && (QFileInfo::exists(darkKvconfig) || !shipped.isEmpty()))
        return true;

    QString sourceDir;
    QStringList candidates { userRoot + QLatin1Char('/') + theme };
    candidates += QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("Kvantum/") + theme,
                                            QStandardPaths::LocateDirectory);
    for (const QString &dir : std::as_const(candidates))
    {
        if (QFileInfo::exists(dir + QLatin1Char('/') + theme + QStringLiteral(".kvconfig"))
            && QFileInfo::exists(dir + QLatin1Char('/') + theme + QStringLiteral(".svg")))
        {
            sourceDir = dir;
            break;
        }
    }
    if (sourceDir.isEmpty())
    {
        LOG_WARN("No files of the Kvantum theme " + theme + " to make a dark theme from");
        return false;
    }
    const QString sourceKvconfig = sourceDir + QLatin1Char('/') + theme + QStringLiteral(".kvconfig");
    const QString sourceSvg = sourceDir + QLatin1Char('/') + theme + QStringLiteral(".svg");
    const QString mark = QStringLiteral("%1, version %2, from %3").arg(MADE_BY).arg(DARK_THEME_VERSION).arg(sourceDir);
    const QDateTime made = QFileInfo(darkKvconfig).lastModified();
    if (firstLine == mark && QFileInfo::exists(darkSvgPath) && made >= QFileInfo(sourceSvg).lastModified()
        && made >= QFileInfo(sourceKvconfig).lastModified())
    {
        return true;
    }

    QElapsedTimer timer;
    timer.start();
    QFile svgFile(sourceSvg);
    QFile kvconfigFile(sourceKvconfig);
    if (!svgFile.open(QIODevice::ReadOnly) || !kvconfigFile.open(QIODevice::ReadOnly))
        return false;
    const QString svg = darkSvg(QString::fromUtf8(svgFile.readAll()));
    const QString kvconfig = darkConfig(QString::fromUtf8(kvconfigFile.readAll()), mark);
    // The settings last: Kvantum takes the theme once both files are there
    if (!QDir().mkpath(darkDir) || !writeFile(darkSvgPath, svg.toUtf8()) || !writeFile(darkKvconfig, kvconfig.toUtf8()))
    {
        LOG_WARN("Could not write the dark Kvantum theme to " + darkDir);
        return false;
    }
    LOG_INFO(QString("Made the dark Kvantum theme %1 from %2 in %3 ms").arg(dark, sourceDir).arg(timer.elapsed()));
    return true;
}
