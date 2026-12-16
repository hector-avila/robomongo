#pragma once

#include <QList>
#include <QString>
#include <QWidget>

#include "robomongo/core/ai/AiConversation.h"
#include "robomongo/core/ai/AiSchema.h"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QTextBrowser;
class QToolButton;
class QVBoxLayout;
QT_END_NAMESPACE

namespace Robomongo
{
    class MainWindow;
    class MongoDatabase;
    class MongoServer;
    class QueryWidget;
    class AiSampleCollectionResponse;

    namespace ai
    {
        class ConversationStore;
        class OpenRouterClient;
    }

    /**
     * @brief Right-side dock content that talks to OpenRouter about the
     *        currently selected connection/database/collection.
     *
     * Schema information is sampled through the same driver path used for
     * queries, so the response matches what the app will execute.
     */
    class AiAssistantWidget : public QWidget
    {
        Q_OBJECT

    public:
        explicit AiAssistantWidget(MainWindow *mainWindow, QWidget *parent = nullptr);
        ~AiAssistantWidget() override;

        /**
         * @brief Reloads API key/model/temperature from SettingsManager.
         */
        void reloadSettings();

    public Q_SLOTS:
        /**
         * @brief Response to AiSampleCollectionRequest, delivered directly by
         * the MongoWorker (it replies to the event sender).
         */
        void handle(AiSampleCollectionResponse *event);

    private Q_SLOTS:
            void ui_send();
            void ui_copyAnswer();
        void ui_applyToEditor();
        void ui_openInShell();
                void ui_clearConversation();
            void ui_saveConversation();
        void ui_loadConversation();
        void onCompletionReady(const QString &text);
        void onFailed(const QString &message);
        void onBusyChanged(bool busy);
        void onChunkReceived(const QString &chunk);
        void onReasoningReceived(const QString &chunk);
        void refreshContextLabel();

    private:
        enum class PendingMode
        {
            None,
            Analyze,
            Generate
        };

        struct Context
        {
            bool valid = false;
            MongoServer *server = nullptr;
            MongoDatabase *database = nullptr;
            std::string serverAddress;
            std::string databaseName;
            std::string collectionName;
            std::string serverVersion;
        };

        /**
         * @brief Widgets of one message in the transcript view.
         */
        struct MessageView
        {
            QWidget *frame = nullptr;
            QTextBrowser *content = nullptr;
            QToolButton *reasoningToggle = nullptr;
            QTextBrowser *reasoning = nullptr;
            QString reasoningBuffer;
        };

        Context resolveContext() const;

        void requestSample(const Context &context, PendingMode mode, const QString &userRequest);
        void sendPrompt(const Context &context, const QString &userPrompt);

        // Transcript rendering
        MessageView addMessageView(const QString &roleText, bool isError);
        void addUserMessage(const QString &text);
        void addAssistantMessage(const QString &markdown, const QString &reasoning);
        void appendError(const QString &message);
        void ensureReasoningBlock(MessageView &view);
        void showReasoning(MessageView &view, const QString &reasoning);
        void clearTranscript();
        void scrollToBottom();
        static void fitContentHeight(QTextBrowser *browser);

        // Conversation persistence
        ai::Conversation currentConversation() const;
        void rebuildTranscript(const ai::Conversation &conversation);

        void setStatus(const QString &text, bool isError = false);
        void updateActionState();

        void beginStreamingAnswer();
        void appendStreamChunk(const QString &chunk);
        void finishStreamingAnswer();

        QueryWidget *currentQueryWidget() const;

        static QString extractFirstCodeBlock(const QString &markdown);
        static QString toHtml(const QString &markdown);

        MainWindow *_mainWindow;
        ai::OpenRouterClient *_client;
        ai::ConversationStore *_conversationStore;

        QLabel *_contextLabel;
        QLabel *_statusLabel;
        QScrollArea *_conversationScroll;
        QWidget *_messagesHost;
        QVBoxLayout *_messagesLayout;
        QPlainTextEdit *_input;
        QPushButton *_sendButton;
        QPushButton *_copyButton;
        QPushButton *_applyButton;
        QPushButton *_openShellButton;
        QPushButton *_saveButton;
        QPushButton *_loadButton;
        QPushButton *_clearButton;

        ai::CollectionSchema _schema;
        bool _hasSchema = false;
        Context _context;
        PendingMode _pendingMode = PendingMode::None;
        QString _pendingUserRequest;
        QString _lastUserPrompt;
        QString _lastAnswer;
        QList<ai::ChatMessage> _transcript;

        // Streaming state
        MessageView _streamView;
        bool _streamingAnswer = false;
    };
}
