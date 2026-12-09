/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include "theme.h"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace
{
struct ThemeDef
{
    const char* key;
    const char* name;
    bool dark;
    // Colors as 0xRRGGBB:
    unsigned window;        // panels, dialogs
    unsigned base;          // text fields, lists, plot background
    unsigned alternateBase; // alternating list rows
    unsigned text;
    unsigned button;
    unsigned highlight;     // selection and accent
    unsigned highlightedText;
};

// Color values follow each scheme's published palette, mapped onto Qt's palette roles.
const ThemeDef themes[] = {
    { "dark",                 "Dark",                 true,  0x2d2d30, 0x1e1e1e, 0x262628, 0xe6e6e6, 0x3a3a3d, 0x3d8ee6, 0xffffff },
    { "light",                "Light",                false, 0xf0f0f0, 0xffffff, 0xf5f5f5, 0x1e1e1e, 0xe6e6e6, 0x2f6fd6, 0xffffff },
    { "midnight",             "Midnight",             true,  0x1b2233, 0x141a28, 0x1a2133, 0xdce6f5, 0x26304a, 0x2fb5d6, 0x0b101a },
    { "graphite",             "Graphite",             true,  0x232323, 0x191919, 0x202020, 0xe8e8e8, 0x303030, 0xe8862a, 0x111111 },
    { "gruvbox-dark",         "Gruvbox Dark",         true,  0x282828, 0x1d2021, 0x32302f, 0xebdbb2, 0x3c3836, 0xd79921, 0x282828 },
    { "gruvbox-light",        "Gruvbox Light",        false, 0xf2e5bc, 0xfbf1c7, 0xf9f5d7, 0x3c3836, 0xebdbb2, 0x076678, 0xfbf1c7 },
    { "catppuccin-mocha",     "Catppuccin Mocha",     true,  0x1e1e2e, 0x181825, 0x232334, 0xcdd6f4, 0x313244, 0xcba6f7, 0x11111b },
    { "catppuccin-macchiato", "Catppuccin Macchiato", true,  0x24273a, 0x1e2030, 0x292c3f, 0xcad3f5, 0x363a4f, 0xc6a0f6, 0x181926 },
    { "catppuccin-frappe",    "Catppuccin Frappé", true, 0x303446, 0x292c3c, 0x34384b, 0xc6d0f5, 0x414559, 0xca9ee6, 0x232634 },
    { "catppuccin-latte",     "Catppuccin Latte",     false, 0xe6e9ef, 0xeff1f5, 0xdce0e8, 0x4c4f69, 0xccd0da, 0x8839ef, 0xeff1f5 },
    { "nord",                 "Nord",                 true,  0x2e3440, 0x272c36, 0x323844, 0xe5e9f0, 0x3b4252, 0x88c0d0, 0x2e3440 },
    { "dracula",              "Dracula",              true,  0x282a36, 0x21222c, 0x2c2e3b, 0xf8f8f2, 0x44475a, 0xbd93f9, 0x282a36 },
    { "tokyo-night",          "Tokyo Night",          true,  0x1a1b26, 0x16161e, 0x1f2030, 0xc0caf5, 0x292e42, 0x7aa2f7, 0x1a1b26 },
    { "one-dark",             "One Dark",             true,  0x282c34, 0x21252b, 0x2c313a, 0xabb2bf, 0x3e4451, 0x61afef, 0x282c34 },
    { "solarized-dark",       "Solarized Dark",       true,  0x073642, 0x002b36, 0x03303c, 0x93a1a1, 0x0d4a58, 0x268bd2, 0xfdf6e3 },
    { "solarized-light",      "Solarized Light",      false, 0xeee8d5, 0xfdf6e3, 0xf5efdc, 0x586e75, 0xe4ddc8, 0x268bd2, 0xfdf6e3 },
    { "rose-pine",            "Rosé Pine",       true,  0x1f1d2e, 0x191724, 0x211f32, 0xe0def4, 0x26233a, 0xc4a7e7, 0x191724 },
    { "everforest",           "Everforest",           true,  0x2d353b, 0x232a2e, 0x313b40, 0xd3c6aa, 0x3d484d, 0xa7c080, 0x2d353b },
    { "kanagawa",             "Kanagawa",             true,  0x1f1f28, 0x16161d, 0x23232f, 0xdcd7ba, 0x2a2a37, 0x7e9cd8, 0x1f1f28 },
};
const int themeCount = int(sizeof(themes) / sizeof(themes[0]));

QColor rgb(unsigned value)
{
    return QColor((value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff);
}

QColor mix(const QColor& a, const QColor& b, float t)
{
    return QColor::fromRgbF(a.redF()   + (b.redF()   - a.redF())   * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF()  + (b.blueF()  - a.blueF())  * t);
}

QPalette makePalette(const ThemeDef& t)
{
    const QColor window = rgb(t.window);
    const QColor base = rgb(t.base);
    const QColor text = rgb(t.text);
    const QColor button = rgb(t.button);
    const QColor highlight = rgb(t.highlight);
    const QColor disabledText = mix(window, text, 0.45f);

    QPalette p;
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, rgb(t.alternateBase));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, disabledText);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(0xff, 0x55, 0x55));
    p.setColor(QPalette::ToolTipBase, button);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Highlight, highlight);
    p.setColor(QPalette::HighlightedText, rgb(t.highlightedText));
    p.setColor(QPalette::Link, highlight);
    p.setColor(QPalette::LinkVisited, mix(highlight, text, 0.3f));
    p.setColor(QPalette::Accent, highlight);

    // Bevel colors used by Fusion for frames, splitters and sliders.
    p.setColor(QPalette::Light, button.lighter(t.dark ? 130 : 115));
    p.setColor(QPalette::Midlight, button.lighter(t.dark ? 115 : 107));
    p.setColor(QPalette::Mid, button.darker(t.dark ? 120 : 125));
    p.setColor(QPalette::Dark, button.darker(t.dark ? 150 : 160));
    p.setColor(QPalette::Shadow, QColor(0, 0, 0, t.dark ? 200 : 120));

    p.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Highlight, mix(window, highlight, 0.4f));
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Base, window);
    return p;
}

int& currentTheme()
{
    static int id = -1;
    return id;
}
}

int Theme::count()
{
    return themeCount;
}

QStringList Theme::names()
{
    QStringList list;
    for(const ThemeDef& t : themes) list.append(QString::fromUtf8(t.name));
    return list;
}

QString Theme::key(int id)
{
    if(id < 0 || id >= themeCount) id = Default;
    return QString::fromLatin1(themes[id].key);
}

int Theme::fromKey(const QString& key)
{
    for(int i = 0; i < themeCount; ++i)
    {
        if(key == QLatin1String(themes[i].key)) return i;
    }
    return Default;
}

void Theme::apply(int id)
{
    if(id < 0 || id >= themeCount) id = Default;
    if(id == currentTheme()) return;
    currentTheme() = id;

    const ThemeDef& t = themes[id];
    if(QApplication::style()->name().compare("fusion", Qt::CaseInsensitive) != 0)
    {
        QApplication::setStyle(QStyleFactory::create("Fusion"));
    }
    // Also switches native window decorations (title bars) to match.
    QGuiApplication::styleHints()->setColorScheme(t.dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    QApplication::setPalette(makePalette(t));
}
