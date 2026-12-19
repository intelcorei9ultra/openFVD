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

#include <QString>
#include <QStringList>

// Application-wide GUI themes, all drawn with the Fusion style and a custom palette.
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
}

#endif // THEME_H
