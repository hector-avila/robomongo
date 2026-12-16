#include "robomongo/gui/widgets/ai/AiAssistantWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QFileInfo>
#include <QDateTime>
#include <QFont>
#include <QFrame>
#include <QLayout>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/EventBus.h"
#include "robomongo/core/ai/AiConversation.h"
#include "robomongo/core/ai/AiPrompts.h"
#include "robomongo/core/ai/OpenRouterClient.h"
#include "robomongo/core/domain/App.h"
#include "robomongo/core/domain/MongoCollection.h"
#include "robomongo/core/domain/MongoDatabase.h"
#include "robomongo/core/domain/MongoDocument.h"
#include "robomongo/core/domain/MongoServer.h"
#include "robomongo/core/events/MongoEvents.h"
#include "robomongo/core/mongodb/MongoWorker.h"
#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/gui/MainWindow.h"
#include "robomongo/gui/dialogs/AiConversationsDialog.h"
#include "robomongo/gui/dialogs/PreferencesDialog.h"
#include "robomongo/gui/widgets/explorer/ExplorerCollectionTreeItem.h"
#include "robomongo/gui/widgets/explorer/ExplorerDatabaseTreeItem.h"
#include "robomongo/gui/widgets/explorer/ExplorerWidget.h"
#include "robomongo/gui/widgets/workarea/QueryWidget.h"
#include "robomongo/gui/widgets/workarea/WorkAreaTabWidget.h"

namespace Robomongo
{
    namespace
    {
        constexpr int MaxMessageHeight = 520;
        constexpr int MaxReasoningHeight = 220;

        QString chatStyles()
        {
            return QStringLiteral(
                "QFrame#aiMessage {"
                "  border: 1px solid palette(mid);"
                "  border-radius: 4px;"
                "  padding: 2px;"
                "}");
        }
    }

    AiAssistantWidget::AiAssistantWidget(MainWindow *mainWindow, QWidget *parent)
        : QWidget(parent),
        _mainWindow(mainWindow),
        _client(new ai::OpenRouterClient(this)),
        _conversationStore(new ai::ConversationStore()),
        _contextLabel(nullptr),
        _statusLabel(nullptr),
        _conversationScroll(nullptr),
        _messagesHost(nullptr),
        _messagesLayout(nullptr),
        _input(nullptr),
        _sendButton(nullptr),
        _copyButton(nullptr),
        _applyButton(nullptr),
        _openShellButton(nullptr),
        _saveButton(nullptr),
        _loadButton(nullptr),
        _clearButton(nullptr)
    {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->setSpacing(6);

        _contextLabel = new QLabel(this);
        _contextLabel->setWordWrap(true);
        _contextLabel->setTextFormat(Qt::RichText);
        layout->addWidget(_contextLabel);

        // Transcript: scrollable list of message frames (so reasoning can collapse).
        _conversationScroll = new QScrollArea(this);
        _conversationScroll->setWidgetResizable(true);
        _conversationScroll->setFrameShape(QFrame::StyledPanel);
        _conversationScroll->setStyleSheet(chatStyles());

        _messagesHost = new QWidget(_conversationScroll);
        _messagesLayout = new QVBoxLayout(_messagesHost);
        _messagesLayout->setContentsMargins(4, 4, 4, 4);
        _messagesLayout->setSpacing(6);
        _messagesLayout->addStretch();
        _conversationScroll->setWidget(_messagesHost);
        layout->addWidget(_conversationScroll, 1);

        _input = new QPlainTextEdit(this);
        _input->setPlaceholderText(tr(
            "Describe the query or aggregation you need, e.g. \"orders above 100 in the last "
            "30 days grouped by status\"."));
        _input->setMaximumHeight(110);
        layout->addWidget(_input);

        auto *sendRow = new QHBoxLayout();
        sendRow->addStretch();
        _sendButton = new QPushButton(tr("Send"), this);
        sendRow->addWidget(_sendButton);
        layout->addLayout(sendRow);

        auto *primaryRow = new QHBoxLayout();
        _applyButton = new QPushButton(tr("Apply to editor"), this);
        _applyButton->setToolTip(tr(
            "Replaces the content of the active query tab with the first code block of the "
            "last answer. It is not executed automatically."));
        primaryRow->addWidget(_applyButton);
        _copyButton = new QPushButton(tr("Copy"), this);
        _copyButton->setToolTip(tr("Copies the last answer to the clipboard."));
        primaryRow->addWidget(_copyButton);
        _openShellButton = new QPushButton(tr("New tab"), this);
        _openShellButton->setToolTip(tr(
            "Opens the first code block of the last answer in a new query tab. "
            "It is not executed automatically."));
        primaryRow->addWidget(_openShellButton);
        layout->addLayout(primaryRow);

        auto *conversationRow = new QHBoxLayout();
        _saveButton = new QPushButton(tr("Save..."), this);
        _saveButton->setToolTip(tr(
            "Saves this conversation so it can be reused later on the same database.collection, "
            "including in other environments."));
        conversationRow->addWidget(_saveButton);
        _loadButton = new QPushButton(tr("Load..."), this);
        _loadButton->setToolTip(tr("Loads a saved conversation for this database.collection."));
        conversationRow->addWidget(_loadButton);
        _clearButton = new QPushButton(tr("Clear"), this);
        conversationRow->addWidget(_clearButton);
        layout->addLayout(conversationRow);

        _statusLabel = new QLabel(this);
        _statusLabel->setWordWrap(true);
        layout->addWidget(_statusLabel);

        VERIFY(connect(_sendButton, SIGNAL(clicked()), this, SLOT(ui_send())));
        VERIFY(connect(_copyButton, SIGNAL(clicked()), this, SLOT(ui_copyAnswer())));
        VERIFY(connect(_applyButton, SIGNAL(clicked()), this, SLOT(ui_applyToEditor())));
        VERIFY(connect(_openShellButton, SIGNAL(clicked()), this, SLOT(ui_openInShell())));
        VERIFY(connect(_saveButton, SIGNAL(clicked()), this, SLOT(ui_saveConversation())));
        VERIFY(connect(_loadButton, SIGNAL(clicked()), this, SLOT(ui_loadConversation())));
        VERIFY(connect(_clearButton, SIGNAL(clicked()), this, SLOT(ui_clearConversation())));

        VERIFY(connect(_client, SIGNAL(completionReady(QString)),
                       this, SLOT(onCompletionReady(QString))));
        VERIFY(connect(_client, SIGNAL(failed(QString)), this, SLOT(onFailed(QString))));
        VERIFY(connect(_client, SIGNAL(busyChanged(bool)), this, SLOT(onBusyChanged(bool))));
        VERIFY(connect(_client, SIGNAL(chunkReceived(QString)), this, SLOT(onChunkReceived(QString))));
        VERIFY(connect(_client, SIGNAL(reasoningReceived(QString)),
                       this, SLOT(onReasoningReceived(QString))));

        reloadSettings();
        refreshContextLabel();

        if (_mainWindow) {
            if (ExplorerWidget *explorer = _mainWindow->explorerWidget()) {
                VERIFY(connect(explorer, SIGNAL(selectionChanged()),
                               this, SLOT(refreshContextLabel())));
            }
        }
    }

    AiAssistantWidget::~AiAssistantWidget()
    {
        delete _conversationStore;
    }

    void AiAssistantWidget::reloadSettings()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        _client->setApiKey(settings->aiApiKey());

        QString model = settings->aiModel();
        if (model.trimmed().isEmpty())
            model = ai::OpenRouterClient::DefaultModel;
        _client->setModel(model);

        _client->setTemperature(settings->aiTemperature());
        _client->setStreaming(settings->aiStreaming());
        _client->setReasoningEnabled(settings->aiReasoning());

        _context = resolveContext();
        refreshContextLabel();
        updateActionState();
    }

    AiAssistantWidget::Context AiAssistantWidget::resolveContext() const
    {
        Context context;
        if (!_mainWindow)
            return context;

        ExplorerWidget *explorer = _mainWindow->explorerWidget();
        if (!explorer)
            return context;

        QTreeWidgetItem *item = explorer->getSelectedTreeItem();
        MongoCollection *collection = nullptr;
        MongoDatabase *database = nullptr;

        while (item && (!database || !collection)) {
            if (!collection) {
                auto *collectionItem = dynamic_cast<ExplorerCollectionTreeItem *>(item);
                if (collectionItem) {
                    collection = collectionItem->collection();
                    if (collection)
                        database = collection->database();
                }
            }

            if (!database) {
                auto *databaseItem = dynamic_cast<ExplorerDatabaseTreeItem *>(item);
                if (databaseItem)
                    database = databaseItem->database();
            }

            item = item->parent();
        }

        if (!database)
            return context;

        MongoServer *server = database->server();
        if (!server)
            return context;

        context.valid = true;
        context.server = server;
        context.database = database;
        context.databaseName = database->name();
        context.serverVersion = server->dbVersionStr();

        if (ConnectionSettings *record = server->connectionRecord())
            context.serverAddress = record->getFullAddress();

        if (collection)
            context.collectionName = collection->name();

        return context;
    }

    void AiAssistantWidget::refreshContextLabel()
    {
        Context const context = resolveContext();

        if (!context.valid) {
            _contextLabel->setText(tr(
                "<b>AI assistant</b><br/><span style='color:gray;'>Select a database or "
                "collection in the explorer to give the assistant context.</span>"));
            return;
        }

        QString label = tr("<b>AI assistant</b><br/>%1")
            .arg(QtUtils::toQString(context.databaseName));

        if (!context.collectionName.empty()) {
            label += "." + QtUtils::toQString(context.collectionName);
        } else {
            label += tr(" <span style='color:gray;'>(database only &mdash; select a "
                        "collection for schema-aware answers)</span>");
        }

        _contextLabel->setText(label);
    }

    void AiAssistantWidget::updateActionState()
    {
        Context const context = resolveContext();
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        bool const configured = settings->aiEnabled() && _client->hasApiKey();
        bool const busy = _client->isBusy();
        _sendButton->setEnabled(configured && !busy);
        _sendButton->setText(busy ? tr("Waiting...") : tr("Send"));
        _copyButton->setEnabled(!_lastAnswer.isEmpty());
        _applyButton->setEnabled(!_lastAnswer.isEmpty() && !busy);
        _openShellButton->setEnabled(!_lastAnswer.isEmpty() && context.valid && !busy);
        _saveButton->setEnabled(!_transcript.isEmpty());
        _loadButton->setEnabled(context.valid && !busy);

        if (!settings->aiEnabled()) {
            setStatus(tr("AI assistant is disabled. Turn it on in Preferences -> AI."));
        } else if (!_client->hasApiKey()) {
            setStatus(tr("No OpenRouter API key configured. Add one in Preferences -> AI."));
        } else if (busy) {
            setStatus(tr("Waiting for OpenRouter..."));
        } else {
            setStatus(QString());
        }
    }

    void AiAssistantWidget::setStatus(const QString &text, bool isError)
    {
        if (text.isEmpty()) {
            _statusLabel->clear();
            return;
        }

        _statusLabel->setText(QString("<span style='color:%1;'>%2</span>")
            .arg(isError ? QStringLiteral("firebrick") : QStringLiteral("gray"))
            .arg(text.toHtmlEscaped()));
    }

    /* --------------------------- transcript rendering --------------------------- */

    void AiAssistantWidget::fitContentHeight(QTextBrowser *browser)
    {
        if (!browser)
            return;

        browser->document()->setTextWidth(browser->viewport()->width());
        int const height = static_cast<int>(browser->document()->size().height()) + 10;
        browser->setFixedHeight(qBound(28, height, MaxMessageHeight));
    }

    AiAssistantWidget::MessageView AiAssistantWidget::addMessageView(const QString &roleText,
                                                                    bool isError)
    {
        MessageView view;

        auto *frame = new QFrame(_messagesHost);
        frame->setObjectName(QStringLiteral("aiMessage"));
        frame->setFrameShape(QFrame::NoFrame);

        auto *frameLayout = new QVBoxLayout(frame);
        frameLayout->setContentsMargins(6, 4, 6, 4);
        frameLayout->setSpacing(4);

        auto *role = new QLabel(roleText, frame);
        QFont roleFont = role->font();
        roleFont.setBold(true);
        role->setFont(roleFont);
        role->setStyleSheet(isError ? QStringLiteral("color:firebrick;")
                                    : QStringLiteral("color:palette(mid);"));
        frameLayout->addWidget(role);

        auto *content = new QTextBrowser(frame);
        content->setOpenExternalLinks(true);
        content->setFrameShape(QFrame::NoFrame);
        content->setStyleSheet(QStringLiteral("background:transparent;"));
        frameLayout->addWidget(content);

        // Insert before the trailing stretch.
        _messagesLayout->insertWidget(_messagesLayout->count() - 1, frame);

        view.frame = frame;
        view.content = content;
        return view;
    }

    void AiAssistantWidget::addUserMessage(const QString &text)
    {
        MessageView view = addMessageView(tr("You"), false);
        view.content->setHtml(QStringLiteral("<p>%1</p>").arg(text.toHtmlEscaped()));
        fitContentHeight(view.content);
        scrollToBottom();
    }

    void AiAssistantWidget::addAssistantMessage(const QString &markdown, const QString &reasoning)
    {
        MessageView view = addMessageView(tr("Assistant"), false);

        if (!reasoning.trimmed().isEmpty())
            showReasoning(view, reasoning);

        view.content->setHtml(toHtml(markdown));
        fitContentHeight(view.content);
        scrollToBottom();
    }

    void AiAssistantWidget::ensureReasoningBlock(MessageView &view)
    {
        if (view.reasoning || !view.frame)
            return;

        auto *frameLayout = qobject_cast<QVBoxLayout *>(view.frame->layout());
        if (!frameLayout)
            return;

        auto *toggle = new QToolButton(view.frame);
        toggle->setCheckable(true);
        toggle->setChecked(false);
        toggle->setArrowType(Qt::RightArrow);
        toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        toggle->setAutoRaise(true);
        toggle->setText(tr("Reasoning"));

        auto *browser = new QTextBrowser(view.frame);
        browser->setFrameShape(QFrame::NoFrame);
        browser->setStyleSheet(QStringLiteral("background:transparent; color:palette(mid);"));
        browser->setVisible(false);

        // Toggle goes right below the role label, above the answer.
        frameLayout->insertWidget(1, toggle);
        frameLayout->insertWidget(2, browser);

        QObject::connect(toggle, &QToolButton::toggled, [toggle, browser](bool expanded) {
            browser->setVisible(expanded);
            toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);

            if (expanded) {
                browser->document()->setTextWidth(browser->viewport()->width());
                browser->setFixedHeight(qBound(40, static_cast<int>(
                    browser->document()->size().height()) + 12, MaxReasoningHeight));
            }
        });

        view.reasoningToggle = toggle;
        view.reasoning = browser;
    }

    void AiAssistantWidget::showReasoning(MessageView &view, const QString &reasoning)
    {
        ensureReasoningBlock(view);
        if (!view.reasoning)
            return;

        view.reasoningBuffer = reasoning;
        view.reasoningToggle->setText(
            tr("Reasoning (%1 chars)").arg(reasoning.size()));
        view.reasoning->setPlainText(reasoning);
    }

    void AiAssistantWidget::appendError(const QString &message)
    {
        MessageView view = addMessageView(tr("Error"), true);
        view.content->setHtml(QStringLiteral("<p>%1</p>").arg(message.toHtmlEscaped()));
        fitContentHeight(view.content);
        scrollToBottom();
    }

    void AiAssistantWidget::scrollToBottom()
    {
        QScrollBar *bar = _conversationScroll->verticalScrollBar();
        bar->setValue(bar->maximum());
    }

    void AiAssistantWidget::clearTranscript()
    {
        // Remove every child of the messages host except the trailing stretch.
        while (_messagesLayout->count() > 1) {
            QLayoutItem *item = _messagesLayout->takeAt(0);
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }

        _streamView = MessageView();
        _streamingAnswer = false;
    }

    /* ------------------------------- conversations ------------------------------ */

    ai::Conversation AiAssistantWidget::currentConversation() const
    {
        ai::Conversation conversation;

        conversation.database = QtUtils::toQString(_context.databaseName);
        conversation.collection = QtUtils::toQString(_context.collectionName);
        conversation.serverAddress = QtUtils::toQString(_context.serverAddress);
        conversation.messages = _transcript;
        conversation.createdAt = QDateTime::currentDateTime();

        return conversation;
    }

    void AiAssistantWidget::rebuildTranscript(const ai::Conversation &conversation)
    {
        clearTranscript();
        _transcript = conversation.messages;
        _lastAnswer.clear();

        for (auto const &message : _transcript) {
            if (message.role == QLatin1String("user"))
                addUserMessage(message.content);
            else
                addAssistantMessage(message.content, message.reasoning);

            if (message.role == QLatin1String("assistant"))
                _lastAnswer = message.content;
        }

        scrollToBottom();
        updateActionState();
    }

    void AiAssistantWidget::ui_saveConversation()
    {
        _context = resolveContext();
        if (!_context.valid || _context.collectionName.empty()) {
            appendError(tr("Select a collection in the explorer first."));
            return;
        }

        if (_transcript.isEmpty()) {
            appendError(tr("There is nothing to save yet."));
            return;
        }

        QString const suggested = QStringLiteral("%1 %2")
            .arg(QtUtils::toQString(_context.collectionName),
                 QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")));

        bool ok = false;
        QString const name = QInputDialog::getText(this, tr("Save conversation"),
            tr("Name for this conversation:"), QLineEdit::Normal, suggested, &ok);

        if (!ok || name.trimmed().isEmpty())
            return;

        ai::Conversation conversation = currentConversation();
        conversation.name = name.trimmed();

        QString error;
        QString const path = _conversationStore->save(conversation, &error);
        if (path.isEmpty()) {
            appendError(error);
            return;
        }

        setStatus(tr("Conversation saved to %1").arg(QFileInfo(path).fileName()));
    }

    void AiAssistantWidget::ui_loadConversation()
    {
        _context = resolveContext();
        if (!_context.valid) {
            appendError(tr("Select a database or collection in the explorer first."));
            return;
        }

        QString const database = QtUtils::toQString(_context.databaseName);
        QString const collection = QtUtils::toQString(_context.collectionName);

        AiConversationsDialog dialog(_conversationStore, database, collection, this);
        if (dialog.exec() != QDialog::Accepted)
            return;

        ai::Conversation conversation;
        QString error;
        if (!_conversationStore->load(dialog.selectedFilePath(), conversation, &error)) {
            appendError(error);
            return;
        }

        rebuildTranscript(conversation);

        if (!conversation.collection.isEmpty() && conversation.collection != collection) {
            setStatus(tr("Loaded \"%1\" (saved for %2.%3). Current context is %4.%5.")
                .arg(conversation.name, conversation.database, conversation.collection,
                     database, collection));
        } else if (!conversation.serverAddress.isEmpty() &&
                   conversation.serverAddress != QtUtils::toQString(_context.serverAddress)) {
            setStatus(tr("Loaded \"%1\", saved from %2 — you are on %3.")
                .arg(conversation.name, conversation.serverAddress,
                     QtUtils::toQString(_context.serverAddress)));
        } else {
            setStatus(tr("Loaded \"%1\".").arg(conversation.name));
        }
    }

    /* -------------------------------- prompt flow ------------------------------- */

    void AiAssistantWidget::requestSample(const Context &context, PendingMode mode,
                                          const QString &userRequest)
    {
        _context = context;
        _pendingMode = mode;
        _pendingUserRequest = userRequest;

        int const sampleSize = AppRegistry::instance().settingsManager()->aiSampleSize();
        setStatus(tr("Sampling %1 documents from %2.%3...")
            .arg(sampleSize)
            .arg(QtUtils::toQString(context.databaseName))
            .arg(QtUtils::toQString(context.collectionName)));

        CollectionInfo const info { context.serverAddress, context.databaseName,
                                    context.collectionName };
        AppRegistry::instance().bus()->send(context.server->worker(),
            new AiSampleCollectionRequest(this, info, sampleSize));
    }

    void AiAssistantWidget::ui_send()
    {
        QString const request = _input->toPlainText().trimmed();
        if (request.isEmpty())
            return;

        SettingsManager *settings = AppRegistry::instance().settingsManager();
        if (!settings->aiEnabled()) {
            appendError(tr("AI assistant is disabled. Turn it on in Preferences -> AI."));
            return;
        }

        Context const context = resolveContext();

        addUserMessage(request);
        _input->clear();

        _transcript.append({ QStringLiteral("user"), request, QString() });

        if (context.valid && !context.collectionName.empty()) {
            requestSample(context, PendingMode::Generate, request);
            return;
        }

        _context = context;
        sendPrompt(context, request);
    }

    void AiAssistantWidget::handle(AiSampleCollectionResponse *event)
    {
        PendingMode const mode = _pendingMode;
        _pendingMode = PendingMode::None;

        if (event->isError()) {
            setStatus(QString());
            appendError(tr("Could not sample the collection: %1")
                .arg(QString::fromStdString(event->error().errorMessage())));
            updateActionState();
            return;
        }

        std::vector<mongo::BSONObj> documents;
        documents.reserve(event->documents().size());
        for (auto const &document : event->documents())
            documents.push_back(document->bsonObj());

        SettingsManager *settings = AppRegistry::instance().settingsManager();

        _schema = ai::buildCollectionSchema(_context.serverAddress, _context.databaseName,
                                            _context.collectionName, documents, event->indexes());
        _schema.sampleTruncated = static_cast<int>(documents.size()) >= settings->aiSampleSize();
        _hasSchema = true;

        if (mode == PendingMode::Analyze) {
            ai::QueryDialect dialect;
            dialect.serverVersion = _context.serverVersion;

            QString const prompt = QtUtils::toQString(
                ai::analysisPrompt(_schema, dialect, settings->aiMaxContextFields(),
                                   settings->aiIncludeSampleValues()));
            _lastUserPrompt = tr("Analyze %1.%2")
                .arg(QtUtils::toQString(_context.databaseName),
                     QtUtils::toQString(_context.collectionName));
            sendPrompt(_context, prompt);
            return;
        }

        if (mode == PendingMode::Generate) {
            QString const request = _pendingUserRequest;
            _pendingUserRequest.clear();

            ai::QueryDialect dialect;
            dialect.serverVersion = _context.serverVersion;

            QString const prompt = QtUtils::toQString(
                ai::generationPrompt(_schema, dialect, QtUtils::toStdString(request),
                                     settings->aiMaxContextFields(),
                                     settings->aiIncludeSampleValues()));
            _lastUserPrompt = request;
            sendPrompt(_context, prompt);
            return;
        }

        setStatus(QString());
        updateActionState();
    }

    void AiAssistantWidget::sendPrompt(const Context &context, const QString &userPrompt)
    {
        ai::QueryDialect dialect;
        dialect.serverVersion = context.serverVersion;

        QString const system = QtUtils::toQString(ai::systemPrompt(dialect));

        if (_lastUserPrompt.isEmpty())
            _lastUserPrompt = userPrompt;

        QList<QPair<QString, QString>> history;
        for (auto const &message : _transcript)
            history.append(qMakePair(message.role, message.content));

        // The pending user turn is the last transcript entry; keep it out of the
        // history because it is sent as the current message.
        if (!history.isEmpty() && history.last().first == QLatin1String("user"))
            history.removeLast();

        _streamingAnswer = false;
        _streamView = MessageView();

        _client->complete(system, history, userPrompt);
    }

    void AiAssistantWidget::beginStreamingAnswer()
    {
        _streamingAnswer = true;
        _streamView = addMessageView(tr("Assistant"), false);
    }

    void AiAssistantWidget::appendStreamChunk(const QString &chunk)
    {
        if (!_streamingAnswer || !_streamView.content)
            beginStreamingAnswer();

        QTextCursor cursor(_streamView.content->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(chunk);

        fitContentHeight(_streamView.content);
        scrollToBottom();
    }

    void AiAssistantWidget::onChunkReceived(const QString &chunk)
    {
        appendStreamChunk(chunk);
    }

    void AiAssistantWidget::onReasoningReceived(const QString &chunk)
    {
        if (!_streamingAnswer || !_streamView.frame)
            beginStreamingAnswer();

        _streamView.reasoningBuffer += chunk;
        ensureReasoningBlock(_streamView);

        if (_streamView.reasoningToggle) {
            _streamView.reasoningToggle->setText(
                tr("Reasoning (%1 chars)").arg(_streamView.reasoningBuffer.size()));
        }

        if (_streamView.reasoning && _streamView.reasoning->isVisible()) {
            QTextCursor cursor(_streamView.reasoning->document());
            cursor.movePosition(QTextCursor::End);
            cursor.insertText(chunk);
            fitContentHeight(_streamView.reasoning);
        }
    }

    void AiAssistantWidget::finishStreamingAnswer()
    {
        if (!_streamingAnswer)
            return;

        _streamingAnswer = false;

        if (_streamView.content) {
            _streamView.content->setHtml(toHtml(_lastAnswer));
            fitContentHeight(_streamView.content);
        }

        if (_streamView.reasoning && !_streamView.reasoningBuffer.isEmpty())
            _streamView.reasoning->setPlainText(_streamView.reasoningBuffer);

        scrollToBottom();
    }

    void AiAssistantWidget::onCompletionReady(const QString &text)
    {
        _lastAnswer = text;

        QString const reasoning = _client->lastReasoning();

        if (_streamingAnswer) {
            finishStreamingAnswer();
        } else {
            MessageView view = addMessageView(tr("Assistant"), false);
            if (!reasoning.isEmpty())
                showReasoning(view, reasoning);
            view.content->setHtml(toHtml(text));
            fitContentHeight(view.content);
            scrollToBottom();
        }

        _transcript.append({ QStringLiteral("assistant"), text, reasoning });
        _lastUserPrompt.clear();

        updateActionState();
    }

    void AiAssistantWidget::onFailed(const QString &message)
    {
        if (_streamingAnswer)
            finishStreamingAnswer();

        // Drop the pending user turn so the transcript stays consistent.
        if (!_transcript.isEmpty() && _transcript.last().role == QLatin1String("user"))
            _transcript.removeLast();

        appendError(message);
        updateActionState();
    }

    void AiAssistantWidget::onBusyChanged(bool busy)
    {
        Q_UNUSED(busy);
        updateActionState();
    }

    /* ---------------------------------- actions --------------------------------- */

    void AiAssistantWidget::ui_copyAnswer()
    {
        if (_lastAnswer.isEmpty())
            return;

        QApplication::clipboard()->setText(_lastAnswer);
        setStatus(tr("Answer copied to the clipboard."));
    }

    QueryWidget *AiAssistantWidget::currentQueryWidget() const
    {
        if (!_mainWindow)
            return nullptr;

        WorkAreaTabWidget *workArea = _mainWindow->workAreaWidget();
        return workArea ? workArea->currentQueryWidget() : nullptr;
    }

    void AiAssistantWidget::ui_applyToEditor()
    {
        if (_lastAnswer.isEmpty())
            return;

        QString code = extractFirstCodeBlock(_lastAnswer);
        if (code.isEmpty())
            code = _lastAnswer;

        if (QueryWidget *queryWidget = currentQueryWidget()) {
            queryWidget->setScriptText(code);
            setStatus(tr("Applied to the active query tab. Review it, then run it."));
            return;
        }

        ui_openInShell();
    }

    void AiAssistantWidget::ui_openInShell()
    {
        if (_lastAnswer.isEmpty())
            return;

        Context const context = resolveContext();
        MongoDatabase *database = context.valid ? context.database : _context.database;
        if (!database) {
            appendError(tr("The connection or database is no longer available."));
            return;
        }

        QString code = extractFirstCodeBlock(_lastAnswer);
        if (code.isEmpty())
            code = _lastAnswer;

        AppRegistry::instance().app()->openShell(database, code, /*execute=*/false,
                                                 tr("AI suggestion"));
    }

    void AiAssistantWidget::ui_clearConversation()
    {
        clearTranscript();
        _transcript.clear();
        _lastAnswer.clear();
        _lastUserPrompt.clear();
        _hasSchema = false;
        _schema = ai::CollectionSchema();
        updateActionState();
    }

    /* --------------------------------- helpers --------------------------------- */

    QString AiAssistantWidget::extractFirstCodeBlock(const QString &markdown)
    {
        int const start = markdown.indexOf(QStringLiteral("```"));
        if (start < 0)
            return QString();

        int contentStart = markdown.indexOf('\n', start);
        if (contentStart < 0)
            return QString();
        ++contentStart;

        int const end = markdown.indexOf(QStringLiteral("```"), contentStart);
        if (end < 0)
            return QString();

        return markdown.mid(contentStart, end - contentStart).trimmed();
    }

    QString AiAssistantWidget::toHtml(const QString &markdown)
    {
        QString html;
        QStringList const lines = markdown.split('\n');

        bool inCode = false;
        QString codeBuffer;

        for (auto const &line : lines) {
            if (line.trimmed().startsWith(QStringLiteral("```"))) {
                if (inCode) {
                    html += QString("<pre style=\"background:#f4f4f4; padding:6px; "
                                    "white-space:pre-wrap;\">%1</pre>")
                        .arg(codeBuffer.toHtmlEscaped());
                    codeBuffer.clear();
                }
                inCode = !inCode;
                continue;
            }

            if (inCode) {
                codeBuffer += line + '\n';
                continue;
            }

            if (line.trimmed().isEmpty()) {
                html += QStringLiteral("<br/>");
                continue;
            }

            QString formatted = line.toHtmlEscaped();
            formatted.replace(QRegularExpression(QStringLiteral("\\*\\*(.+?)\\*\\*")),
                              QStringLiteral("<b>\\1</b>"));
            formatted.replace(QRegularExpression(QStringLiteral("`([^`]+)`")),
                              QStringLiteral("<code>\\1</code>"));

            QString const trimmed = line.trimmed();
            if (trimmed.startsWith(QStringLiteral("- ")) ||
                trimmed.startsWith(QStringLiteral("* "))) {
                html += QStringLiteral("&bull; ") +
                        formatted.mid(formatted.indexOf(QLatin1Char(' ')) + 1) +
                        QStringLiteral("<br/>");
            }
            else if (trimmed.startsWith(QStringLiteral("#"))) {
                html += QStringLiteral("<b>") +
                        formatted.mid(formatted.indexOf(QLatin1Char(' ')) + 1) +
                        QStringLiteral("</b><br/>");
            }
            else {
                html += formatted + QStringLiteral("<br/>");
            }
        }

        if (inCode && !codeBuffer.isEmpty()) {
            html += QString("<pre style=\"background:#f4f4f4; padding:6px; "
                            "white-space:pre-wrap;\">%1</pre>")
                .arg(codeBuffer.toHtmlEscaped());
        }

        return QStringLiteral("<p>") + html + QStringLiteral("</p>");
    }
}
