#pragma once

#include <QByteArray>
#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
QT_END_NAMESPACE

namespace Robomongo
{
    /**
     * @brief Dialog used to create, verify or change the master password.
     *
     * It never stores the password: callers derive the key and hand it to
     * VaultSession.
     */
    class MasterPasswordDialog : public QDialog
    {
        Q_OBJECT

    public:
        enum Mode
        {
            Create,     ///< new password + confirmation + auto-lock
            Verify      ///< ask the current password to authorise an action
        };

        static constexpr int MinPasswordLength = 8;

        explicit MasterPasswordDialog(Mode mode, QWidget *parent = nullptr);

        QString password() const;
        int autoLockMinutes() const;

        /** True when the user pressed "Not now" (Create mode only). */
        bool skipped() const { return _skipped; }

        void setInfoText(const QString &html);
        void setErrorText(const QString &text);

        /**
         * @brief Unlocks an existing vault, looping until the password is right
         *        or the user cancels.
         * @return false when cancelled (the caller should exit).
         */
        static bool unlockVault(QWidget *parent, QByteArray *key, QByteArray *salt,
                                QByteArray *plaintext);

        /**
         * @brief Legacy shell scripts the user can import (checkbox per file).
         */
        QStringList selectedLegacyScripts() const;

        /**
         * @brief Shows the "protect your data" screen after an import.
         * @param migratedFrom legacy directory (informational), may be empty.
         * @return true when the user created a master password.
         */
        static bool promptCreate(QWidget *parent, const QString &migratedFrom,
                                 const QString &details, QByteArray *key,
                                 QByteArray *salt, int *autoLockMinutes,
                                 QStringList *legacyScripts = nullptr);

        /**
         * @brief Asks for the current master password (authorisation step).
         */
        static bool verifyMasterPassword(QWidget *parent);

    private Q_SLOTS:
        void updateOkState();

    private:
        Mode _mode;
        bool _skipped;

        QLabel *_infoLabel;
        QLabel *_errorLabel;
        QLineEdit *_passwordEdit;
        QPushButton *_acceptButton;
        QLineEdit *_confirmEdit;
        QComboBox *_autoLockCombo;
        QLabel *_strengthLabel;

        // Importación de scripts legacy (sólo en modo Create)
        QList<QCheckBox *> _legacyScriptChecks;
        QLabel *_legacyScriptsLabel;
    };
}
