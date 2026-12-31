#include "robomongo/gui/dialogs/ImportConnectionsDialog.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/ai/AiConversation.h"
#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/CredentialSettings.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/shell/ShellRc.h"
#include "robomongo/core/vault/ConnectionsBackup.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/utils/QtUtils.h"

namespace Robomongo
{
    namespace
    {
        const QString MaskedSecret = QStringLiteral("\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022");

        /** First enabled credential user name, for matching and display. */
        QString primaryUserName(const QVariantMap &connection)
        {
            for (auto const &entry : connection.value(QStringLiteral("credentials")).toList()) {
                QVariantMap const credential = entry.toMap();
                if (credential.value(QStringLiteral("enabled")).toBool())
                    return credential.value(QStringLiteral("userName")).toString();
            }
            return QString();
        }

        QString primaryPassword(const QVariantMap &connection)
        {
            for (auto const &entry : connection.value(QStringLiteral("credentials")).toList()) {
                QVariantMap const credential = entry.toMap();
                if (!credential.value(QStringLiteral("enabled")).toBool())
                    continue;

                if (credential.contains(QStringLiteral("userPassword")))
                    return credential.value(QStringLiteral("userPassword")).toString();
            }
            return QString();
        }

        QString address(const QVariantMap &connection)
        {
            return QStringLiteral("%1:%2")
                .arg(connection.value(QStringLiteral("serverHost")).toString())
                .arg(connection.value(QStringLiteral("serverPort")).toInt());
        }
    }

    ImportConnectionsDialog::ImportConnectionsDialog(QWidget *parent)
        : QDialog(parent),
        _pathEdit(nullptr),
        _passphraseEdit(nullptr),
        _showPasswordsCheckBox(nullptr),
        _importConversationsCheckBox(nullptr),
        _importShellScriptCheckBox(nullptr),
        _statusLabel(nullptr),
        _loadButton(nullptr),
        _applyButton(nullptr),
        _tree(nullptr),
        _applied(false)
    {
        setWindowTitle(tr("Restore connections"));
        setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
        resize(900, 560);

        auto *layout = new QVBoxLayout(this);

        auto *form = new QFormLayout();

        auto *fileRow = new QWidget(this);
        auto *fileLayout = new QHBoxLayout(fileRow);
        fileLayout->setContentsMargins(0, 0, 0, 0);
        _pathEdit = new QLineEdit(fileRow);
        _pathEdit->setPlaceholderText(tr("robomongo backup (*.json)"));
        fileLayout->addWidget(_pathEdit, 1);
        auto *browse = new QPushButton(tr("Browse..."), fileRow);
        fileLayout->addWidget(browse);
        form->addRow(tr("Backup file:"), fileRow);

        _passphraseEdit = new QLineEdit(this);
        _passphraseEdit->setEchoMode(QLineEdit::Password);
        _passphraseEdit->setPlaceholderText(tr("Passphrase used when exporting"));
        form->addRow(tr("Passphrase:"), _passphraseEdit);

        layout->addLayout(form);

        _loadButton = new QPushButton(tr("Read backup"), this);
        layout->addWidget(_loadButton, 0, Qt::AlignLeft);

        auto *optionsRow = new QHBoxLayout();
        _showPasswordsCheckBox = new QCheckBox(tr("Show passwords"), this);
        optionsRow->addWidget(_showPasswordsCheckBox);
        _importConversationsCheckBox = new QCheckBox(tr("Import AI conversations"), this);
        _importConversationsCheckBox->setChecked(true);
        optionsRow->addWidget(_importConversationsCheckBox);
        _importShellScriptCheckBox = new QCheckBox(tr("Replace the shell startup script"), this);
        _importShellScriptCheckBox->setToolTip(tr(
            "Only enabled when the backup contains a script."));
        _importShellScriptCheckBox->setEnabled(false);
        optionsRow->addWidget(_importShellScriptCheckBox);
        optionsRow->addStretch();
        layout->addLayout(optionsRow);

        _tree = new QTreeWidget(this);
        _tree->setColumnCount(5);
        _tree->setHeaderLabels({ tr("Replace"), tr("Connection"), tr("Field"),
                                 tr("Current"), tr("Imported") });
        _tree->setRootIsDecorated(true);
        _tree->setAlternatingRowColors(true);
        _tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        _tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        _tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        _tree->header()->setSectionResizeMode(3, QHeaderView::Stretch);
        _tree->header()->setSectionResizeMode(4, QHeaderView::Stretch);
        _tree->hide();
        layout->addWidget(_tree, 1);

        _statusLabel = new QLabel(this);
        _statusLabel->setWordWrap(true);
        layout->addWidget(_statusLabel);

        auto *buttons = new QDialogButtonBox(this);
        _applyButton = buttons->addButton(tr("Apply"), QDialogButtonBox::AcceptRole);
        auto *cancel = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
        layout->addWidget(buttons);

        VERIFY(connect(browse, SIGNAL(clicked()), this, SLOT(chooseFile())));
        VERIFY(connect(_loadButton, SIGNAL(clicked()), this, SLOT(loadBackup())));
        VERIFY(connect(_pathEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        VERIFY(connect(_passphraseEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        VERIFY(connect(_showPasswordsCheckBox, SIGNAL(toggled(bool)), this, SLOT(togglePasswords(bool))));
        VERIFY(connect(_applyButton, SIGNAL(clicked()), this, SLOT(apply())));
        VERIFY(connect(cancel, SIGNAL(clicked()), this, SLOT(reject())));

        updateOkState();
    }

    void ImportConnectionsDialog::chooseFile()
    {
        QString const file = QFileDialog::getOpenFileName(this, tr("Open backup"),
            _pathEdit->text(), tr("robomongo backup (*.json)"));

        if (!file.isEmpty())
            _pathEdit->setText(file);
    }

    void ImportConnectionsDialog::updateOkState()
    {
        _loadButton->setEnabled(!_pathEdit->text().trimmed().isEmpty()
                                && !_passphraseEdit->text().isEmpty());
        _applyButton->setEnabled(_tree && _tree->isVisible() && _entries.size() > 0);
    }

    QString ImportConnectionsDialog::secretOrMasked(const QString &secret, bool visible)
    {
        if (secret.isEmpty())
            return QString();
        return visible ? secret : MaskedSecret;
    }

    void ImportConnectionsDialog::loadBackup()
    {
        QFile file(_pathEdit->text().trimmed());
        if (!file.open(QIODevice::ReadOnly)) {
            _statusLabel->setText(tr("Could not open the backup file."));
            return;
        }

        QByteArray const envelope = file.readAll();
        file.close();

        backup::Contents contents;
        QString error;
        if (!backup::read(envelope, _passphraseEdit->text(), &contents, &error)) {
            _statusLabel->setText(tr("Could not read the backup: %1").arg(error));
            return;
        }

        _pendingShellScript = contents.shellScript;
        _groups = contents.connectionGroups;
        bool const hasScript = !contents.shellScript.isEmpty();
        _importShellScriptCheckBox->setEnabled(hasScript);
        _importShellScriptCheckBox->setChecked(hasScript && !ShellRc::exists());
        _importShellScriptCheckBox->setText(hasScript
            ? tr("Replace the shell startup script (%1 bytes)").arg(contents.shellScript.size())
            : tr("The backup has no shell startup script"));

        _conversations = QJsonArray();
        for (auto const &conversation : contents.conversations)
            _conversations.append(QJsonValue::fromVariant(conversation));

        SettingsManager const *settings = AppRegistry::instance().settingsManager();

        _entries.clear();
        for (auto const &map : contents.connections) {
            ImportedEntry entry;
            entry.map = QJsonObject::fromVariantMap(map);
            entry.displayName = map.value(QStringLiteral("connectionName")).toString();
            entry.host = map.value(QStringLiteral("serverHost")).toString();
            entry.port = QString::number(map.value(QStringLiteral("serverPort")).toInt());
            entry.userName = primaryUserName(map);

            // Matching: uuid first, then name+address, then address+user.
            QString const uuid = map.value(QStringLiteral("uuid")).toString();
            for (int i = 0; i < settings->connections().size(); ++i) {
                ConnectionSettings *existing = settings->connections().at(i);
                bool matches = false;

                if (!uuid.isEmpty() && existing->uuid() == uuid)
                    matches = true;
                else if (QString::fromStdString(existing->connectionName()) == entry.displayName
                         && QString::fromStdString(existing->getFullAddress()) ==
                            QStringLiteral("%1:%2").arg(entry.host, entry.port))
                    matches = true;
                else if (QString::fromStdString(existing->getFullAddress()) ==
                            QStringLiteral("%1:%2").arg(entry.host, entry.port)
                         && !entry.userName.isEmpty()
                         && existing->hasEnabledPrimaryCredential()
                         && QString::fromStdString(existing->primaryCredential()->userName()) ==
                            entry.userName)
                    matches = true;

                if (matches) {
                    entry.existingIndex = i;
                    break;
                }
            }

            _entries.append(entry);
        }

        if (_entries.isEmpty() && _conversations.isEmpty()) {
            _statusLabel->setText(tr("The backup does not contain connections or conversations."));
            return;
        }

        _tree->show();
        buildTree();
        updateOkState();

        int const conflicts = [this]() {
            int count = 0;
            for (auto const &entry : _entries)
                if (entry.existingIndex >= 0) ++count;
            return count;
        }();

        _statusLabel->setText(tr("%1 connections read: %2 already exist, %3 are new. "
                                 "Uncheck the ones you want to keep as they are.")
            .arg(_entries.size()).arg(conflicts).arg(_entries.size() - conflicts));
    }

    void ImportConnectionsDialog::buildTree()
    {
        _tree->clear();

        SettingsManager const *settings = AppRegistry::instance().settingsManager();
        bool const visible = _showPasswordsCheckBox->isChecked();

        for (int index = 0; index < _entries.size(); ++index) {
            ImportedEntry const &entry = _entries.at(index);
            QVariantMap const imported = entry.map.toVariantMap();

            ConnectionSettings const *existing = entry.existingIndex >= 0
                ? settings->connections().at(entry.existingIndex) : nullptr;
            QVariantMap const current = existing ? existing->toVariant().toMap() : QVariantMap();

            auto *item = new QTreeWidgetItem(_tree);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(0, existing ? Qt::Checked : Qt::Checked);
            item->setText(1, entry.displayName.isEmpty()
                ? QStringLiteral("%1:%2").arg(entry.host, entry.port) : entry.displayName);
            item->setText(2, existing ? QObject::tr("existing") : QObject::tr("new"));
            item->setData(0, Qt::UserRole, index);

            auto addRow = [&](const QString &field, const QString &currentValue,
                              const QString &importedValue) {
                if (currentValue == importedValue && currentValue.isEmpty())
                    return;

                auto *row = new QTreeWidgetItem(item);
                row->setText(2, field);
                row->setText(3, currentValue);
                row->setText(4, importedValue);
                if (currentValue != importedValue)
                    row->setForeground(4, QBrush(QColor(0x2e, 0x7d, 0x32)));
            };

            addRow(tr("Host"), current.value(QStringLiteral("serverHost")).toString(), entry.host);
            addRow(tr("Port"), QString::number(current.value(QStringLiteral("serverPort")).toInt()),
                   entry.port);
            addRow(tr("User"), primaryUserName(current), entry.userName);
            addRow(tr("Password"),
                   secretOrMasked(primaryPassword(current), visible),
                   secretOrMasked(primaryPassword(imported), visible));
            addRow(tr("Default database"),
                   current.value(QStringLiteral("defaultDatabase")).toString(),
                   imported.value(QStringLiteral("defaultDatabase")).toString());
            addRow(tr("TLS"),
                   current.value(QStringLiteral("ssl")).toMap()
                       .value(QStringLiteral("sslEnabled")).toBool() ? tr("yes") : tr("no"),
                   imported.value(QStringLiteral("ssl")).toMap()
                       .value(QStringLiteral("sslEnabled")).toBool() ? tr("yes") : tr("no"));
            addRow(tr("SSH host"),
                   current.value(QStringLiteral("ssh")).toMap()
                       .value(QStringLiteral("host")).toString(),
                   imported.value(QStringLiteral("ssh")).toMap()
                       .value(QStringLiteral("host")).toString());
        }

        _tree->expandAll();
    }

    void ImportConnectionsDialog::togglePasswords(bool)
    {
        if (_tree && _tree->isVisible())
            buildTree();
    }

    void ImportConnectionsDialog::apply()
    {
        SettingsManager *settings = AppRegistry::instance().settingsManager();

        // Groups must exist before the connections that reference them are added.
        for (auto const &map : _groups) {
            ConnectionGroup const group = ConnectionGroup::fromVariant(map);
            if (!group.uuid().isEmpty() && !SettingsManager::findGroup(group.uuid()))
                SettingsManager::addGroup(group);
        }
        for (auto const &group : SettingsManager::groups()) {
            if (!group.parentUuid().isEmpty() && !SettingsManager::findGroup(group.parentUuid()))
                SettingsManager::moveGroup(group.uuid(), QString(), group.order());
        }

        int replaced = 0;
        int added = 0;

        for (int i = 0; i < _tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *item = _tree->topLevelItem(i);
            if (item->checkState(0) != Qt::Checked)
                continue;

            int const index = item->data(0, Qt::UserRole).toInt();
            if (index < 0 || index >= _entries.size())
                continue;

            ImportedEntry const &entry = _entries.at(index);

            auto *connection = new ConnectionSettings(false);
            connection->fromVariant(entry.map.toVariantMap());

            if (entry.existingIndex >= 0 && entry.existingIndex < settings->connections().size()) {
                settings->replaceConnection(settings->connections().at(entry.existingIndex), connection);
                ++replaced;
            } else {
                SettingsManager::addConnection(connection);
                ++added;
            }
        }

        // Conversations are appended; identical ones would create a new file with
        // the same name, so the user can delete them from the AI dock if needed.
        int conversations = 0;
        int scriptRestored = 0;
        if (_importConversationsCheckBox->isChecked()) {
            ai::ConversationStore store(SettingsPaths::conversationsDir());
            for (auto const &value : _conversations) {
                QJsonObject const item = value.toObject();

                ai::Conversation conversation;
                conversation.name = item.value(QStringLiteral("name")).toString();
                conversation.database = item.value(QStringLiteral("database")).toString();
                conversation.collection = item.value(QStringLiteral("collection")).toString();
                conversation.serverAddress = item.value(QStringLiteral("serverAddress")).toString();
                conversation.createdAt = QDateTime::fromString(
                    item.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);

                for (auto const &messageValue : item.value(QStringLiteral("messages")).toArray()) {
                    QJsonObject const message = messageValue.toObject();
                    conversation.messages.append({
                        message.value(QStringLiteral("role")).toString(),
                        message.value(QStringLiteral("content")).toString(),
                        message.value(QStringLiteral("reasoning")).toString()
                    });
                }

                if (!conversation.messages.isEmpty()) {
                    QString error;
                    if (!store.save(conversation, &error).isEmpty())
                        ++conversations;
                }
            }
        }

        if (_importShellScriptCheckBox->isEnabled() && _importShellScriptCheckBox->isChecked()) {
            QString scriptError;
            bool const ok = ShellRc::write(_pendingShellScript, &scriptError);
            if (!ok) {
                QMessageBox::warning(this, tr("Restore connections"),
                    tr("Could not restore the shell startup script: %1").arg(scriptError));
            } else {
                ++scriptRestored;
            }
        }

        settings->save();

        _applied = (replaced + added + conversations + scriptRestored) > 0;

        QMessageBox::information(this, tr("Restore connections"),
            tr("Connections replaced: %1\nConnections added: %2\nConversations imported: %3"
               "\nShell script restored: %4")
                .arg(replaced).arg(added).arg(conversations)
                .arg(scriptRestored ? tr("yes") : tr("no")));

        accept();
    }
}
