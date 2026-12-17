#include "robomongo/gui/dialogs/MasterPasswordDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QRegExp>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/shell/ShellRc.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"
#include "robomongo/core/utils/QtUtils.h"

namespace Robomongo
{
    namespace
    {
        QByteArray readVaultFile()
        {
            QFile file(SettingsPaths::vaultFile());
            if (!file.open(QIODevice::ReadOnly))
                return QByteArray();

            return file.readAll();
        }

        QString strengthText(const QString &password)
        {
            if (password.isEmpty())
                return QString();

            int score = 0;
            if (password.size() >= 8) ++score;
            if (password.size() >= 12) ++score;
            if (password.size() >= 16) ++score;
            if (password.contains(QRegExp(QStringLiteral("[A-Z]")))) ++score;
            if (password.contains(QRegExp(QStringLiteral("[0-9]")))) ++score;
            if (password.contains(QRegExp(QStringLiteral("[^A-Za-z0-9]")))) ++score;

            if (score <= 2)
                return QObject::tr("Weak");
            if (score <= 4)
                return QObject::tr("Fair");
            return QObject::tr("Strong");
        }

        /**
         * @brief Verifies a password against the stored salt without decrypting.
         */
        bool keyMatchesSession(const QString &password)
        {
            QByteArray const salt = VaultSession::instance().salt();
            if (salt.isEmpty())
                return false;

            QString error;
            QByteArray candidate = vault::Vault::deriveKey(password, salt,
                                                           vault::Vault::DefaultN,
                                                           vault::Vault::DefaultR,
                                                           vault::Vault::DefaultP,
                                                           &error);
            if (candidate.isEmpty())
                return false;

            bool const equal = candidate == VaultSession::instance().key();
            vault::Vault::cleanse(candidate);
            return equal;
        }
    }

    MasterPasswordDialog::MasterPasswordDialog(Mode mode, QWidget *parent)
        : QDialog(parent),
        _mode(mode),
        _skipped(false),
        _infoLabel(nullptr),
        _errorLabel(nullptr),
        _passwordEdit(nullptr),
        _acceptButton(nullptr),
        _confirmEdit(nullptr),
        _autoLockCombo(nullptr),
        _strengthLabel(nullptr),
        _legacyScriptsLabel(nullptr)
    {
        setWindowTitle(_mode == Create
            ? tr("Protect your stored data")
            : tr("Master password"));
        setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
        setMinimumWidth(460);

        auto *layout = new QVBoxLayout(this);

        _infoLabel = new QLabel(this);
        _infoLabel->setWordWrap(true);
        _infoLabel->setTextFormat(Qt::RichText);
        layout->addWidget(_infoLabel);

        auto *form = new QFormLayout();

        _passwordEdit = new QLineEdit(this);
        _passwordEdit->setEchoMode(QLineEdit::Password);
        _passwordEdit->setPlaceholderText(
            tr("At least %1 characters").arg(MinPasswordLength));
        form->addRow(tr("Master password:"), _passwordEdit);

        if (_mode == Create) {
            _confirmEdit = new QLineEdit(this);
            _confirmEdit->setEchoMode(QLineEdit::Password);
            form->addRow(tr("Repeat password:"), _confirmEdit);

            _autoLockCombo = new QComboBox(this);
            _autoLockCombo->addItem(tr("Never"), 0);
            _autoLockCombo->addItem(tr("After 5 minutes"), 5);
            _autoLockCombo->addItem(tr("After 15 minutes"), 15);
            _autoLockCombo->addItem(tr("After 30 minutes"), 30);
            _autoLockCombo->addItem(tr("After 1 hour"), 60);
            _autoLockCombo->setCurrentIndex(2);   // 15 minutes
            form->addRow(tr("Auto-lock:"), _autoLockCombo);
        }

        layout->addLayout(form);

        if (_mode == Create) {
            _strengthLabel = new QLabel(this);
            _strengthLabel->setStyleSheet(QStringLiteral("color: palette(mid);"));
            layout->addWidget(_strengthLabel);
        }

        if (_mode == Create) {
            auto const legacy = ShellRc::legacyFiles();
            if (!legacy.isEmpty()) {
                auto *group = new QGroupBox(tr("Shell scripts found"), this);
                auto *groupLayout = new QVBoxLayout(group);

                _legacyScriptsLabel = new QLabel(tr(
                    "Import them into <code>%1</code>? They will be stored encrypted "
                    "with the master password, and the originals are left untouched. "
                    "This is offered only once.").arg(ShellRc::plainPath().toHtmlEscaped()),
                    group);
                _legacyScriptsLabel->setWordWrap(true);
                groupLayout->addWidget(_legacyScriptsLabel);

                for (auto const &file : legacy) {
                    QString label = tr("%1  (%2 lines, %3 bytes)")
                        .arg(file.path, QString::number(file.lines), QString::number(file.bytes));
                    if (file.empty)
                        label = tr("%1  (empty)").arg(file.path);

                    auto *check = new QCheckBox(label, group);
                    check->setProperty("legacyPath", file.path);
                    check->setChecked(!file.empty);
                    check->setEnabled(!file.empty);   // vacíos: sólo informativo
                    groupLayout->addWidget(check);

                    _legacyScriptChecks.append(check);
                }

                layout->addWidget(group);
            }
        }

        auto *warning = new QLabel(tr(
            "<span style='color:firebrick;'><b>There is no password recovery.</b></span> "
            "If you forget the master password the stored connections, credentials and "
            "saved AI conversations cannot be decrypted. Export a backup to keep a copy."),
            this);
        warning->setWordWrap(true);
        layout->addWidget(warning);

        _errorLabel = new QLabel(this);
        _errorLabel->setWordWrap(true);
        _errorLabel->setStyleSheet(QStringLiteral("color:firebrick;"));
        _errorLabel->hide();
        layout->addWidget(_errorLabel);

        auto *buttons = new QDialogButtonBox(this);

        if (_mode == Create) {
            auto *skipButton = buttons->addButton(tr("Not now"), QDialogButtonBox::RejectRole);
            _acceptButton = buttons->addButton(tr("Protect data"), QDialogButtonBox::AcceptRole);
            _acceptButton->setDefault(true);

            VERIFY(connect(skipButton, &QPushButton::clicked, this, [this]() {
                _skipped = true;
                reject();
            }));
            VERIFY(connect(_acceptButton, &QPushButton::clicked, this, &QDialog::accept));
        } else {
            auto *cancel = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
            _acceptButton = buttons->addButton(tr("Unlock"), QDialogButtonBox::AcceptRole);
            _acceptButton->setDefault(true);
            VERIFY(connect(cancel, &QPushButton::clicked, this, &QDialog::reject));
            VERIFY(connect(_acceptButton, &QPushButton::clicked, this, &QDialog::accept));
        }

        layout->addWidget(buttons);

        VERIFY(connect(_passwordEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));
        if (_confirmEdit)
            VERIFY(connect(_confirmEdit, SIGNAL(textChanged(QString)), this, SLOT(updateOkState())));

        updateOkState();
        _passwordEdit->setFocus();
    }

    void MasterPasswordDialog::setInfoText(const QString &html)
    {
        _infoLabel->setText(html);
    }

    void MasterPasswordDialog::setErrorText(const QString &text)
    {
        _errorLabel->setText(text);
        _errorLabel->setVisible(!text.isEmpty());
    }

    QStringList MasterPasswordDialog::selectedLegacyScripts() const
    {
        QStringList selected;
        for (auto *check : _legacyScriptChecks) {
            if (check->isChecked() && check->isEnabled())
                selected << check->property("legacyPath").toString();
        }
        return selected;
    }

    QString MasterPasswordDialog::password() const
    {
        return _passwordEdit->text();
    }

    int MasterPasswordDialog::autoLockMinutes() const
    {
        return _autoLockCombo ? _autoLockCombo->currentData().toInt() : 0;
    }

    void MasterPasswordDialog::updateOkState()
    {
        QString const password = _passwordEdit->text();

        if (_strengthLabel)
            _strengthLabel->setText(password.isEmpty()
                ? QString()
                : tr("Password strength: %1").arg(strengthText(password)));

        bool valid = password.size() >= MinPasswordLength;

        if (_mode == Create && _confirmEdit)
            valid = valid && password == _confirmEdit->text();

        if (_acceptButton)
            _acceptButton->setEnabled(valid);

        // La importación sólo se puede elegir con una contraseña válida.
        for (auto *check : _legacyScriptChecks) {
            if (!check->property("legacyPath").toString().isEmpty())
                check->setEnabled(valid && check->text().indexOf(tr("(empty)")) < 0);
        }
        if (_legacyScriptsLabel)
            _legacyScriptsLabel->setEnabled(valid);
    }

    bool MasterPasswordDialog::unlockVault(QWidget *parent, QByteArray *key,
                                           QByteArray *salt, QByteArray *plaintext)
    {
        QByteArray const envelope = readVaultFile();
        if (envelope.isEmpty()) {
            // No vault: nothing to unlock.
            return true;
        }

        QString lastError;
        while (true) {
            MasterPasswordDialog dialog(MasterPasswordDialog::Verify, parent);
            dialog.setWindowTitle(tr("Unlock robomongo"));
            dialog.setInfoText(tr("Enter the master password to open your stored connections."));
            dialog.setErrorText(lastError);

            if (dialog.exec() != QDialog::Accepted)
                return false;

            QString error;
            QByteArray decrypted;
            QString format;
            if (vault::Vault::open(envelope, dialog.password(), &decrypted, &format, &error)) {
                if (key)
                    *key = vault::Vault::deriveKey(dialog.password(), vault::Vault::kdfSalt(envelope),
                                                   vault::Vault::DefaultN, vault::Vault::DefaultR,
                                                   vault::Vault::DefaultP, &error);
                if (salt)
                    *salt = vault::Vault::kdfSalt(envelope);
                if (plaintext)
                    *plaintext = decrypted;
                return true;
            }

            lastError = tr("Wrong password, please try again.");
        }
    }

    bool MasterPasswordDialog::promptCreate(QWidget *parent, const QString &migratedFrom,
                                            const QString &details, QByteArray *key,
                                            QByteArray *salt, int *autoLockMinutes,
                                            QStringList *legacyScripts)
    {
        MasterPasswordDialog dialog(MasterPasswordDialog::Create, parent);

        QString info = tr("Your connections, credentials and saved AI conversations are stored "
                          "unencrypted on this computer.");
        if (!migratedFrom.isEmpty()) {
            info = tr("Data imported from <code>%1</code>.<br/>%2")
                .arg(migratedFrom.toHtmlEscaped(), info);
        }
        if (!details.isEmpty())
            info += QStringLiteral("<br/><br/>") + details;

        info += tr("<br/><br/>Set a master password to encrypt everything on disk.");
        dialog.setInfoText(info);

        if (dialog.exec() != QDialog::Accepted) {
            if (autoLockMinutes)
                *autoLockMinutes = -1;   // skipped
            return false;
        }

        QByteArray const newSalt = vault::Vault::randomBytes(vault::Vault::SaltLength);
        QString error;
        QByteArray derived = vault::Vault::deriveKey(dialog.password(), newSalt,
                                                     vault::Vault::DefaultN,
                                                     vault::Vault::DefaultR,
                                                     vault::Vault::DefaultP,
                                                     &error);
        if (derived.isEmpty())
            return false;

        if (key)
            *key = derived;
        else
            vault::Vault::cleanse(derived);

        if (salt)
            *salt = newSalt;

        if (autoLockMinutes)
            *autoLockMinutes = dialog.autoLockMinutes();

        if (legacyScripts)
            *legacyScripts = dialog.selectedLegacyScripts();

        return true;
    }

    bool MasterPasswordDialog::verifyMasterPassword(QWidget *parent)
    {
        if (!SettingsPaths::hasVault()) {
            // Without a master password there is nothing to verify.
            return true;
        }

        // Fast path: the session already holds a key.
        if (VaultSession::instance().isUnlocked()) {
            QString lastError;
            while (true) {
                MasterPasswordDialog dialog(MasterPasswordDialog::Verify, parent);
                dialog.setInfoText(tr("Confirm the master password to continue."));
                dialog.setErrorText(lastError);

                if (dialog.exec() != QDialog::Accepted)
                    return false;

                if (keyMatchesSession(dialog.password()))
                    return true;

                lastError = tr("Wrong password, please try again.");
            }
        }

        QByteArray key;
        QByteArray salt;
        QByteArray plaintext;
        return unlockVault(parent, &key, &salt, &plaintext);
    }
}
