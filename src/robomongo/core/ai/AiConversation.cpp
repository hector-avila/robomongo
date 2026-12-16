#include "robomongo/core/ai/AiConversation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "robomongo/core/settings/SettingsManager.h"

namespace Robomongo
{
    namespace ai
    {
        namespace
        {
            constexpr int MaxNameLength = 60;

            /**
             * @brief Turns arbitrary text into a safe file name fragment.
             */
            QString sanitize(const QString &text)
            {
                if (text.trimmed().isEmpty())
                    return QStringLiteral("_");

                QString result = text.trimmed();
                result.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")),
                               QStringLiteral("_"));

                if (result.size() > MaxNameLength)
                    result = result.left(MaxNameLength);

                return result;
            }

            QJsonObject toJson(const ChatMessage &message)
            {
                QJsonObject object;
                object.insert(QStringLiteral("role"), message.role);
                object.insert(QStringLiteral("content"), message.content);

                if (!message.reasoning.isEmpty())
                    object.insert(QStringLiteral("reasoning"), message.reasoning);

                return object;
            }

            ChatMessage messageFromJson(const QJsonObject &object)
            {
                ChatMessage message;
                message.role = object.value(QStringLiteral("role")).toString();
                message.content = object.value(QStringLiteral("content")).toString();
                message.reasoning = object.value(QStringLiteral("reasoning")).toString();
                return message;
            }
        }

        QString ConversationInfo::namespaceName() const
        {
            if (database.isEmpty())
                return collection;

            if (collection.isEmpty())
                return database;

            return database + QLatin1Char('.') + collection;
        }

        ConversationStore::ConversationStore(const QString &baseDirectory)
            : _directory(baseDirectory.isEmpty()
                ? QDir(ConfigDir).filePath(QStringLiteral("conversations"))
                : baseDirectory)
        {
        }

        QString ConversationStore::filePathFor(const Conversation &conversation) const
        {
            QString const database = sanitize(conversation.database);
            QString const collection = sanitize(conversation.collection);
            QString const name = sanitize(conversation.name);

            return QDir(_directory).filePath(
                QStringLiteral("%1.%2.%3.json").arg(database, collection, name));
        }

        QString ConversationStore::save(const Conversation &conversation, QString *error) const
        {
            QDir const dir(_directory);
            if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
                if (error)
                    *error = QObject::tr("Could not create the conversations directory: %1")
                        .arg(_directory);
                return QString();
            }

            QJsonArray messages;
            for (auto const &message : conversation.messages)
                messages.append(toJson(message));

            QJsonObject root;
            root.insert(QStringLiteral("version"), 1);
            root.insert(QStringLiteral("name"), conversation.name);
            root.insert(QStringLiteral("database"), conversation.database);
            root.insert(QStringLiteral("collection"), conversation.collection);
            root.insert(QStringLiteral("serverAddress"), conversation.serverAddress);
            root.insert(QStringLiteral("createdAt"),
                (conversation.createdAt.isValid() ? conversation.createdAt : QDateTime::currentDateTime())
                    .toString(Qt::ISODate));
            root.insert(QStringLiteral("updatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
            root.insert(QStringLiteral("messages"), messages);

            QString const filePath = filePathFor(conversation);
            QFile file(filePath);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                if (error)
                    *error = QObject::tr("Could not write %1").arg(filePath);
                return QString();
            }

            file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
            file.close();

            return filePath;
        }

        bool ConversationStore::load(const QString &filePath, Conversation &conversation,
                                     QString *error) const
        {
            QFile file(filePath);
            if (!file.open(QIODevice::ReadOnly)) {
                if (error)
                    *error = QObject::tr("Could not open %1").arg(filePath);
                return false;
            }

            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(file.readAll(), &parseError);
            file.close();

            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                if (error)
                    *error = QObject::tr("%1 is not a valid conversation file: %2")
                        .arg(QFileInfo(filePath).fileName(), parseError.errorString());
                return false;
            }

            QJsonObject const root = document.object();

            conversation = Conversation();
            conversation.name = root.value(QStringLiteral("name")).toString();
            conversation.database = root.value(QStringLiteral("database")).toString();
            conversation.collection = root.value(QStringLiteral("collection")).toString();
            conversation.serverAddress = root.value(QStringLiteral("serverAddress")).toString();
            conversation.createdAt = QDateTime::fromString(
                root.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
            conversation.updatedAt = QDateTime::fromString(
                root.value(QStringLiteral("updatedAt")).toString(), Qt::ISODate);

            for (auto const &value : root.value(QStringLiteral("messages")).toArray())
                conversation.messages.append(messageFromJson(value.toObject()));

            return true;
        }

        bool ConversationStore::remove(const QString &filePath, QString *error) const
        {
            QFile file(filePath);
            if (!file.remove()) {
                if (error)
                    *error = QObject::tr("Could not delete %1").arg(filePath);
                return false;
            }
            return true;
        }

        QList<ConversationInfo> ConversationStore::list(const QString &database,
                                                        const QString &collection) const
        {
            QList<ConversationInfo> result;

            QDir const dir(_directory);
            if (!dir.exists())
                return result;

            QStringList const filters { QStringLiteral("*.json") };
            for (auto const &fileInfo : dir.entryInfoList(filters, QDir::Files, QDir::Time)) {
                Conversation conversation;
                if (!load(fileInfo.absoluteFilePath(), conversation))
                    continue;

                if (!database.isEmpty() && conversation.database != database)
                    continue;

                if (!collection.isEmpty() && conversation.collection != collection)
                    continue;

                ConversationInfo info;
                info.filePath = fileInfo.absoluteFilePath();
                info.name = conversation.name.isEmpty()
                    ? fileInfo.completeBaseName() : conversation.name;
                info.database = conversation.database;
                info.collection = conversation.collection;
                info.serverAddress = conversation.serverAddress;
                info.updatedAt = conversation.updatedAt.isValid()
                    ? conversation.updatedAt : fileInfo.lastModified();
                info.messageCount = conversation.messages.size();

                result.append(info);
            }

            return result;
        }
    }
}
