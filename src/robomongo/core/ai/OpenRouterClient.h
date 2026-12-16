#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QNetworkAccessManager;
class QNetworkReply;
QT_END_NAMESPACE

namespace Robomongo
{
    namespace ai
    {
        /**
         * @brief Minimal asynchronous client for the OpenRouter chat completions API.
         *
         * The API key is never logged and never echoed back to the caller.
         * Only one request is kept in flight at a time.
         */
        class OpenRouterClient : public QObject
        {
            Q_OBJECT

        public:
            static const QString DefaultModel;
            static const QString ModelsUrl;
            static const QString ChatCompletionsUrl;

            explicit OpenRouterClient(QObject *parent = nullptr);
            ~OpenRouterClient() override;

            void setApiKey(const QString &apiKey);
            void setModel(const QString &model);
            void setTemperature(double temperature);

            /**
             * @brief Enables SSE streaming of the answer (default: disabled).
             */
            void setStreaming(bool streaming) { _streaming = streaming; }
            bool streaming() const { return _streaming; }

            /**
             * @brief Asks the model to expose its reasoning, when it supports it.
             */
            void setReasoningEnabled(bool enabled) { _reasoningEnabled = enabled; }
            bool reasoningEnabled() const { return _reasoningEnabled; }

            /**
             * @brief Accumulated reasoning of the last completed answer.
             * Empty when the model did not report any.
             */
            QString lastReasoning() const { return _reasoningText; }
            void setAppTitle(const QString &appTitle);

            /**
             * @brief Overrides the chat completions URL, e.g. to use an
             * OpenRouter-compatible proxy or a local test server.
             */
            void setEndpoint(const QString &chatCompletionsUrl);

            bool hasApiKey() const { return !_apiKey.isEmpty(); }
            bool isBusy() const { return _reply != nullptr; }

            /**
             * @brief Sends a chat completion request.
             * @param systemPrompt instructions for the model.
             * @param history      previous (role, content) turns, oldest first.
             * @param userMessage  new user turn.
             */
            void complete(const QString &systemPrompt,
                          const QList<QPair<QString, QString>> &history,
                          const QString &userMessage);

            /**
             * @brief Requests the list of model ids available to this key.
             */
            void listModels();

            void cancel();

        Q_SIGNALS:
            void busyChanged(bool busy);

            /**
             * @brief Incremental text of the answer being streamed.
             */
            void chunkReceived(const QString &chunk);

            /**
             * @brief Incremental reasoning text, when the model exposes it.
             */
            void reasoningReceived(const QString &chunk);

            /**
             * @brief Full answer, emitted once the request completes.
             */
            void completionReady(const QString &text);
            void modelsReady(const QStringList &modelIds);
            void failed(const QString &message);

        private Q_SLOTS:
            void onChatFinished();
            void onChatReadyRead();
            void onModelsFinished();

        private:
            void abortReply();
            void emitFailed(const QString &message);
            void consumeStreamBuffer(bool flush);

            QNetworkAccessManager *_networkManager;
            QNetworkReply *_reply;
            QString _apiKey;
            QString _model;
            QString _appTitle;
            QString _chatEndpoint = ChatCompletionsUrl;
            double _temperature = 0.2;
            bool _listingModels = false;
            bool _streaming = false;
            bool _reasoningEnabled = true;
            QString _reasoningText;
            QByteArray _streamBuffer;
            QString _streamedText;
            bool _streamSawEvent = false;
        };
    }
}
