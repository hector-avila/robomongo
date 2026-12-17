#pragma once

#include <QDialog>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
QT_END_NAMESPACE

namespace Robomongo
{
    /**
     * @brief Exports the stored connections (and optionally the AI
     *        conversations) into an encrypted backup file.
     *
     * The backup is always encrypted with a passphrase chosen at export time:
     * there is no plaintext export. When a master password is configured, it is
     * requested first so only the owner can produce the backup.
     */
    class ExportConnectionsDialog : public QDialog
    {
        Q_OBJECT

    public:
        static constexpr int MinPassphraseLength = 8;

        explicit ExportConnectionsDialog(QWidget *parent = nullptr);

    private Q_SLOTS:
        void updateOkState();
        void chooseFile();
        void doExport();

    private:
        QLineEdit *_pathEdit;
        QLineEdit *_passphraseEdit;
        QLineEdit *_confirmEdit;
        QCheckBox *_includePasswordsCheckBox;
        QCheckBox *_includeConversationsCheckBox;
        QCheckBox *_includeShellScriptCheckBox;
        QLabel *_statusLabel;
        QPushButton *_exportButton;
    };
}
