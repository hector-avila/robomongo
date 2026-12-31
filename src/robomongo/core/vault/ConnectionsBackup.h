#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVariantMap>

namespace Robomongo
{
    class SettingsManager;

    namespace backup
    {
        /**
         * @brief Contents of a backup file after decryption.
         */
        struct Contents
        {
            QList<QVariantMap> connections;
            QList<QVariantMap> connectionGroups;
            QList<QVariantMap> conversations;

            /** Shell startup script (rc.js), empty when not included. */
            QByteArray shellScript;

            QString createdAt;
            bool includesPasswords = false;
        };

        /**
         * @brief Builds an encrypted backup envelope.
         *
         * Secrets are written in plaintext *inside* the envelope: the backup must
         * be restorable on another machine where the local credential key does not
         * exist, and the envelope itself is what protects them.
         *
         * @param includePasswords        keep user/SSH/PEM passwords in the payload.
         * @param includeConversations    append the saved AI conversations.
         * @param passphrase              backup passphrase (never stored).
         */
        QByteArray create(const SettingsManager &settings,
                          const QString &conversationsDirectory,
                          bool includePasswords,
                          bool includeConversations,
                          bool includeShellScript,
                          const QString &passphrase,
                          QString *error = nullptr);

        /**
         * @brief Decrypts a backup envelope.
         */
        bool read(const QByteArray &envelope,
                  const QString &passphrase,
                  Contents *contents,
                  QString *error = nullptr);
    }
}
