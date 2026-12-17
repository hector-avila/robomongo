#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace Robomongo
{
    namespace ai
    {
        /**
         * @brief One chat turn stored in a saved conversation.
         */
        struct ChatMessage
        {
            /**
             * "user" or "assistant".
             */
            QString role;

            /**
             * Markdown-ish answer text.
             */
            QString content;

            /**
             * Optional reasoning reported by the model.
             */
            QString reasoning;
        };

        /**
         * @brief A saved AI conversation.
         *
         * Conversations are intentionally keyed by database + collection (not by
         * server), so the same conversation can be reused against the same
         * collection in another environment (dev/qa/prod).
         */
        struct Conversation
        {
            QString name;
            QString database;
            QString collection;

            /**
             * Server the conversation was captured from. Informational only.
             */
            QString serverAddress;

            QDateTime createdAt;
            QDateTime updatedAt;

            QList<ChatMessage> messages;
        };

        /**
         * @brief Summary used to list saved conversations in the UI.
         */
        struct ConversationInfo
        {
            QString filePath;
            QString name;
            QString database;
            QString collection;
            QString serverAddress;
            QDateTime updatedAt;
            int messageCount = 0;

            /**
             * @brief "db.collection" for display.
             */
            QString namespaceName() const;
        };

        /**
         * @brief Reads and writes conversations as JSON files under the app
         * config directory.
         *
         * Layout: <configDirectory()>/conversations/<database>.<collection>.<name>.json
         */
        class ConversationStore
        {
        public:
            explicit ConversationStore(const QString &baseDirectory = QString());

            QString directory() const { return _directory; }

            /**
             * @brief Lists saved conversations.
             * @param database   filter by database name (empty = any).
             * @param collection filter by collection name (empty = any).
             */
            QList<ConversationInfo> list(const QString &database = QString(),
                                         const QString &collection = QString()) const;

            /**
             * @brief Loads a conversation from disk.
             * @param error optional error description.
             */
            bool load(const QString &filePath, Conversation &conversation,
                      QString *error = nullptr) const;

            /**
             * @brief Writes a conversation to disk and returns its path.
             * Empty string on failure (see 'error').
             */
            QString save(const Conversation &conversation, QString *error = nullptr) const;

            bool remove(const QString &filePath, QString *error = nullptr) const;

            /**
             * @brief Path that 'save()' would use for this conversation.
             */
            QString filePathFor(const Conversation &conversation) const;

        private:
            QString _directory;
        };
    }
}
