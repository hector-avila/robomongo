#include "robomongo/gui/dialogs/ExportConnectionsDialog.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QVariantMap>
#include <QVariantList>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/shell/ShellRc.h"
#include "robomongo/core/vault/ConnectionsBackup.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/gui/dialogs/MasterPasswordDialog.h"

namespace Robomongo
{
    ExportConnectionsDialog::ExportConnectionsDialog(QWidget *parent)
        : QDialog(parent),
        _pathEdit(nullptr),
        _passphraseEdit(nullptr),
        _confirmEdit(nullptr),
        _includePasswordsCheckBox(nullptr),
        _includeConversationsCheckBox(nullptr),
        _includeShellScriptCheckBox(nullptr),
        _statusLabel(nullptr),
        _exportButton(nullptr)
    {
        setWindowTitle(tr("Export connections"));
        setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
        setMinimumWidth(560);

        auto *layout = new QVBoxLayout(this);

        auto *intro = new QLabel(tr(
            "The backup is always encrypted with the passphrase you choose here. "
            "The file can be restored on another computer with that passphrase."), this);
        intro->setWordWrap(true);
        layout->addWidget(intro);

        auto *form = new QFormLayout();

        auto *pathRow = new QWidget(this);
        auto *pathLayout = new QHBoxLayout(pathRow);
        pathLayout->setContentsMargins(0, 0, 0, 0);
        _pathEdit = new QLineEdit(pathRow);
        QString const defaultName = QStringLiteral("%1/robomongo-backup-%2.json")
            .arg(QDir::homePath(),
                 QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd")));
        _pathEdit->setText(defaultName);
        pathLayout->addWidget(_pathEdit, 1);
        auto *browse = new QPushButton(tr("Browse..."), pathRow);
        pathLayout->addWidget(browse);
        form->addRow(tr("File:"), pathRow);

        _passphraseEdit = new QLineEdit(this);
        _passphraseEdit->setEchoMode(QLineEdit::Password);
        _passphraseEdit->setPlaceholderText(tr("At least %1 characters").arg(MinPassphraseLength));
        form->addRow(tr("Backup passphrase:"), _passphraseEdit);

        _confirmEdit = new QLineEdit(this);
        _confirmEdit->setEchoMode(QLineEdit::Password);
        form->addRow(tr("Repeat passphrase:"), _confirmEdit);

        layout->addLayout(form);

        _includePasswordsCheckBox = new QCheckBox(tr("Include connection passwords"), this);
        _includePasswordsCheckBox->setChecked(true);
        _includePasswordsCheckBox->setToolTip(tr(
            "Without passwords the backup can still restore hosts, users and settings."));
        layout->addWidget(_includePasswordsCheckBox);

        _includeConversationsCheckBox = new QCheckBox(
            tr("Include saved AI conversations"), this);
        layout->addWidget(_includeConversationsCheckBox);

        _includeShellScriptCheckBox = new QCheckBox(
            tr("Include the shell startup script (rc.js)"), this);
        _includeShellScriptCheckBox->setToolTip(tr(
            "The script is stored encrypted inside the backup, like the rest of the data."));
        _includeShellScriptCheckBox->setEnabled(ShellRc::exists());
        layout->addWidget(_includeShellScriptCheckBox);

        auto *warning = new QLabel(tr(
            "Anyone with this file and the passphrase can read the exported credentials."), this);
        warning->setWordWrap(true);
        warning->setStyleSheet(QStringLiteral("color: palette(mid);"));
        layout->addWidget(warning);

        _statusLabel = new QLabel(this);
        _statusLabel->setWordWrap(true);
        layout->addWidget(_statusLabel);

        auto *buttons = new QDialogButtonBox(this);
        _exportButton = buttons->addButton(tr("Export"), QDialogButtonBox::AcceptRole);
        _exportButton->setDefault(true);
        auto *cancel = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
        layout->addWidget(buttons);

        VERIFY(connect(_pathEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        VERIFY(connect(_passphraseEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        VERIFY(connect(_confirmEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        VERIFY(connect(browse, SIGNAL(clicked()), this, SLOT(chooseFile())));
        VERIFY(connect(_exportButton, SIGNAL(clicked()), this, SLOT(doExport())));
        VERIFY(connect(cancel, SIGNAL(clicked()), this, SLOT(reject())));

        updateOkState();
    }

    void ExportConnectionsDialog::updateOkState()
    {
        bool const valid = !_pathEdit->text().trimmed().isEmpty()
            && _passphraseEdit->text().size() >= MinPassphraseLength
            && _passphraseEdit->text() == _confirmEdit->text();

        _exportButton->setEnabled(valid);

        if (!_confirmEdit->text().isEmpty() && _passphraseEdit->text() != _confirmEdit->text())
            _statusLabel->setText(tr("The passphrases do not match."));
        else
            _statusLabel->clear();
    }

    void ExportConnectionsDialog::chooseFile()
    {
        QString const file = QFileDialog::getSaveFileName(this, tr("Save backup"),
            _pathEdit->text(), tr("robomongo backup (*.json)"));

        if (!file.isEmpty())
            _pathEdit->setText(file);
    }

    void ExportConnectionsDialog::doExport()
    {
        // Owner check: with a master password configured, ask for it first.
        if (!MasterPasswordDialog::verifyMasterPassword(this))
            return;

        SettingsManager *settings = AppRegistry::instance().settingsManager();

        QString error;
        QByteArray const envelope = backup::create(
            *settings,
            SettingsPaths::conversationsDir(),
            _includePasswordsCheckBox->isChecked(),
            _includeConversationsCheckBox->isChecked(),
            _includeShellScriptCheckBox->isChecked(),
            _passphraseEdit->text(),
            &error);

        if (envelope.isEmpty()) {
            QMessageBox::warning(this, tr("Export connections"),
                tr("Could not encrypt the backup: %1").arg(error));
            return;
        }

        QString const path = _pathEdit->text().trimmed();
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            QMessageBox::warning(this, tr("Export connections"),
                tr("Could not write %1").arg(path));
            return;
        }

        file.write(envelope);
        file.close();

        QMessageBox::information(this, tr("Export connections"),
            tr("Backup written to:\n%1\n\nKeep the passphrase safe: it is not stored anywhere.")
                .arg(QFileInfo(path).absoluteFilePath()));

        accept();
    }
}
