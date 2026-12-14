#ifndef THEME_H
#define THEME_H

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

#include <QColor>
#include <QPalette>
#include <QString>
#include <QStringList>

class QAbstractButton;

// Application-wide GUI themes: color schemes for the one style all controls
// share (see modernstyle.h).
// Themes are identified by their index in names(); the options file stores key(),
// which stays stable if the list is reordered.
namespace Theme
{
    const int Default = 0;  // Dark

    int count();
    QStringList names();        // display names, in combo box order
    QString key(int id);        // stable identifier without spaces, e.g. "catppuccin-mocha"
    int fromKey(const QString& key);    // Default if unknown

    // Applies the theme to the whole application. Out-of-range ids use Default.
    void apply(int id);

    // Everything that paints itself takes its colors from here.
    struct Colors
    {
        QColor window;          // panels, dialogs
        QColor card;            // groups of controls on a panel
        QColor popup;           // menus, tooltips
        QColor field;           // text fields, lists, plots
        QColor text;
        QColor muted;           // captions, inactive tabs, arrows
        QColor disabled;
        QColor button;
        QColor hover;
        QColor pressed;
        QColor border;
        QColor borderStrong;    // hovered fields, check boxes
        QColor accent;
        QColor accentText;
        QColor selection;       // selected rows
    };
    Colors colors(const QPalette& palette);
    QColor mix(const QColor& a, const QColor& b, float t);

    // Turns a button into a color swatch that shows the given color.
    void setSwatch(QAbstractButton* button, const QColor& color);
}

#endif // THEME_H
