#pragma once

#include <QByteArray>
#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QVariantMap>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
QT_END_NAMESPACE

namespace Robomongo
{
    /**
     * @brief Restores a connection backup, with a per connection conflict table.
     *
     * When an imported connection matches an existing one, the user decides
     * whether to replace it, and can compare the current and imported values
     * (including passwords, hidden by default) before applying.
     */
    class ImportConnectionsDialog : public QDialog
    {
        Q_OBJECT

    public:
        explicit ImportConnectionsDialog(QWidget *parent = nullptr);

        /** True when at least one connection/conversation was applied. */
        bool applied() const { return _applied; }

    private Q_SLOTS:
        void chooseFile();
        void loadBackup();
        void updateOkState();
        void togglePasswords(bool visible);
        void apply();

    private:
        struct ImportedEntry
        {
            QJsonObject map;
            QString displayName;
            QString host;
            QString port;
            QString userName;
            int existingIndex = -1;   // index in the settings list, -1 = new
        };

        void buildTree();
        static QString secretOrMasked(const QString &secret, bool visible);

        QLineEdit *_pathEdit;
        QLineEdit *_passphraseEdit;
        QCheckBox *_showPasswordsCheckBox;
        QCheckBox *_importConversationsCheckBox;
        QCheckBox *_importShellScriptCheckBox;
        QLabel *_statusLabel;
        QPushButton *_loadButton;
        QPushButton *_applyButton;
        QTreeWidget *_tree;

        bool _applied;
        QByteArray _pendingShellScript;
        QJsonArray _conversations;
        QList<QVariantMap> _groups;
        QList<ImportedEntry> _entries;
    };
}
