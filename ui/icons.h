#ifndef ICONS_H
#define ICONS_H

/*
#    FVD++, an advanced coaster design tool for NoLimits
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

#include <QIcon>

// Line icons drawn from code: sharp at any scaling, always in the text color
// of the current theme, and nothing to ship with the installers.
namespace Icons
{
    enum Id { New, Open, Save, SaveAs, Undo, Redo, Export, Model, Options, Convert, Quit,
              Add, Delete, Edit, Properties, Smooth, Browse };

    QIcon get(Id id);

    // A filled dot, to show the color of a graph in a list.
    QIcon dot(const QColor& color);
}

#endif // ICONS_H
