#include "robomongo/core/settings/ConnectionGroup.h"

#include <QUuid>

namespace Robomongo
{
    ConnectionGroup::ConnectionGroup(const QString &uuid, const QString &name,
                                     const QString &parentUuid, int order)
        : _uuid(uuid), _name(name), _parentUuid(parentUuid), _order(order)
    {
    }

    QVariantMap ConnectionGroup::toVariant() const
    {
        QVariantMap map;
        map.insert(QStringLiteral("uuid"), _uuid);
        map.insert(QStringLiteral("name"), _name);
        map.insert(QStringLiteral("parentUuid"), _parentUuid);
        map.insert(QStringLiteral("order"), _order);
        return map;
    }

    ConnectionGroup ConnectionGroup::fromVariant(const QVariantMap &map)
    {
        ConnectionGroup group;
        group.setUuid(map.value(QStringLiteral("uuid")).toString());
        group.setName(map.value(QStringLiteral("name")).toString());
        group.setParentUuid(map.value(QStringLiteral("parentUuid")).toString());
        group.setOrder(map.value(QStringLiteral("order")).toInt());

        if (group.uuid().isEmpty())
            group.setUuid(QUuid::createUuid().toString());

        return group;
    }
}
