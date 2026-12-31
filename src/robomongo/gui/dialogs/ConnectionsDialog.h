#pragma once

#include <QDialog>
#include <QSet>
#include <QStringList>
#include <QTreeWidget>

#include "robomongo/core/Core.h"

QT_BEGIN_NAMESPACE
class QAction;
class QLineEdit;
class QPushButton;
class QTimer;
QT_END_NAMESPACE

namespace Robomongo
{
    class ConnectionListWidgetItem;
    class ConnectionsTreeWidget;
    class SettingsManager;
    class ConnectionSettings;

    /**
     * @brief Dialog allows select/edit/add/delete connections.
     *
     * Connections can be organized into a tree of groups; the tree only exists
     * in this dialog.
     */
    class ConnectionsDialog : public QDialog
    {
        Q_OBJECT

    public:
        ConnectionsDialog(SettingsManager *manager, bool checkForImported, QWidget *parent = 0);
        ~ConnectionsDialog();

        /**
         * @brief ConnectionSettings, that was selected after pressing on
         * "Connect" button
         */
        ConnectionSettings *selectedConnection() const { return _selectedConnection; }

    public Q_SLOTS:
        /**
         * @brief This function is called when user clicks on "Connect" button.
         */
        void accept() override;

        /**
        * @brief Called when "Cancel" button clicked.
        */
        void reject() override;

        /** Rebuild the tree from the current settings. */
        void refreshList();

    private Q_SLOTS:
        void linkActivated(const QString &link);

        /** Export the stored connections into an encrypted backup. */
        void exportConnections();

        /** Restore connections from an encrypted backup. */
        void restoreConnections();

        void addConnection();
        void addGroup();
        void edit();
        void renameCurrent();
        void toggleFavorite(bool checked);
        void itemChanged(QTreeWidgetItem *item, int column);
        void remove();
        void clone();
        void itemDoubleClicked(QTreeWidgetItem *item, int column);
        void currentItemChanged(QTreeWidgetItem *current, QTreeWidgetItem *previous);
        void itemExpanded(QTreeWidgetItem *item);
        void itemCollapsed(QTreeWidgetItem *item);
        void applyFilter();
        void handleDrop(const QStringList &sources, const QString &targetUuid,
                        bool targetIsGroup, int position);

    protected:
        void keyPressEvent(QKeyEvent *event) override;

    private:
        /** Rebuilds the whole tree, optionally selecting nodes by uuid. */
        void rebuildTree(const QStringList &selectUuids = QStringList());

        /** Group that should receive a new connection/group. */
        QString targetGroupUuid() const;

        /** A connection or group that shares the same parent. */
        struct SiblingNode
        {
            bool isGroup = false;
            QString uuid;
            int order = 0;
            int index = 0;   // original position, used for legacy data
        };

        /** Connections and groups of a parent, in the user-defined order. */
        QList<SiblingNode> siblingsOf(const QString &parentUuid) const;
        int nextOrder(const QString &parentUuid) const;
        int connectionCountInSubtree(const QString &groupUuid) const;
        int groupCountInSubtree(const QString &groupUuid) const;

        void collectExpandedGroups(QTreeWidgetItem *item, QSet<QString> *expanded) const;
        QTreeWidgetItem *findItemByUuid(QTreeWidgetItem *item, const QString &uuid) const;
        bool connectionMatches(ConnectionListWidgetItem *item, const QString &text) const;
        bool filterItem(QTreeWidgetItem *item, const QString &text);
        void setSubtreeHidden(QTreeWidgetItem *item, bool hidden);
        void updateConnectState();
        void updateFavoriteAction();
        QList<ConnectionSettings *> connectionsInGroupSubtree(const QString &groupUuid) const;
        void saveExpandedGroups();
        void pruneExpandedGroups();

        /**
         * @brief ConnectionSettings, that was selected after pressing on
         * "Connect" button
         */
        ConnectionSettings *_selectedConnection = nullptr;

        /**
         * @brief Main list widget
         */
        ConnectionsTreeWidget *_listWidget;

        /** Filter box above the tree. */
        QLineEdit *_filterEdit = nullptr;
        QTimer *_filterTimer = nullptr;

        /** Button box "Connect" button. */
        QPushButton *_connectButton = nullptr;

        /** Checkable action that marks connections as favorites. */
        QAction *_favoriteAction = nullptr;

        /**
         * @brief Settings manager
         */
        SettingsManager *_settingsManager;

        bool _checkForImported;

        /** True while the tree is being rebuilt, to ignore itemChanged(). */
        bool _updatingTree = false;

        /** Groups that are expanded, persisted across dialog sessions. */
        QSet<QString> _expandedGroups;
    };

    class ConnectionsTreeWidget : public QTreeWidget
    {
        Q_OBJECT
    public:
        /** Mirrors QAbstractItemView::DropIndicatorPosition (protected there). */
        enum DropPosition
        {
            DropOnItem = 0,
            DropAbove,
            DropBelow,
            DropOnViewport
        };

        ConnectionsTreeWidget();

    Q_SIGNALS:
        /**
         * @brief Emitted instead of letting Qt move items: the dialog applies
         *        the change to the model and rebuilds the tree.
         */
        void dropRequested(const QStringList &sources, const QString &targetUuid,
                           bool targetIsGroup, int position);

    protected:
        void dropEvent(QDropEvent *event) override;
    };
}
