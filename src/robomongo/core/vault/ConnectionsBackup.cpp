#include "robomongo/core/vault/ConnectionsBackup.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include "robomongo/core/ai/AiConversation.h"
#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/shell/ShellRc.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/utils/RoboCrypt.h"

namespace Robomongo
{
    namespace backup
    {
        namespace
        {
            const QString AppVersion = QStringLiteral(PROJECT_VERSION);

            QString decryptSecret(const QVariantMap &map, const QString &key)
            {
                QString const encrypted = map.value(key).toString();
                if (encrypted.isEmpty())
                    return QString();

                return QString::fromStdString(RoboCrypt::decrypt(QtUtils::toStdString(encrypted)));
            }

            /**
             * @brief Moves "*Encrypted" secrets to their plaintext key.
             */
            void inlineSecrets(QVariantMap &connection)
            {
                QVariantList credentials = connection.value(QStringLiteral("credentials")).toList();
                for (auto &entry : credentials) {
                    QVariantMap credential = entry.toMap();
                    if (credential.contains(QStringLiteral("userPasswordEncrypted"))) {
                        QString const secret = decryptSecret(credential,
                            QStringLiteral("userPasswordEncrypted"));
                        credential.remove(QStringLiteral("userPasswordEncrypted"));
                        credential.insert(QStringLiteral("userPassword"), secret);
                    }
                    entry = credential;
                }
                connection.insert(QStringLiteral("credentials"), credentials);

                QVariantMap ssh = connection.value(QStringLiteral("ssh")).toMap();
                if (ssh.contains(QStringLiteral("passphraseEncrypted"))) {
                    QString const secret = decryptSecret(ssh, QStringLiteral("passphraseEncrypted"));
                    ssh.remove(QStringLiteral("passphraseEncrypted"));
                    ssh.insert(QStringLiteral("passphrase"), secret);
                }
                connection.insert(QStringLiteral("ssh"), ssh);

                QVariantMap ssl = connection.value(QStringLiteral("ssl")).toMap();
                if (ssl.contains(QStringLiteral("pemPassPhraseEncrypted"))) {
                    QString const secret = decryptSecret(ssl, QStringLiteral("pemPassPhraseEncrypted"));
                    ssl.remove(QStringLiteral("pemPassPhraseEncrypted"));
                    ssl.insert(QStringLiteral("pemPassPhrase"), secret);
                }
                connection.insert(QStringLiteral("ssl"), ssl);
            }

            /**
             * @brief Removes every secret from an exported connection.
             */
            void stripSecrets(QVariantMap &connection)
            {
                QVariantList credentials = connection.value(QStringLiteral("credentials")).toList();
                for (auto &entry : credentials) {
                    QVariantMap credential = entry.toMap();
                    credential.remove(QStringLiteral("userPassword"));
                    credential.remove(QStringLiteral("userPasswordEncrypted"));
                    entry = credential;
                }
                connection.insert(QStringLiteral("credentials"), credentials);

                QVariantMap ssh = connection.value(QStringLiteral("ssh")).toMap();
                ssh.remove(QStringLiteral("passphrase"));
                ssh.remove(QStringLiteral("passphraseEncrypted"));
                connection.insert(QStringLiteral("ssh"), ssh);

                QVariantMap ssl = connection.value(QStringLiteral("ssl")).toMap();
                ssl.remove(QStringLiteral("pemPassPhrase"));
                ssl.remove(QStringLiteral("pemPassPhraseEncrypted"));
                connection.insert(QStringLiteral("ssl"), ssl);
            }
        }

        QByteArray create(const SettingsManager &settings,
                          const QString &conversationsDirectory,
                          bool includePasswords,
                          bool includeConversations,
                          bool includeShellScript,
                          const QString &passphrase,
                          QString *error)
        {
            if (passphrase.size() < 8) {
                if (error)
                    *error = QObject::tr("The backup passphrase must be at least 8 characters long.");
                return QByteArray();
            }

            QJsonArray connections;
            for (auto const *connection : settings.connections()) {
                QVariantMap map = connection->toVariant().toMap();

                if (includePasswords)
                    inlineSecrets(map);
                else
                    stripSecrets(map);

                connections.append(QJsonValue::fromVariant(map));
            }

            QJsonObject root;
            root.insert(QStringLiteral("app"), QStringLiteral("robomongo"));
            root.insert(QStringLiteral("version"), AppVersion);
            root.insert(QStringLiteral("createdAt"),
                QDateTime::currentDateTime().toString(Qt::ISODate));
            root.insert(QStringLiteral("includesPasswords"), includePasswords);
            root.insert(QStringLiteral("connections"), connections);

            QJsonArray groups;
            for (auto const &group : SettingsManager::groups())
                groups.append(QJsonValue::fromVariant(group.toVariant()));
            root.insert(QStringLiteral("connectionGroups"), groups);

            if (includeConversations) {
                QJsonArray conversations;
                ai::ConversationStore store(conversationsDirectory);

                for (auto const &info : store.list()) {
                    ai::Conversation conversation;
                    QString loadError;
                    if (!store.load(info.filePath, conversation, &loadError))
                        continue;

                    QJsonObject item;
                    item.insert(QStringLiteral("name"), conversation.name);
                    item.insert(QStringLiteral("database"), conversation.database);
                    item.insert(QStringLiteral("collection"), conversation.collection);
                    item.insert(QStringLiteral("serverAddress"), conversation.serverAddress);
                    item.insert(QStringLiteral("createdAt"),
                        conversation.createdAt.toString(Qt::ISODate));

                    QJsonArray messages;
                    for (auto const &message : conversation.messages) {
                        QJsonObject entry;
                        entry.insert(QStringLiteral("role"), message.role);
                        entry.insert(QStringLiteral("content"), message.content);
                        if (!message.reasoning.isEmpty())
                            entry.insert(QStringLiteral("reasoning"), message.reasoning);
                        messages.append(entry);
                    }
                    item.insert(QStringLiteral("messages"), messages);
                    conversations.append(item);
                }

                root.insert(QStringLiteral("conversations"), conversations);
            }

            if (includeShellScript) {
                QByteArray const script = ShellRc::read(nullptr);
                if (!script.isEmpty())
                    root.insert(QStringLiteral("shellScript"), QString::fromUtf8(script));
            }

            return vault::Vault::sealWithPassword(
                passphrase,
                QJsonDocument(root).toJson(QJsonDocument::Compact),
                vault::Vault::BackupFormat,
                error);
        }

        bool read(const QByteArray &envelope,
                  const QString &passphrase,
                  Contents *contents,
                  QString *error)
        {
            QByteArray plaintext;
            QString format;

            if (!vault::Vault::open(envelope, passphrase, &plaintext, &format, error))
                return false;

            if (!format.isEmpty() && format != vault::Vault::BackupFormat) {
                if (error)
                    *error = QObject::tr("This file is not a robomongo backup.");
                return false;
            }

            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(plaintext, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                if (error)
                    *error = QObject::tr("The backup content is not valid.");
                return false;
            }

            QJsonObject const root = document.object();

            Contents result;
            result.createdAt = root.value(QStringLiteral("createdAt")).toString();
            result.includesPasswords = root.value(QStringLiteral("includesPasswords")).toBool();

            for (auto const &value : root.value(QStringLiteral("connections")).toArray())
                result.connections.append(value.toObject().toVariantMap());

            for (auto const &value : root.value(QStringLiteral("connectionGroups")).toArray())
                result.connectionGroups.append(value.toObject().toVariantMap());

            for (auto const &value : root.value(QStringLiteral("conversations")).toArray())
                result.conversations.append(value.toObject().toVariantMap());

            QJsonValue const script = root.value(QStringLiteral("shellScript"));
            if (script.isString())
                result.shellScript = script.toString().toUtf8();

            if (contents)
                *contents = result;

            return true;
        }
    }
}
