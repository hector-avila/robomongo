#pragma once

#include <QStyledItemDelegate>

namespace Robomongo
{
    /**
     * @brief Paints the node role of server items: a green pencil when the node
     *        accepts writes and an amber lock when it is read-only.
     *
     * No text is added; the role is encoded as an icon and a text colour so the
     * explorer keeps its compact look.
     */
    class ExplorerItemDelegate : public QStyledItemDelegate
    {
        Q_OBJECT

    public:
        /**
         * @brief Item data role that stores the Robomongo::ServerRole value.
         */
        enum DataRole
        {
            ServerRoleRole = Qt::UserRole + 101
        };

        explicit ExplorerItemDelegate(QObject *parent = nullptr);

        void paint(QPainter *painter, const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override;
    };
}
