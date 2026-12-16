#pragma once

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QPushButton;
class QTreeWidget;
QT_END_NAMESPACE

namespace Robomongo
{
    namespace ai
    {
        class ConversationStore;
    }

    /**
     * @brief Lists saved AI conversations and lets the user load or delete them.
     *
     * Conversations are filtered by database + collection by default, so a
     * conversation captured on one environment can be opened on the same
     * collection of another environment.
     */
    class AiConversationsDialog : public QDialog
    {
        Q_OBJECT

    public:
        AiConversationsDialog(ai::ConversationStore *store,
                              const QString &database,
                              const QString &collection,
                              QWidget *parent = nullptr);

        /**
         * @brief Path of the selected conversation after a successful load.
         */
        QString selectedFilePath() const { return _selectedFilePath; }

    private Q_SLOTS:
        void ui_reload();
        void ui_loadSelected();
        void ui_deleteSelected();
        void ui_selectionChanged();

    private:
        QString currentFilePath() const;

        ai::ConversationStore *_store;
        QString _database;
        QString _collection;

        QCheckBox *_showAllCheckBox;
        QTreeWidget *_tree;
        QPushButton *_loadButton;
        QPushButton *_deleteButton;
        QString _selectedFilePath;
    };
}
