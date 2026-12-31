#include "robomongo/gui/widgets/explorer/ExplorerItemDelegate.h"

#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionViewItem>

#include "robomongo/core/Enums.h"
#include "robomongo/gui/GuiRegistry.h"

namespace
{
    bool isReadOnly(Robomongo::ServerRole role)
    {
        return role == Robomongo::ServerRole::Secondary
            || role == Robomongo::ServerRole::Arbiter;
    }
}

namespace Robomongo
{
    ExplorerItemDelegate::ExplorerItemDelegate(QObject *parent)
        : QStyledItemDelegate(parent)
    {
    }

    void ExplorerItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                                     const QModelIndex &index) const
    {
        QVariant const roleData = index.data(ServerRoleRole);
        if (!roleData.isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        ServerRole const role = static_cast<ServerRole>(roleData.toInt());
        if (!isReadOnly(role)) {
            // Writable connections keep their original appearance.
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);

        // Keep the system highlight colours when the row is selected.
        if (!(opt.state & QStyle::State_Selected)) {
            QColor const color(0xC7, 0x77, 0x00);
            opt.palette.setColor(QPalette::Text, color);
            opt.palette.setColor(QPalette::WindowText, color);
        }

        QStyledItemDelegate::paint(painter, opt, index);

        QIcon const icon = GuiRegistry::instance().readOnlyIcon();
        if (icon.isNull())
            return;

        QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
        QRect const textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);

        int const textWidth = opt.fontMetrics.horizontalAdvance(opt.text);
        int const iconSize = 16;
        int const gap = 4;
        int x = textRect.left() + textWidth + gap;
        int const y = opt.rect.top() + (opt.rect.height() - iconSize) / 2;

        // Keep the badge inside the row when the connection name is very long.
        int const maxRight = opt.rect.right() - 4;
        if (x + iconSize > maxRight)
            x = maxRight - iconSize;
        if (x < textRect.left())
            x = textRect.left();

        icon.paint(painter, QRect(x, y, iconSize, iconSize));
    }
}
