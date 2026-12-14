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

#include "modernstyle.h"
#include "theme.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QSlider>
#include <QStyleFactory>
#include <QStyleOption>
#include <QStyledItemDelegate>
#include <QTabBar>
#include <QToolBar>

namespace
{
const int ControlHeight = 28;       // buttons, fields, menu entries
const int RowHeight = 26;           // list rows
const int FieldPadding = 8;         // text inset of fields
const int SpinButtonWidth = 18;
const int ComboArrowWidth = 24;
const int MenuIconColumn = 30;
const qreal Radius = 5.;
const qreal CardRadius = 8.;

bool isOn(const QStyleOption* o, QStyle::StateFlag flag)
{
    return o->state & flag;
}

QString roleOf(const QWidget* widget)
{
    return widget ? widget->property("role").toString() : QString();
}

void drawPanel(QPainter* p, const QRectF& rect, const QColor& fill, const QColor& stroke, qreal radius = Radius)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(stroke.isValid() ? QPen(stroke, 1) : QPen(Qt::NoPen));
    p->setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
    const QRectF r = stroke.isValid() ? rect.adjusted(0.5, 0.5, -0.5, -0.5) : rect;
    p->drawRoundedRect(r, radius, radius);
    p->restore();
}

enum Direction { Up, Down, Left, Right };

void drawChevron(QPainter* p, const QRectF& rect, Direction direction, const QColor& color, qreal size = 3.5)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->translate(rect.center());
    p->rotate(direction == Down ? 0 : direction == Up ? 180 : direction == Left ? 90 : -90);
    const QPointF points[3] = { { -size, -size/2 }, { 0, size/2 }, { size, -size/2 } };
    p->drawPolyline(points, 3);
    p->restore();
}

void drawCheckMark(QPainter* p, const QRectF& rect, const QColor& color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal s = qMin(rect.width(), rect.height());
    const QPointF o = rect.center() - QPointF(s/2, s/2);
    const QPointF points[3] = { o + QPointF(0.24*s, 0.52*s), o + QPointF(0.43*s, 0.70*s), o + QPointF(0.77*s, 0.32*s) };
    p->drawPolyline(points, 3);
    p->restore();
}

void drawFieldPanel(QPainter* p, const QStyleOption* o, const Theme::Colors& c)
{
    const bool enabled = isOn(o, QStyle::State_Enabled);
    const bool focus = isOn(o, QStyle::State_HasFocus);
    const bool hover = isOn(o, QStyle::State_MouseOver);
    drawPanel(p, o->rect, enabled ? c.field : c.window,
              !enabled ? Theme::mix(c.window, c.border, 0.6f) : focus ? c.accent : hover ? c.borderStrong : c.border);
}

// Same rows as every other list; the default one ignores the style's row
// height. Keeps QComboBox::insertSeparator() working.
class ComboDelegate : public QStyledItemDelegate
{
public:
    explicit ComboDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

    static bool isSeparator(const QModelIndex& index)
    {
        return index.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator");
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if(!isSeparator(index)) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        const int y = option.rect.center().y();
        painter->setPen(Theme::colors(option.palette).border);
        painter->drawLine(option.rect.left() + 8, y, option.rect.right() - 8, y);
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if(isSeparator(index)) return QSize(1, 9);
        return QStyledItemDelegate::sizeHint(option, index);
    }
};
}

ModernStyle::ModernStyle() : QProxyStyle(QStyleFactory::create("Fusion"))
{
}

void ModernStyle::polish(QWidget* widget)
{
    QProxyStyle::polish(widget);

    if(qobject_cast<QAbstractButton*>(widget) || qobject_cast<QComboBox*>(widget)
       || qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QLineEdit*>(widget)
       || qobject_cast<QScrollBar*>(widget) || qobject_cast<QSlider*>(widget)
       || qobject_cast<QTabBar*>(widget) || widget->inherits("QSplitterHandle")) {
        widget->setAttribute(Qt::WA_Hover);
    }

    if(QComboBox* box = qobject_cast<QComboBox*>(widget)) {
        if(box->itemDelegate()->inherits("QComboBoxDelegate")) box->setItemDelegate(new ComboDelegate(box));
    }
    if(QHeaderView* header = qobject_cast<QHeaderView*>(widget)) {
        header->setHighlightSections(false);
        header->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if(QLabel* label = qobject_cast<QLabel*>(widget)) {
        const QString role = roleOf(label);
        if(role.isEmpty()) return;
        QFont font = QApplication::font(label);
        if(role == "title") {
            font.setWeight(QFont::DemiBold);
        } else if(role == "caption") {
            font.setPointSizeF(font.pointSizeF()*0.92);
            label->setForegroundRole(QPalette::PlaceholderText);
        } else if(role == "value") {
            font.setWeight(QFont::DemiBold);
            font.setFeature("tnum", 1);     // equally wide digits, so values do not jitter
        } else if(role == "warning") {
            label->setForegroundRole(QPalette::BrightText);
        }
        label->setFont(font);
    }
}

int ModernStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const
{
    switch(metric) {
    case PM_DefaultFrameWidth:
        // Wide enough that the rows of a list stay clear of its round corners.
        if(qobject_cast<const QAbstractItemView*>(widget)) return 3;
        return 1;
    case PM_ButtonMargin: return 20;
    case PM_ButtonDefaultIndicator:
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical: return 0;
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight: return 16;
    case PM_CheckBoxLabelSpacing: return 8;
    case PM_ScrollBarExtent: return 12;
    case PM_ScrollBarSliderMin: return 28;
    case PM_SliderThickness:
    case PM_SliderControlThickness:
    case PM_SliderLength: return 16;
    case PM_SplitterWidth: return 7;
    case PM_SmallIconSize:
    case PM_ButtonIconSize: return 16;
    case PM_ToolBarIconSize: return 18;
    case PM_ToolBarItemSpacing: return 2;
    case PM_ToolBarItemMargin: return 5;
    case PM_ToolBarFrameWidth: return 0;
    case PM_ToolBarSeparatorExtent: return 13;
    case PM_MenuPanelWidth: return 1;
    case PM_MenuHMargin:
    case PM_MenuVMargin: return 4;
    case PM_MenuBarPanelWidth: return 0;
    case PM_MenuBarHMargin: return 4;
    case PM_MenuBarVMargin: return 3;
    case PM_MenuBarItemSpacing: return 2;
    case PM_TabBarTabHSpace: return 26;
    case PM_TabBarTabVSpace: return 14;
    case PM_TabBarTabOverlap:
    case PM_TabBarBaseOverlap:
    case PM_TabBarTabShiftHorizontal:
    case PM_TabBarTabShiftVertical: return 0;
    case PM_TabCloseIndicatorWidth:
    case PM_TabCloseIndicatorHeight: return 16;
    case PM_HeaderMargin: return 6;
    case PM_TreeViewIndentation: return 18;
    default: return QProxyStyle::pixelMetric(metric, option, widget);
    }
}

int ModernStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                           QStyleHintReturn* returnData) const
{
    switch(hint) {
    case SH_EtchDisabledText: return 0;
    case SH_ComboBox_Popup: return 0;   // a list below the box instead of a menu over it
    case SH_ItemView_ShowDecorationSelected: return 1;
    case SH_UnderlineShortcut: return 0;
    default: return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
}

QSize ModernStyle::sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                                    const QWidget* widget) const
{
    QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
    switch(type) {
    case CT_PushButton:
        if(widget && widget->property("swatch").isValid()) return QSize(48, ControlHeight);
        s = QSize(qMax(size.width() + 22, 64), ControlHeight);
        break;
    case CT_LineEdit:
        s.setHeight(qMax(s.height(), ControlHeight));
        break;
    case CT_SpinBox:
        s = QSize(size.width() + FieldPadding + SpinButtonWidth + 4, qMax(size.height(), ControlHeight));
        break;
    case CT_ComboBox:
        s = QSize(size.width() + FieldPadding + ComboArrowWidth + 4, qMax(size.height(), ControlHeight));
        break;
    case CT_ItemViewItem:
        s.setHeight(qMax(s.height(), RowHeight));
        break;
    case CT_HeaderSection:
        s.setHeight(ControlHeight);
        break;
    case CT_ToolButton:
        s = QSize(qMax(size.width() + 12, 30), qMax(size.height() + 8, 30));
        break;
    case CT_MenuBarItem:
        s = QSize(size.width() + 18, size.height() + 8);
        break;
    case CT_MenuItem:
        if(const QStyleOptionMenuItem* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option)) {
            if(item->menuItemType == QStyleOptionMenuItem::Separator) return QSize(10, 9);
            s = QSize(size.width() + MenuIconColumn + 28, ControlHeight);
            if(item->text.contains(QLatin1Char('\t'))) s.rwidth() += 16;
        }
        break;
    default:
        break;
    }
    return s;
}

QRect ModernStyle::subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const
{
    QRect r = QProxyStyle::subElementRect(element, option, widget);
    if(element == SE_LineEditContents && widget
       && !qobject_cast<const QAbstractSpinBox*>(widget->parentWidget())
       && !qobject_cast<const QComboBox*>(widget->parentWidget())) {
        r.adjust(FieldPadding - 4, 0, 4 - FieldPadding, 0);
    }
    return r;
}

QRect ModernStyle::subControlRect(ComplexControl control, const QStyleOptionComplex* option, SubControl subControl,
                                  const QWidget* widget) const
{
    const QRect r = option->rect;

    if(control == CC_SpinBox) {
        const QStyleOptionSpinBox* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
        const int buttons = spin && spin->buttonSymbols == QAbstractSpinBox::NoButtons ? 0 : SpinButtonWidth;
        const int half = r.height()/2;
        QRect sub = r;
        switch(subControl) {
        case SC_SpinBoxUp:
            sub = QRect(r.right() - buttons, r.top() + 1, buttons, half - 1);
            break;
        case SC_SpinBoxDown:
            sub = QRect(r.right() - buttons, r.top() + half, buttons, r.height() - half - 1);
            break;
        case SC_SpinBoxEditField:
            sub = r.adjusted(FieldPadding - 2, 1, -buttons - 1, -1);
            break;
        default:
            break;
        }
        return visualRect(option->direction, r, sub);
    }

    if(control == CC_ComboBox && subControl != SC_ComboBoxListBoxPopup) {
        QRect sub = r;
        if(subControl == SC_ComboBoxArrow) sub = QRect(r.right() - ComboArrowWidth, r.top(), ComboArrowWidth, r.height());
        if(subControl == SC_ComboBoxEditField) sub = r.adjusted(FieldPadding, 1, -ComboArrowWidth, -1);
        return visualRect(option->direction, r, sub);
    }

    if(control == CC_ScrollBar) {
        const QStyleOptionSlider* bar = qstyleoption_cast<const QStyleOptionSlider*>(option);
        if(!bar) return QRect();
        const bool horizontal = bar->orientation == Qt::Horizontal;
        const int length = horizontal ? r.width() : r.height();
        int slider = length;
        if(bar->maximum != bar->minimum) {
            const qint64 range = qint64(bar->maximum) - bar->minimum;
            slider = int(qint64(bar->pageStep)*length/(range + bar->pageStep));
            slider = qBound(qMin(proxy()->pixelMetric(PM_ScrollBarSliderMin, bar, widget), length), slider, length);
        }
        const int start = sliderPositionFromValue(bar->minimum, bar->maximum, bar->sliderPosition,
                                                  length - slider, bar->upsideDown);
        int from = 0, to = 0;
        switch(subControl) {
        case SC_ScrollBarGroove: to = length; break;
        case SC_ScrollBarSlider: from = start; to = start + slider; break;
        case SC_ScrollBarSubPage: to = start; break;
        case SC_ScrollBarAddPage: from = start + slider; to = length; break;
        default: return QRect();    // no arrow buttons
        }
        const QRect sub = horizontal ? QRect(r.left() + from, r.top(), to - from, r.height())
                                     : QRect(r.left(), r.top() + from, r.width(), to - from);
        return visualRect(option->direction, r, sub);
    }

    return QProxyStyle::subControlRect(control, option, subControl, widget);
}

void ModernStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* p,
                                const QWidget* widget) const
{
    const Theme::Colors c = Theme::colors(option->palette);
    const QRect r = option->rect;
    const bool enabled = isOn(option, State_Enabled);
    const bool hover = enabled && isOn(option, State_MouseOver);
    const bool down = isOn(option, State_Sunken);

    switch(element) {
    case PE_PanelButtonCommand: {
        const QVariant swatch = widget ? widget->property("swatch") : QVariant();
        if(swatch.isValid()) {
            // The color as it looks on a graph; the left third without its transparency.
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            QPainterPath shape;
            shape.addRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), Radius, Radius);
            p->setClipPath(shape);
            p->fillRect(r, c.field);
            QColor color = swatch.value<QColor>();
            p->fillRect(r, color);
            color.setAlpha(255);
            p->fillRect(QRect(r.left(), r.top(), r.width()/3, r.height()), color);
            p->restore();
            drawPanel(p, r, QColor(), isOn(option, State_HasFocus) ? c.accent : hover ? c.text : c.borderStrong);
            return;
        }
        const QStyleOptionButton* button = qstyleoption_cast<const QStyleOptionButton*>(option);
        const bool primary = enabled && button && (button->features & QStyleOptionButton::DefaultButton);
        if(primary) {
            drawPanel(p, r, down ? c.accent.darker(115) : hover ? c.accent.lighter(110) : c.accent, QColor());
        } else if(!enabled) {
            drawPanel(p, r, c.window, Theme::mix(c.window, c.border, 0.6f));
        } else {
            drawPanel(p, r, down || isOn(option, State_On) ? c.pressed : hover ? c.hover : c.button, c.border);
        }
        return;
    }

    case PE_PanelButtonBevel:
    case PE_PanelButtonTool:
        if(isOn(option, State_On)) {
            drawPanel(p, r, Theme::mix(c.window, c.accent, 0.25f), QColor());
        } else if(enabled && (down || hover)) {
            drawPanel(p, r, down ? c.pressed : c.hover, QColor());
        }
        return;

    case PE_PanelLineEdit: {
        const QWidget* parent = widget ? widget->parentWidget() : nullptr;
        if(qobject_cast<const QAbstractSpinBox*>(parent) || qobject_cast<const QComboBox*>(parent)) return;
        const QStyleOptionFrame* frame = qstyleoption_cast<const QStyleOptionFrame*>(option);
        if(frame && frame->lineWidth <= 0) {    // editor inside a list
            p->fillRect(r, c.field);
            return;
        }
        drawFieldPanel(p, option, c);
        return;
    }
    case PE_FrameLineEdit:
        return;

    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {
        const bool on = isOn(option, State_On);
        const bool partial = isOn(option, State_NoChange);
        QRectF box(0, 0, 16, 16);
        box.moveCenter(QRectF(r).center());
        const QColor accent = enabled ? c.accent : c.borderStrong;
        if(on || partial) drawPanel(p, box, hover ? accent.lighter(110) : accent, QColor(), 4);
        else drawPanel(p, box, enabled ? c.field : c.window, hover ? c.accent : c.borderStrong, 4);
        // Not from the option: drawControl() changes this color for list rows.
        const QColor mark = QApplication::palette().color(QPalette::Active, QPalette::HighlightedText);
        if(on) drawCheckMark(p, box, mark);
        if(partial) drawPanel(p, QRectF(box.left() + 4, box.center().y() - 1, 8, 2), mark, QColor(), 1);
        return;
    }

    case PE_IndicatorRadioButton: {
        QRectF box(0, 0, 16, 16);
        box.moveCenter(QRectF(r).center());
        const bool on = isOn(option, State_On);
        drawPanel(p, box, on ? c.accent : c.field, on ? QColor() : c.borderStrong, 8);
        if(on) drawPanel(p, box.adjusted(5, 5, -5, -5), c.accentText, QColor(), 3);
        return;
    }

    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight:
    case PE_IndicatorSpinUp:
    case PE_IndicatorSpinDown: {
        const Direction direction = element == PE_IndicatorArrowUp || element == PE_IndicatorSpinUp ? Up
                                  : element == PE_IndicatorArrowLeft ? Left
                                  : element == PE_IndicatorArrowRight ? Right : Down;
        drawChevron(p, r, direction, enabled ? c.text : c.disabled);
        return;
    }

    case PE_IndicatorBranch:
        if(isOn(option, State_Children)) drawChevron(p, r, isOn(option, State_Open) ? Down : Right, c.muted);
        return;

    case PE_IndicatorTabClose: {
        if(down || hover) drawPanel(p, r, c.pressed, QColor(), 4);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(hover ? c.text : c.muted, 1.4, Qt::SolidLine, Qt::RoundCap));
        const QPointF m = QRectF(r).center();
        p->drawLine(m + QPointF(-3, -3), m + QPointF(3, 3));
        p->drawLine(m + QPointF(-3, 3), m + QPointF(3, -3));
        p->restore();
        return;
    }

    case PE_IndicatorToolBarSeparator: {
        const QPoint m = r.center();
        p->setPen(c.border);
        if(isOn(option, State_Horizontal)) p->drawLine(m.x(), r.top() + 6, m.x(), r.bottom() - 6);
        else p->drawLine(r.left() + 6, m.y(), r.right() - 6, m.y());
        return;
    }

    case PE_PanelItemViewRow: {
        const QStyleOptionViewItem* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        if(item && (item->features & QStyleOptionViewItem::Alternate)) {
            p->fillRect(r, option->palette.brush(QPalette::AlternateBase));
        }
        return;
    }
    case PE_PanelItemViewItem: {
        const QStyleOptionViewItem* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        if(item && item->backgroundBrush.style() != Qt::NoBrush) p->fillRect(r, item->backgroundBrush);
        if(isOn(option, State_Selected)) p->fillRect(r, c.selection);
        else if(hover) p->fillRect(r, Theme::mix(c.field, c.text, 0.05f));
        return;
    }

    case PE_Frame:
        if(qobject_cast<const QAbstractItemView*>(widget)) drawPanel(p, r, c.field, c.border, Radius + 1);
        else if(roleOf(widget) == "card") drawPanel(p, r, c.card, c.border, CardRadius);
        else drawPanel(p, r, QColor(), c.border, 0);
        return;

    case PE_FrameFocusRect:
        if((option->state & State_KeyboardFocusChange) && qobject_cast<const QAbstractButton*>(widget)) {
            drawPanel(p, r, QColor(), c.accent);
        }
        return;

    case PE_FrameTabWidget:
    case PE_PanelStatusBar:
    case PE_FrameStatusBarItem:
    case PE_PanelMenuBar:
        return;
    case PE_FrameTabBarBase:
        p->setPen(c.border);
        p->drawLine(r.bottomLeft(), r.bottomRight());
        return;

    case PE_PanelMenu:
        p->fillRect(r, c.popup);
        return;
    case PE_FrameMenu:
        p->setPen(c.borderStrong);
        p->setBrush(Qt::NoBrush);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        return;
    case PE_PanelTipLabel:
        p->setPen(c.borderStrong);
        p->setBrush(c.popup);
        p->drawRect(r.adjusted(0, 0, -1, -1));
        return;

    default:
        QProxyStyle::drawPrimitive(element, option, p, widget);
    }
}

void ModernStyle::drawMenuItem(const QStyleOption* option, QPainter* p, const QWidget* widget) const
{
    const QStyleOptionMenuItem* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
    if(!item) return;
    const Theme::Colors c = Theme::colors(option->palette);
    const QRect r = option->rect;

    p->fillRect(r, c.popup);
    if(item->menuItemType == QStyleOptionMenuItem::Separator) {
        p->setPen(c.border);
        p->drawLine(r.left() + 6, r.center().y(), r.right() - 6, r.center().y());
        return;
    }

    const bool enabled = isOn(option, State_Enabled);
    if(enabled && isOn(option, State_Selected)) drawPanel(p, r, c.selection, QColor());

    const QRect iconRect = visualRect(option->direction, r, QRect(r.left() + 7, r.top(), 16, r.height()));
    if(item->checkType != QStyleOptionMenuItem::NotCheckable) {
        if(item->checked) drawCheckMark(p, iconRect, enabled ? c.accent : c.disabled);
    } else if(!item->icon.isNull()) {
        item->icon.paint(p, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }

    const int tab = item->text.indexOf(QLatin1Char('\t'));
    const QString label = tab < 0 ? item->text : item->text.left(tab);
    const QString shortcut = tab < 0 ? QString() : item->text.mid(tab + 1);
    const QRect textRect = r.adjusted(MenuIconColumn, 0, -14, 0);
    const int flags = Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextHideMnemonic;
    p->save();
    p->setFont(item->font);
    p->setPen(enabled ? c.text : c.disabled);
    p->drawText(visualRect(option->direction, r, textRect),
                int(visualAlignment(option->direction, Qt::AlignLeft)) | flags, label);
    if(!shortcut.isEmpty()) {
        p->setPen(enabled ? c.muted : c.disabled);
        p->drawText(visualRect(option->direction, r, textRect),
                    int(visualAlignment(option->direction, Qt::AlignRight)) | flags, shortcut);
    }
    p->restore();

    if(item->menuItemType == QStyleOptionMenuItem::SubMenu) {
        drawChevron(p, QRect(r.right() - 18, r.top(), 14, r.height()), Right, c.muted);
    }
    Q_UNUSED(widget);
}

void ModernStyle::drawControl(ControlElement element, const QStyleOption* option, QPainter* p,
                              const QWidget* widget) const
{
    const Theme::Colors c = Theme::colors(option->palette);
    const QRect r = option->rect;

    switch(element) {
    case CE_PushButtonLabel: {
        const QStyleOptionButton* button = qstyleoption_cast<const QStyleOptionButton*>(option);
        if(!button) break;
        if(widget && widget->property("swatch").isValid()) return;
        QStyleOptionButton copy = *button;
        if((button->features & QStyleOptionButton::DefaultButton) && isOn(option, State_Enabled)) {
            copy.palette.setColor(QPalette::ButtonText, c.accentText);
        }
        QProxyStyle::drawControl(element, &copy, p, widget);
        return;
    }

    case CE_ShapedFrame: {
        const QStyleOptionFrame* frame = qstyleoption_cast<const QStyleOptionFrame*>(option);
        if(!frame) break;
        if(roleOf(widget) == "bar") {
            p->setPen(c.border);
            p->drawLine(r.topLeft(), r.topRight());
            return;
        }
        if(frame->frameShape == QFrame::HLine || frame->frameShape == QFrame::VLine) {
            p->setPen(c.border);
            if(frame->frameShape == QFrame::HLine) p->drawLine(r.left(), r.center().y(), r.right(), r.center().y());
            else p->drawLine(r.center().x(), r.top(), r.center().x(), r.bottom());
            return;
        }
        if(frame->frameShape == QFrame::StyledPanel) {
            proxy()->drawPrimitive(PE_Frame, option, p, widget);
            return;
        }
        break;
    }

    case CE_TabBarTabShape: {
        const bool selected = isOn(option, State_Selected);
        if(!selected && isOn(option, State_MouseOver) && isOn(option, State_Enabled)) {
            drawPanel(p, r.adjusted(2, 4, -2, -5), c.hover, QColor());
        }
        if(selected) drawPanel(p, QRectF(r.left() + 8, r.bottom() - 1, r.width() - 16, 2), c.accent, QColor(), 1);
        return;
    }
    case CE_TabBarTabLabel: {
        const QStyleOptionTab* tab = qstyleoption_cast<const QStyleOptionTab*>(option);
        if(!tab) break;
        QStyleOptionTab copy(*tab);
        if(!isOn(option, State_Selected)) copy.palette.setColor(QPalette::WindowText, c.muted);
        QProxyStyle::drawControl(element, &copy, p, widget);
        return;
    }

    case CE_MenuItem:
        drawMenuItem(option, p, widget);
        return;
    case CE_MenuEmptyArea:
        p->fillRect(r, c.popup);
        return;
    case CE_MenuBarEmptyArea:
        p->fillRect(r, c.window);
        return;
    case CE_MenuBarItem: {
        const QStyleOptionMenuItem* item = qstyleoption_cast<const QStyleOptionMenuItem*>(option);
        if(!item) break;
        p->fillRect(r, c.window);
        const bool enabled = isOn(option, State_Enabled);
        if(enabled && isOn(option, State_Selected)) {
            drawPanel(p, r.adjusted(0, 1, 0, -1), isOn(option, State_Sunken) ? c.pressed : c.hover, QColor());
        }
        p->setPen(enabled ? c.text : c.disabled);
        p->drawText(r, Qt::AlignCenter | Qt::TextHideMnemonic | Qt::TextSingleLine, item->text);
        return;
    }

    case CE_ToolBar:
        p->fillRect(r, c.window);
        p->setPen(c.border);
        p->drawLine(r.bottomLeft(), r.bottomRight());
        return;

    case CE_HeaderSection:
    case CE_HeaderEmptyArea:
        p->fillRect(r, c.field);
        p->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), c.border);
        return;
    case CE_HeaderLabel: {
        const QStyleOptionHeader* header = qstyleoption_cast<const QStyleOptionHeader*>(option);
        if(!header) break;
        p->setPen(c.muted);
        p->drawText(r, int(header->textAlignment) | Qt::TextSingleLine,
                    option->fontMetrics.elidedText(header->text, Qt::ElideRight, r.width()));
        return;
    }

    case CE_Splitter: {
        const bool active = option->state & (State_MouseOver | State_Sunken);
        p->fillRect(r, c.window);
        // State_Horizontal: the handle of a horizontal splitter, so an upright line.
        p->setPen(QPen(active ? c.accent : c.border, active ? 2 : 1));
        if(isOn(option, State_Horizontal)) p->drawLine(r.center().x(), r.top(), r.center().x(), r.bottom());
        else p->drawLine(r.left(), r.center().y(), r.right(), r.center().y());
        return;
    }

    case CE_ItemViewItem: {
        const QStyleOptionViewItem* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        if(!item) break;
        // Selected rows are tinted, not filled with the accent: keep the text color.
        QStyleOptionViewItem copy(*item);
        for(QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive }) {
            copy.palette.setColor(group, QPalette::HighlightedText, option->palette.color(group, QPalette::Text));
        }
        QProxyStyle::drawControl(element, &copy, p, widget);
        return;
    }

    default:
        break;
    }
    QProxyStyle::drawControl(element, option, p, widget);
}

void ModernStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* p,
                                     const QWidget* widget) const
{
    const Theme::Colors c = Theme::colors(option->palette);
    const bool enabled = isOn(option, State_Enabled);

    switch(control) {
    case CC_SpinBox: {
        const QStyleOptionSpinBox* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
        if(!spin) break;
        drawFieldPanel(p, option, c);
        if(spin->buttonSymbols == QAbstractSpinBox::NoButtons) return;
        const struct { SubControl control; QAbstractSpinBox::StepEnabledFlag step; Direction direction; } buttons[] = {
            { SC_SpinBoxUp, QAbstractSpinBox::StepUpEnabled, Up },
            { SC_SpinBoxDown, QAbstractSpinBox::StepDownEnabled, Down }
        };
        for(const auto& button : buttons) {
            const QRect r = proxy()->subControlRect(control, option, button.control, widget);
            const bool usable = enabled && (spin->stepEnabled & button.step);
            const bool active = usable && (option->activeSubControls & button.control);
            if(active) {
                drawPanel(p, r.adjusted(1, 1, -1, 0), isOn(option, State_Sunken) ? c.pressed : c.hover, QColor(), 3);
            }
            drawChevron(p, r, button.direction, active ? c.text : usable ? c.muted : c.disabled, 2.8);
        }
        return;
    }

    case CC_ComboBox:
        drawFieldPanel(p, option, c);
        drawChevron(p, proxy()->subControlRect(control, option, SC_ComboBoxArrow, widget), Down,
                    enabled ? c.muted : c.disabled);
        return;

    case CC_ScrollBar: {
        const QStyleOptionSlider* bar = qstyleoption_cast<const QStyleOptionSlider*>(option);
        if(!bar) break;
        if(bar->maximum == bar->minimum) return;
        const QRectF r = proxy()->subControlRect(control, option, SC_ScrollBarSlider, widget);
        const bool active = option->state & (State_MouseOver | State_Sunken);
        const QRectF thumb = bar->orientation == Qt::Horizontal ? r.adjusted(2, 3, -2, -3) : r.adjusted(3, 2, -3, -2);
        drawPanel(p, thumb, Theme::mix(c.window, c.text, active ? 0.45f : 0.25f), QColor(), 3);
        return;
    }

    case CC_Slider: {
        const QStyleOptionSlider* slider = qstyleoption_cast<const QStyleOptionSlider*>(option);
        if(!slider || slider->orientation != Qt::Horizontal) break;
        const QRectF r = option->rect;
        const QPointF handle = QRectF(proxy()->subControlRect(control, option, SC_SliderHandle, widget)).center();
        const qreal y = r.center().y();
        drawPanel(p, QRectF(r.left(), y - 2, r.width(), 4), c.borderStrong, QColor(), 2);
        drawPanel(p, QRectF(r.left(), y - 2, handle.x() - r.left(), 4), enabled ? c.accent : c.disabled, QColor(), 2);
        const qreal radius = option->state & (State_MouseOver | State_Sunken) ? 7.5 : 6.5;
        drawPanel(p, QRectF(handle.x() - radius, y - radius, 2*radius, 2*radius),
                  enabled ? c.accent : c.disabled, c.window, radius);
        return;
    }

    default:
        break;
    }
    QProxyStyle::drawComplexControl(control, option, p, widget);
}
