#include "robomongo/core/ai/OpenRouterClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace Robomongo
{
    namespace ai
    {
        const QString OpenRouterClient::DefaultModel = QStringLiteral("openrouter/auto");
        const QString OpenRouterClient::ModelsUrl =
            QStringLiteral("https://openrouter.ai/api/v1/models");
        const QString OpenRouterClient::ChatCompletionsUrl =
            QStringLiteral("https://openrouter.ai/api/v1/chat/completions");

        namespace
        {
            constexpr int RequestTimeoutMs = 120 * 1000;
            constexpr int MaxErrorSnippetLength = 400;

            QString abbreviate(const QString &text)
            {
                if (text.size() <= MaxErrorSnippetLength)
                    return text;
                return text.left(MaxErrorSnippetLength) + QStringLiteral("...");
            }

            /**
             * @brief Extracts error message from an OpenRouter error payload.
             */
            QString errorMessageFrom(const QJsonDocument &document)
            {
                QJsonObject const object = document.object();
                QJsonValue const error = object.value(QStringLiteral("error"));
                if (error.isObject()) {
                    QString const message = error.toObject().value(QStringLiteral("message")).toString();
                    if (!message.isEmpty())
                        return message;
                } else if (error.isString() && !error.toString().isEmpty()) {
                    return error.toString();
                }
                return QString();
            }
        }

        OpenRouterClient::OpenRouterClient(QObject *parent)
            : QObject(parent),
            _networkManager(new QNetworkAccessManager(this)),
            _reply(nullptr),
            _model(DefaultModel),
            _appTitle(QStringLiteral("dino-robomongo"))
        {
        }

        OpenRouterClient::~OpenRouterClient()
        {
            abortReply();
        }

        void OpenRouterClient::setApiKey(const QString &apiKey)
        {
            _apiKey = apiKey.trimmed();
        }

        void OpenRouterClient::setModel(const QString &model)
        {
            _model = model.trimmed().isEmpty() ? DefaultModel : model.trimmed();
        }

        void OpenRouterClient::setTemperature(double temperature)
        {
            if (temperature < 0.0)
                temperature = 0.0;
            if (temperature > 2.0)
                temperature = 2.0;
            _temperature = temperature;
        }

        void OpenRouterClient::setAppTitle(const QString &appTitle)
        {
            _appTitle = appTitle;
        }

        void OpenRouterClient::setEndpoint(const QString &chatCompletionsUrl)
        {
            QString const trimmed = chatCompletionsUrl.trimmed();
            _chatEndpoint = trimmed.isEmpty() ? ChatCompletionsUrl : trimmed;
        }

        void OpenRouterClient::abortReply()
        {
            if (!_reply)
                return;

            QNetworkReply *reply = _reply;
            _reply = nullptr;
            reply->disconnect(this);
            reply->abort();
            reply->deleteLater();
            Q_EMIT busyChanged(false);
        }

        void OpenRouterClient::cancel()
        {
            abortReply();
        }

        void OpenRouterClient::emitFailed(const QString &message)
        {
            Q_EMIT failed(message);
        }

        void OpenRouterClient::complete(const QString &systemPrompt,
                                        const QList<QPair<QString, QString>> &history,
                                        const QString &userMessage)
        {
            if (_reply) {
                emitFailed(tr("Another AI request is still running. Wait for it to finish."));
                return;
            }

            if (_apiKey.isEmpty()) {
                emitFailed(tr("No OpenRouter API key configured. Add one in Preferences -> AI."));
                return;
            }

            QJsonArray messages;

            if (!systemPrompt.isEmpty()) {
                QJsonObject systemMessage;
                systemMessage.insert(QStringLiteral("role"), QStringLiteral("system"));
                systemMessage.insert(QStringLiteral("content"), systemPrompt);
                messages.append(systemMessage);
            }

            for (auto const &turn : history) {
                QJsonObject message;
                message.insert(QStringLiteral("role"), turn.first);
                message.insert(QStringLiteral("content"), turn.second);
                messages.append(message);
            }

            QJsonObject userTurn;
            userTurn.insert(QStringLiteral("role"), QStringLiteral("user"));
            userTurn.insert(QStringLiteral("content"), userMessage);
            messages.append(userTurn);

            QJsonObject payload;
            payload.insert(QStringLiteral("model"), _model);
            payload.insert(QStringLiteral("messages"), messages);
            payload.insert(QStringLiteral("temperature"), _temperature);
            payload.insert(QStringLiteral("stream"), _streaming);

            if (_reasoningEnabled) {
                QJsonObject reasoning;
                reasoning.insert(QStringLiteral("enabled"), true);
                payload.insert(QStringLiteral("reasoning"), reasoning);
            }

            QNetworkRequest request { QUrl(_chatEndpoint) };
            request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
            request.setRawHeader("Authorization", "Bearer " + _apiKey.toUtf8());
            request.setRawHeader("HTTP-Referer", "https://github.com/reginaldoroge/robomongo");
            request.setRawHeader("X-Title", _appTitle.toUtf8());
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
            request.setTransferTimeout(RequestTimeoutMs);
#endif

            _listingModels = false;
            _streamBuffer.clear();
            _streamedText.clear();
            _reasoningText.clear();
            _streamSawEvent = false;

            _reply = _networkManager->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
            connect(_reply, SIGNAL(finished()), this, SLOT(onChatFinished()));

            if (_streaming)
                connect(_reply, SIGNAL(readyRead()), this, SLOT(onChatReadyRead()));

            Q_EMIT busyChanged(true);
        }

        void OpenRouterClient::listModels()
        {
            if (_reply) {
                emitFailed(tr("Another AI request is still running. Wait for it to finish."));
                return;
            }

            if (_apiKey.isEmpty()) {
                emitFailed(tr("No OpenRouter API key configured. Add one in Preferences -> AI."));
                return;
            }

            QNetworkRequest request { QUrl(ModelsUrl) };
            request.setRawHeader("Authorization", "Bearer " + _apiKey.toUtf8());
            request.setRawHeader("X-Title", _appTitle.toUtf8());
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
            request.setTransferTimeout(RequestTimeoutMs);
#endif

            _listingModels = true;
            _reply = _networkManager->get(request);
            connect(_reply, SIGNAL(finished()), this, SLOT(onModelsFinished()));
            Q_EMIT busyChanged(true);
        }

        void OpenRouterClient::onChatReadyRead()
        {
            if (!_reply)
                return;

            _streamBuffer.append(_reply->readAll());
            consumeStreamBuffer(false);
        }

        /**
         * @brief Parses Server-Sent Events from the streaming response.
         *
         * Each event is a `data: {json}` line; `data: [DONE]` terminates the
         * stream. Deltas are emitted as chunkReceived(), and the accumulated
         * text is kept so that the final answer is identical to the
         * non-streaming case.
         */
        void OpenRouterClient::consumeStreamBuffer(bool flush)
        {
            while (true) {
                int const newline = _streamBuffer.indexOf('\n');
                if (newline < 0)
                    break;

                QString line = QString::fromUtf8(_streamBuffer.left(newline)).trimmed();
                _streamBuffer.remove(0, newline + 1);

                if (line.isEmpty() || line.startsWith(QStringLiteral(":")))
                    continue;

                if (line.startsWith(QStringLiteral("data:")))
                    line = line.mid(5).trimmed();

                if (line == QLatin1String("[DONE]")) {
                    _streamSawEvent = true;
                    flush = true;
                    continue;
                }

                QJsonParseError parseError;
                QJsonDocument const document = QJsonDocument::fromJson(line.toUtf8(), &parseError);
                if (parseError.error != QJsonParseError::NoError || !document.isObject())
                    continue;

                QJsonValue const error = document.object().value(QStringLiteral("error"));
                if (error.isObject()) {
                    emitFailed(error.toObject().value(QStringLiteral("message")).toString());
                    abortReply();
                    return;
                }

                QJsonArray const choices = document.object().value(QStringLiteral("choices")).toArray();
                if (choices.isEmpty())
                    continue;

                QJsonObject const deltaObject = choices.at(0).toObject()
                    .value(QStringLiteral("delta")).toObject();

                QJsonValue const reasoning = deltaObject.value(QStringLiteral("reasoning"));
                if (reasoning.isString() && !reasoning.toString().isEmpty()) {
                    _reasoningText += reasoning.toString();
                    Q_EMIT reasoningReceived(reasoning.toString());
                }

                QJsonValue const content = deltaObject.value(QStringLiteral("content"));
                QString const delta = content.isString() ? content.toString() : QString();
                if (delta.isEmpty())
                    continue;

                _streamSawEvent = true;
                _streamedText += delta;
                Q_EMIT chunkReceived(delta);
            }

            if (flush && _streamBuffer.trimmed().isEmpty())
                _streamBuffer.clear();
        }

        void OpenRouterClient::onChatFinished()
        {
            QNetworkReply *reply = _reply;
            _reply = nullptr;
            Q_EMIT busyChanged(false);

            if (!reply)
                return;

            reply->deleteLater();

            QString body;
            if (_streaming) {
                _streamBuffer.append(reply->readAll());
                consumeStreamBuffer(true);
            } else {
                body = QString::fromUtf8(reply->readAll());
            }

            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(body.toUtf8(), &parseError);

            if (reply->error() != QNetworkReply::NoError) {
                QString const apiError = (!body.isEmpty() && parseError.error == QJsonParseError::NoError)
                    ? errorMessageFrom(document) : QString();
                if (!apiError.isEmpty()) {
                    emitFailed(tr("OpenRouter error: %1").arg(abbreviate(apiError)));
                    return;
                }

                int const status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (status > 0) {
                    emitFailed(tr("OpenRouter request failed (HTTP %1): %2")
                        .arg(status).arg(abbreviate(reply->errorString())));
                } else {
                    emitFailed(tr("OpenRouter request failed: %1").arg(abbreviate(reply->errorString())));
                }
                return;
            }

            // Streaming: the answer was already assembled from the deltas, and the
            // response body is an SSE stream rather than a single JSON document.
            if (_streaming) {
                if (_streamedText.trimmed().isEmpty()) {
                    emitFailed(tr("OpenRouter returned an empty answer."));
                    return;
                }

                Q_EMIT completionReady(_streamedText);
                return;
            }

            if (parseError.error != QJsonParseError::NoError) {
                emitFailed(tr("Could not parse the OpenRouter response."));
                return;
            }

            QString const apiError = errorMessageFrom(document);
            if (!apiError.isEmpty()) {
                emitFailed(tr("OpenRouter error: %1").arg(abbreviate(apiError)));
                return;
            }

            QJsonArray const choices = document.object().value(QStringLiteral("choices")).toArray();
            if (choices.isEmpty()) {
                emitFailed(tr("OpenRouter returned an empty answer."));
                return;
            }

            QJsonObject const messageObject = choices.at(0).toObject()
                .value(QStringLiteral("message")).toObject();

            QJsonValue const reasoning = messageObject.value(QStringLiteral("reasoning"));
            if (reasoning.isString())
                _reasoningText = reasoning.toString();

            QJsonValue const content = messageObject.value(QStringLiteral("content"));

            QString text;
            if (content.isString()) {
                text = content.toString();
            } else if (content.isArray()) {
                // Some providers return a list of content parts.
                for (auto const &part : content.toArray()) {
                    if (part.isObject())
                        text += part.toObject().value(QStringLiteral("text")).toString();
                    else if (part.isString())
                        text += part.toString();
                }
            }

            if (text.trimmed().isEmpty()) {
                emitFailed(tr("OpenRouter returned an empty answer."));
                return;
            }

            Q_EMIT completionReady(text);
        }

        void OpenRouterClient::onModelsFinished()
        {
            QNetworkReply *reply = _reply;
            _reply = nullptr;
            Q_EMIT busyChanged(false);

            if (!reply)
                return;

            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                emitFailed(tr("Could not load the model list: %1").arg(abbreviate(reply->errorString())));
                return;
            }

            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(reply->readAll(), &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                emitFailed(tr("Could not parse the model list response."));
                return;
            }

            QStringList ids;
            for (auto const &value : document.object().value(QStringLiteral("data")).toArray()) {
                QString const id = value.toObject().value(QStringLiteral("id")).toString();
                if (!id.isEmpty())
                    ids.append(id);
            }

            ids.sort(Qt::CaseInsensitive);
            Q_EMIT modelsReady(ids);
        }
    }
}
