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

#include "icons.h"

#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStringList>

namespace
{
// Shapes on a 24x24 grid, in the order of Icons::Id. Commands, separated by
// spaces: M x y move, L x y line, C x1 y1 x2 y2 x y curve, Z close,
// O cx cy r circle.
const char* const shapes[] = {
    /* New        */ "M 14 3 L 6 3 L 6 21 L 18 21 L 18 7 Z M 14 3 L 14 7 L 18 7 M 12 11 L 12 17 M 9 14 L 15 14",
    /* Open       */ "M 3 19 L 3 5 L 9 5 L 11 8 L 20 8 L 20 11 M 3 19 L 6 11 L 22 11 L 19 19 Z",
    /* Save       */ "M 4 4 L 16 4 L 20 8 L 20 20 L 4 20 Z M 8 4 L 8 9 L 15 9 L 15 4 M 7 20 L 7 13 L 17 13 L 17 20",
    /* SaveAs     */ "M 11 20 L 4 20 L 4 4 L 15 4 L 19 8 L 19 10 M 8 4 L 8 9 L 14 9 L 14 4 M 13 21 L 14 17.5 L 20 11.5 L 22.5 14 L 16.5 20 Z",
    /* Undo       */ "M 8 5 L 4 9 L 8 13 M 4 9 L 14 9 C 22 9 22 19 14 19 L 9 19",
    /* Redo       */ "M 16 5 L 20 9 L 16 13 M 20 9 L 10 9 C 2 9 2 19 10 19 L 15 19",
    /* Export     */ "M 12 15 L 12 3 M 7.5 7.5 L 12 3 L 16.5 7.5 M 4 14 L 4 20 L 20 20 L 20 14",
    /* Model      */ "M 12 3 L 20 7.5 L 20 16.5 L 12 21 L 4 16.5 L 4 7.5 Z M 4 7.5 L 12 12 L 20 7.5 M 12 12 L 12 21",
    /* Options    */ "M 3 6 L 12 6 M 18 6 L 21 6 O 15 6 2.5 M 3 12 L 5 12 M 11 12 L 21 12 O 8 12 2.5 M 3 18 L 11 18 M 17 18 L 21 18 O 14 18 2.5",
    /* Convert    */ "M 4 8 L 20 8 M 16 4 L 20 8 L 16 12 M 20 16 L 4 16 M 8 12 L 4 16 L 8 20",
    /* Quit       */ "M 14 4 L 5 4 L 5 20 L 14 20 M 10 12 L 21 12 M 17 8 L 21 12 L 17 16",
    /* Add        */ "M 12 5 L 12 19 M 5 12 L 19 12",
    /* Delete     */ "M 4 7 L 20 7 M 9 7 L 9 4 L 15 4 L 15 7 M 6 7 L 7 20 L 17 20 L 18 7 M 10 11 L 10 16 M 14 11 L 14 16",
    /* Edit       */ "M 4 20 L 5 15.5 L 16 4.5 L 19.5 8 L 8.5 19 Z M 13.5 7 L 17 10.5",
    /* Properties */ "M 4 5 L 7 5 M 11 5 L 20 5 M 4 12 L 7 12 M 11 12 L 20 12 M 4 19 L 7 19 M 11 19 L 20 19",
    /* Smooth     */ "M 3 15 C 6 15 6 6 10 6 C 14 6 13 18 17 18 C 19 18 20 16 20.5 14",
    /* Browse     */ "M 4 5 L 20 5 L 20 19 L 4 19 Z M 4 16 L 9 11 L 13 15 L 16 12 L 20 16 O 15 9 1.3",
};

QPainterPath parse(const char* shape)
{
    const QStringList tokens = QString::fromLatin1(shape).split(QLatin1Char(' '));
    QPainterPath path;
    int i = 0;
    const auto number = [&]() { return i < tokens.size() ? tokens[i++].toDouble() : 0.; };
    const auto point = [&]() { const qreal x = number(); const qreal y = number(); return QPointF(x, y); };
    while(i < tokens.size()) {
        const QString command = tokens[i++];
        if(command == "M") path.moveTo(point());
        else if(command == "L") path.lineTo(point());
        else if(command == "C") { const QPointF a = point(), b = point(), end = point(); path.cubicTo(a, b, end); }
        else if(command == "O") { const QPointF center = point(); const qreal r = number(); path.addEllipse(center, r, r); }
        else if(command == "Z") path.closeSubpath();
    }
    return path;
}

class LineIconEngine : public QIconEngine
{
public:
    explicit LineIconEngine(Icons::Id id) : id(id), path(parse(shapes[id])) {}

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override
    {
        const QPalette palette = QGuiApplication::palette();
        const QColor color = palette.color(mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                                           QPalette::ButtonText);
        const qreal size = qMin(rect.width(), rect.height());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(QRectF(rect).center() - QPointF(size/2, size/2));
        painter->scale(size/24., size/24.);
        painter->setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
        painter->restore();
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pixmap;
    }

    QIconEngine* clone() const override { return new LineIconEngine(id); }

private:
    Icons::Id id;
    QPainterPath path;
};
}

QIcon Icons::get(Id id)
{
    return QIcon(new LineIconEngine(id));
}

QIcon Icons::dot(const QColor& color)
{
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(12, 12, 40, 40));
    return QIcon(pixmap);
}
