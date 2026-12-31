#pragma once

#include <QString>
#include <QVariantMap>

namespace Robomongo
{
    /**
     * @brief A node of the connection tree shown in the connections dialog.
     *
     * Groups are identified by a stable uuid, so they can be renamed or moved
     * without touching the connections that live inside them.
     */
    class ConnectionGroup
    {
    public:
        ConnectionGroup() = default;
        ConnectionGroup(const QString &uuid, const QString &name,
                        const QString &parentUuid = QString(), int order = 0);

        QString uuid() const { return _uuid; }
        void setUuid(const QString &uuid) { _uuid = uuid; }

        QString name() const { return _name; }
        void setName(const QString &name) { _name = name; }

        QString parentUuid() const { return _parentUuid; }
        void setParentUuid(const QString &parentUuid) { _parentUuid = parentUuid; }

        int order() const { return _order; }
        void setOrder(int order) { _order = order; }

        bool isValid() const { return !_uuid.isEmpty(); }

        QVariantMap toVariant() const;
        static ConnectionGroup fromVariant(const QVariantMap &map);

    private:
        QString _uuid;
        QString _name;
        QString _parentUuid;
        int _order = 0;
    };
}
