#include "robomongo/gui/dialogs/ConnectionsDialog.h"

#include <QPushButton>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QAction>
#include <QMessageBox>
#include <QLabel>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QTreeWidgetItem>
#include <QKeyEvent>
#include <QApplication>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QDropEvent>
#include <QInputDialog>
#include <QLineEdit>
#include <QTimer>
#include <QUuid>
#include <QHash>
#include <QSet>
#include <QSignalBlocker>
#include <QSettings>

#include <algorithm>
#include <functional>
#include <memory>

#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/ReplicaSetSettings.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/gui/dialogs/ExportConnectionsDialog.h"
#include "robomongo/gui/dialogs/ImportConnectionsDialog.h"
#include "robomongo/core/settings/SslSettings.h"
#include "robomongo/core/settings/SshSettings.h"
#include "robomongo/core/settings/CredentialSettings.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/gui/GuiRegistry.h"
#include "robomongo/gui/dialogs/ConnectionDialog.h"
#include "robomongo/gui/MainWindow.h"
#include "robomongo/utils/common.h"

namespace
{
    enum ItemKind
    {
        ConnectionKind = 0,
        GroupKind = 1
    };

    constexpr int KindRole = Qt::UserRole + 10;
    constexpr int UuidRole = Qt::UserRole + 11;
    constexpr int NameRole = Qt::UserRole + 12;
    constexpr int FavoriteRole = Qt::UserRole + 13;

    bool isGroupItem(QTreeWidgetItem *item)
    {
        return item && item->data(0, KindRole).isValid()
            && item->data(0, KindRole).toInt() == GroupKind;
    }

    bool isConnectionItem(QTreeWidgetItem *item)
    {
        return item && item->data(0, KindRole).isValid()
            && item->data(0, KindRole).toInt() == ConnectionKind;
    }
}

namespace Robomongo
{
    /* ------------------------ ConnectionListWidgetItem ------------------------ */

    /**
     * @brief Simple ListWidgetItem that has several convenience methods.
     */
    class ConnectionListWidgetItem : public QTreeWidgetItem
    {
    public:
        /**
         * @brief Creates ConnectionListWidgetItem with specified ConnectionSettings
         */
        ConnectionListWidgetItem(ConnectionSettings *connection)
        {
            setData(0, KindRole, ConnectionKind);
            setFlags(flags() | Qt::ItemIsEditable);
            setConnection(connection);
        }

        /**
         * @brief Returns attached ConnectionSettings.
         */
        ConnectionSettings *connection() { return _connection; }

        /**
         * @brief Attach ConnectionSettings to this item
         */
        void setConnection(ConnectionSettings *connection)
        {
            _connection = connection;
            setData(0, UuidRole, _connection->uuid());

            if (_connection->isReplicaSet()) {
                setIcon(0, GuiRegistry::instance().replicaSetIcon());
                setText(0, QtUtils::toQString(_connection->connectionName()));
                auto const repSetSize = _connection->replicaSetSettings()->members().size();
                auto addrText = QString::number(repSetSize) + ((repSetSize > 1) ? " nodes" : " node");
                if (!_connection->replicaSetSettings()->members().empty()) {
                    addrText += QString::fromStdString(" (" + _connection->replicaSetSettings()->members().front() + ")");
                }
                setText(1, addrText);
            }
            else {
                setIcon(0, GuiRegistry::instance().serverIcon());
                setText(0, QtUtils::toQString(_connection->connectionName()));
                setText(1, QtUtils::toQString(_connection->getFullAddress()));
            }

            if (_connection->imported()) {
                setIcon(0, GuiRegistry::instance().serverImportedIcon());
            }

            // Header "Attributes" (column[2])
            setText(2, _connection->isReplicaSet() ? "Replica Set" : "");

            if (_connection->sslSettings()->sslEnabled())
                setText(2, text(2) + (text(2).isEmpty() ? "TLS" : ", TLS"));

            if (!_connection->isReplicaSet() && _connection->sshSettings()->enabled())
                setText(2, text(2) + (text(2).isEmpty() ? "SSH" : ", SSH"));

            // Header "Auth. Database/User" (column[3])
            if (_connection->hasEnabledPrimaryCredential()) {
                auto primaryCredential { _connection->primaryCredential() };
                auto const authString =
                    QString("%1 / %2").arg(QtUtils::toQString(primaryCredential->databaseName()))
                                      .arg(QtUtils::toQString(primaryCredential->userName()));
                setText(3, authString + "    ");
                setIcon(3, GuiRegistry::instance().keyIcon());
            }
            else {
                setIcon(3, QIcon());
                setText(3, "");
            }

            setData(0, FavoriteRole, _connection->favorite());
        }

    private:
        ConnectionSettings *_connection;
    };

    /* ---------------------------- GroupListWidgetItem -------------------------- */

    class GroupListWidgetItem : public QTreeWidgetItem
    {
    public:
        explicit GroupListWidgetItem(const ConnectionGroup &group)
            : _group(group)
        {
            setData(0, KindRole, GroupKind);
            setData(0, UuidRole, group.uuid());
            setData(0, NameRole, group.name());
            setIcon(0, GuiRegistry::instance().folderIcon());
            setText(0, group.name());
            setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }

        const ConnectionGroup &group() const { return _group; }

        void updateGroup(const ConnectionGroup &group)
        {
            _group = group;
            setData(0, UuidRole, group.uuid());
            setData(0, NameRole, group.name());
        }

    private:
        ConnectionGroup _group;
    };

    /* ------------------------ FavoriteItemDelegate ------------------------ */

    /**
     * @brief Draws the favorite star right after the connection name.
     */
    class FavoriteItemDelegate : public QStyledItemDelegate
    {
    public:
        explicit FavoriteItemDelegate(QObject *parent = nullptr)
            : QStyledItemDelegate(parent)
        {
        }

        void paint(QPainter *painter, const QStyleOptionViewItem &option,
                   const QModelIndex &index) const override
        {
            QStyledItemDelegate::paint(painter, option, index);

            if (index.column() != 0 || !index.data(FavoriteRole).toBool())
                return;

            QIcon const icon = GuiRegistry::instance().favoriteIcon();
            if (icon.isNull())
                return;

            QStyleOptionViewItem opt(option);
            initStyleOption(&opt, index);

            QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
            QRect const textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);

            int const iconSize = 16;
            int const gap = 4;
            int x = textRect.left() + opt.fontMetrics.horizontalAdvance(opt.text) + gap;
            int const y = opt.rect.top() + (opt.rect.height() - iconSize) / 2;

            int const maxRight = opt.rect.right() - 4;
            if (x + iconSize > maxRight)
                x = maxRight - iconSize;
            if (x < textRect.left())
                x = textRect.left();

            icon.paint(painter, QRect(x, y, iconSize, iconSize));
        }
    };

    /* ------------------------ ConnectionsDialog ------------------------ */

    ConnectionsDialog::ConnectionsDialog(SettingsManager *settingsManager, bool checkForImported, QWidget *parent)
        : QDialog(parent), _settingsManager(settingsManager), _checkForImported(checkForImported)
    {
        setWindowIcon(GuiRegistry::instance().connectIcon());
        setWindowTitle("MongoDB Connections");

        // Remove help button (?)
        setWindowFlags(this->windowFlags() & ~Qt::WindowContextHelpButtonHint);

        QIcon const editIcon = QIcon::fromTheme(QStringLiteral("document-edit"),
            qApp->style()->standardIcon(QStyle::SP_FileDialogInfoView));
        QIcon const cloneIcon = QIcon::fromTheme(QStringLiteral("edit-copy"),
            qApp->style()->standardIcon(QStyle::SP_FileIcon));
        QIcon const removeIcon(QStringLiteral(":/robomongo/icons/delete.png"));
        QIcon const exportIcon = GuiRegistry::instance().saveIcon();
        QIcon const restoreIcon = GuiRegistry::instance().openIcon();

        QAction *addAction = new QAction(GuiRegistry::instance().plusIcon(), "&Add Connection...", this);
        addAction->setToolTip(tr("Add a new connection"));
        VERIFY(connect(addAction, SIGNAL(triggered()), this, SLOT(addConnection())));

        QAction *addGroupAction = new QAction(GuiRegistry::instance().folderIcon(), "Add &Group...", this);
        addGroupAction->setToolTip(tr("Create a group for connections"));
        VERIFY(connect(addGroupAction, SIGNAL(triggered()), this, SLOT(addGroup())));

        QAction *editAction = new QAction(editIcon, "&Edit...", this);
        editAction->setToolTip(tr("Edit the selected connection or rename a group"));
        VERIFY(connect(editAction, SIGNAL(triggered()), this, SLOT(edit())));

        QAction *renameAction = new QAction(tr("&Rename"), this);
        renameAction->setToolTip(tr("Rename the selected connection in place (F2)"));
        VERIFY(connect(renameAction, SIGNAL(triggered()), this, SLOT(renameCurrent())));

        _favoriteAction = new QAction(GuiRegistry::instance().favoriteIcon(), tr("&Favorite"), this);
        _favoriteAction->setCheckable(true);
        _favoriteAction->setToolTip(tr("Add or remove the selected connections from favorites"));
        VERIFY(connect(_favoriteAction, SIGNAL(triggered(bool)), this, SLOT(toggleFavorite(bool))));

        QAction *cloneAction = new QAction(cloneIcon, "&Clone...", this);
        cloneAction->setToolTip(tr("Duplicate the selected connection"));
        VERIFY(connect(cloneAction, SIGNAL(triggered()), this, SLOT(clone())));

        QAction *exportAction = new QAction(exportIcon, tr("&Export..."), this);
        exportAction->setToolTip(tr("Export an encrypted backup of the connections"));
        VERIFY(connect(exportAction, SIGNAL(triggered()), this, SLOT(exportConnections())));

        QAction *restoreAction = new QAction(restoreIcon, tr("&Restore..."), this);
        restoreAction->setToolTip(tr("Restore connections from an encrypted backup"));
        VERIFY(connect(restoreAction, SIGNAL(triggered()), this, SLOT(restoreConnections())));

        QAction *removeAction = new QAction(removeIcon, "&Remove...", this);
        removeAction->setToolTip(tr("Remove the selected connection or group"));
        VERIFY(connect(removeAction, SIGNAL(triggered()), this, SLOT(remove())));

        _listWidget = new ConnectionsTreeWidget;
        _listWidget->setItemDelegate(new FavoriteItemDelegate(_listWidget));
        GuiRegistry::instance().setAlternatingColor(_listWidget);
#if defined(Q_OS_MAC)
        _listWidget->setAttribute(Qt::WA_MacShowFocusRect, false);
#endif
        _listWidget->setIndentation(12);

        QStringList colums;
        colums << "Name" << "Address" << "Attributes" << "Auth. Database / User";
        _listWidget->setHeaderLabels(colums);
#if (QT_VERSION >= QT_VERSION_CHECK(5, 0, 0))
        _listWidget->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        _listWidget->header()->setSectionResizeMode(1, QHeaderView::Stretch);
        _listWidget->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        _listWidget->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
#endif
        _listWidget->setContextMenuPolicy(Qt::ActionsContextMenu);
        _listWidget->addAction(addAction);
        _listWidget->addAction(addGroupAction);
        _listWidget->addAction(editAction);
        _listWidget->addAction(renameAction);
        _listWidget->addAction(_favoriteAction);
        _listWidget->addAction(cloneAction);
        _listWidget->addAction(removeAction);
        _listWidget->addAction(exportAction);
        _listWidget->addAction(restoreAction);
        _listWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);
        _listWidget->setDragEnabled(true);
        _listWidget->setDragDropMode(QAbstractItemView::InternalMove);
        _listWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
        _listWidget->setMinimumHeight(290);
        _listWidget->setMinimumWidth(630);

        _filterEdit = new QLineEdit(this);
        _filterEdit->setPlaceholderText(tr("Filter connections..."));
        _filterEdit->setClearButtonEnabled(true);

        _filterTimer = new QTimer(this);
        _filterTimer->setSingleShot(true);
        _filterTimer->setInterval(150);
        VERIFY(connect(_filterTimer, SIGNAL(timeout()), this, SLOT(applyFilter())));
        VERIFY(connect(_filterEdit, SIGNAL(textChanged(QString)), _filterTimer, SLOT(start())));

        QDialogButtonBox *buttonBox = new QDialogButtonBox(this);
        buttonBox->setOrientation(Qt::Horizontal);
        buttonBox->setStandardButtons(QDialogButtonBox::Cancel | QDialogButtonBox::Save);
        _connectButton = buttonBox->button(QDialogButtonBox::Save);
        _connectButton->setIcon(GuiRegistry::instance().serverIcon());
        _connectButton->setText("C&onnect");
        VERIFY(connect(buttonBox, SIGNAL(accepted()), this, SLOT(accept())));
        VERIFY(connect(buttonBox, SIGNAL(rejected()), this, SLOT(reject())));

        VERIFY(connect(_listWidget, SIGNAL(itemDoubleClicked(QTreeWidgetItem*, int)),
                       this, SLOT(itemDoubleClicked(QTreeWidgetItem*, int))));
        VERIFY(connect(_listWidget, SIGNAL(currentItemChanged(QTreeWidgetItem*, QTreeWidgetItem*)),
                       this, SLOT(currentItemChanged(QTreeWidgetItem*, QTreeWidgetItem*))));
        VERIFY(connect(_listWidget, SIGNAL(itemChanged(QTreeWidgetItem*, int)),
                       this, SLOT(itemChanged(QTreeWidgetItem*, int))));
        VERIFY(connect(_listWidget, SIGNAL(itemExpanded(QTreeWidgetItem*)),
                       this, SLOT(itemExpanded(QTreeWidgetItem*))));
        VERIFY(connect(_listWidget, SIGNAL(itemCollapsed(QTreeWidgetItem*)),
                       this, SLOT(itemCollapsed(QTreeWidgetItem*))));
        VERIFY(connect(_listWidget,
                       SIGNAL(dropRequested(QStringList, QString, bool, int)),
                       this,
                       SLOT(handleDrop(QStringList, QString, bool, int)),
                       Qt::QueuedConnection));

        QHBoxLayout *bottomLayout = new QHBoxLayout;

        // Information message is shown when connection
        // settings are imported from previous version of Robomongo
        int importedCount = _settingsManager->importedConnectionsCount();
        if (_checkForImported && importedCount > 0) {
            QIcon importIcon = qApp->style()->standardIcon(QStyle::SP_MessageBoxInformation);
            QPixmap importPixmap = importIcon.pixmap(20, 20);
            QLabel *importLabelIcon = new QLabel;
            importLabelIcon->setPixmap(importPixmap);
            QString importedRecords = importedCount > 1 ? "records" : "record";
            QLabel *importLabelMessage = new QLabel(QString(
                "<span style='color: #777777;'>"
                "Connection settings have been imported (%1 %2)"
                "</span>").arg(importedCount).arg(importedRecords));

            bottomLayout->addWidget(importLabelIcon, 0, Qt::AlignLeft);
            bottomLayout->addWidget(importLabelMessage, 1, Qt::AlignLeft);
        }

        bottomLayout->addWidget(buttonBox, 0, Qt::AlignRight);

        // Visible buttons: the same actions were only reachable through the
        // context menu of the list, which made Export/Restore undiscoverable.
        auto *actionsRow = new QHBoxLayout;
        auto makeButton = [this](QAction *action) {
            auto *button = new QToolButton(this);
            button->setDefaultAction(action);
            button->setToolButtonStyle(Qt::ToolButtonIconOnly);
            button->setIconSize(QSize(20, 20));
            button->setAutoRaise(true);
            return button;
        };
        actionsRow->addWidget(makeButton(addAction));
        actionsRow->addWidget(makeButton(addGroupAction));
        actionsRow->addWidget(makeButton(editAction));
        actionsRow->addWidget(makeButton(_favoriteAction));
        actionsRow->addWidget(makeButton(cloneAction));
        actionsRow->addWidget(makeButton(removeAction));
        actionsRow->addSpacing(16);
        actionsRow->addWidget(makeButton(exportAction));
        actionsRow->addWidget(makeButton(restoreAction));
        actionsRow->addStretch();

        QVBoxLayout *firstColumnLayout = new QVBoxLayout;
        firstColumnLayout->addLayout(actionsRow);
        firstColumnLayout->addWidget(_filterEdit);
        firstColumnLayout->addWidget(_listWidget, 1);
        firstColumnLayout->addLayout(bottomLayout);

        QHBoxLayout *mainLayout = new QHBoxLayout(this);
        mainLayout->addLayout(firstColumnLayout, 1);

        for (auto const &uuid : getSetting("ConnectionsDialog/expandedGroups").toStringList())
            _expandedGroups.insert(uuid);
        pruneExpandedGroups();

        rebuildTree();
        updateConnectState();

        _listWidget->setFocus();
        resize(getSetting("ConnectionsDialog/size").toSize());
    }

    ConnectionsDialog::~ConnectionsDialog()
    {
        saveSetting("ConnectionsDialog/size", size());
    }

    void ConnectionsDialog::accept()
    {
        auto currentItem = dynamic_cast<ConnectionListWidgetItem*>(_listWidget->currentItem());

        // Do nothing if a group (or nothing) is selected.
        if (!currentItem)
            return;

        _selectedConnection = currentItem->connection();
        QDialog::accept();
    }

    void ConnectionsDialog::reject()
    {
        QDialog::reject();
    }

    void ConnectionsDialog::linkActivated(const QString &link)
    {
        if (link == "create")
            addConnection();
        else if (link == "edit")
            edit();
        else if (link == "remove")
            remove();
        else if (link == "clone")
            clone();
    }

    void ConnectionsDialog::addConnection()
    {
        auto newConnSettings = std::unique_ptr<ConnectionSettings>(new ConnectionSettings(false));
        newConnSettings->setGroupUuid(targetGroupUuid());
        newConnSettings->setOrder(nextOrder(newConnSettings->groupUuid()));

        ConnectionDialog editDialog(newConnSettings.get(), this);
        if (editDialog.exec() != QDialog::Accepted)
            return;

        QString const uuid = newConnSettings->uuid();
        _settingsManager->addConnection(newConnSettings.release());
        _settingsManager->save();
        rebuildTree(QStringList() << uuid);
        _listWidget->setFocus();
    }

    void ConnectionsDialog::addGroup()
    {
        bool ok = false;
        QString const name = QInputDialog::getText(this, tr("New Group"), tr("Group name:"),
                                                   QLineEdit::Normal, QString(), &ok).trimmed();
        if (!ok || name.isEmpty())
            return;

        QString const parentUuid = targetGroupUuid();
        ConnectionGroup const group(QUuid::createUuid().toString(), name, parentUuid,
                                    nextOrder(parentUuid));
        SettingsManager::addGroup(group);
        _settingsManager->save();
        rebuildTree(QStringList() << group.uuid());
    }

    void ConnectionsDialog::edit()
    {
        QTreeWidgetItem *currentItem = _listWidget->currentItem();

        if (isGroupItem(currentItem)) {
            QString const uuid = currentItem->data(0, UuidRole).toString();
            ConnectionGroup *group = SettingsManager::findGroup(uuid);
            if (!group)
                return;

            bool ok = false;
            QString const name = QInputDialog::getText(this, tr("Rename Group"), tr("Group name:"),
                                                       QLineEdit::Normal, group->name(), &ok).trimmed();
            if (!ok || name.isEmpty())
                return;

            SettingsManager::renameGroup(uuid, name);
            _settingsManager->save();
            rebuildTree(QStringList() << uuid);
            return;
        }

        auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(currentItem);
        if (!connectionItem)
            return;

        auto connection = connectionItem->connection();
        boost::scoped_ptr<ConnectionSettings> clonedConnection(connection->clone());
        ConnectionDialog editDialog(clonedConnection.get(), this);

        if (editDialog.exec() != QDialog::Accepted) {
            // on linux focus is lost - we need to activate connections dialog
            activateWindow();
            return;
        }

        connection->apply(editDialog.connection());
        _settingsManager->save();
        activateWindow();
        rebuildTree(QStringList() << connection->uuid());
    }

    void ConnectionsDialog::renameCurrent()
    {
        QTreeWidgetItem *item = _listWidget->currentItem();

        if (isConnectionItem(item)) {
            _listWidget->editItem(item, 0);
            return;
        }

        // Groups keep their count suffix in the text, so rename them through
        // the existing group dialog.
        if (isGroupItem(item))
            edit();
    }

    void ConnectionsDialog::itemChanged(QTreeWidgetItem *item, int column)
    {
        if (_updatingTree || column != 0)
            return;

        auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(item);
        if (!connectionItem)
            return;

        ConnectionSettings *connection = connectionItem->connection();
        QString const newName = item->text(0).trimmed();

        if (newName.isEmpty()) {
            QSignalBlocker blocker(_listWidget);
            item->setText(0, QtUtils::toQString(connection->connectionName()));
            return;
        }

        if (newName == QtUtils::toQString(connection->connectionName()))
            return;

        connection->setConnectionName(QtUtils::toStdStringSafe(newName));
        _settingsManager->save();
        applyFilter();
    }

    void ConnectionsDialog::itemExpanded(QTreeWidgetItem *item)
    {
        if (_updatingTree || !isGroupItem(item))
            return;

        QString const uuid = item->data(0, UuidRole).toString();
        if (!uuid.isEmpty() && !_expandedGroups.contains(uuid)) {
            _expandedGroups.insert(uuid);
            saveExpandedGroups();
        }
    }

    void ConnectionsDialog::itemCollapsed(QTreeWidgetItem *item)
    {
        if (_updatingTree || !isGroupItem(item))
            return;

        QString const uuid = item->data(0, UuidRole).toString();
        if (!uuid.isEmpty() && _expandedGroups.remove(uuid))
            saveExpandedGroups();
    }

    void ConnectionsDialog::saveExpandedGroups()
    {
        if (_expandedGroups.isEmpty()) {
            QSettings("3T", "Robomongo").remove("ConnectionsDialog/expandedGroups");
            return;
        }

        QStringList list;
        for (auto const &uuid : _expandedGroups)
            list << uuid;
        saveSetting("ConnectionsDialog/expandedGroups", list);
    }

    void ConnectionsDialog::pruneExpandedGroups()
    {
        for (auto it = _expandedGroups.begin(); it != _expandedGroups.end();) {
            if (SettingsManager::findGroup(*it))
                ++it;
            else
                it = _expandedGroups.erase(it);
        }
    }

    void ConnectionsDialog::toggleFavorite(bool checked)
    {
        QList<ConnectionSettings *> targets;
        QSet<QString> seen;

        auto addConnection = [&](ConnectionSettings *connection) {
            if (connection && !seen.contains(connection->uuid())) {
                seen.insert(connection->uuid());
                targets.append(connection);
            }
        };

        auto addItem = [&](QTreeWidgetItem *item) {
            if (auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(item)) {
                addConnection(connectionItem->connection());
            }
            else if (isGroupItem(item)) {
                for (auto *connection : connectionsInGroupSubtree(item->data(0, UuidRole).toString()))
                    addConnection(connection);
            }
        };

        for (auto *item : _listWidget->selectedItems())
            addItem(item);

        if (targets.isEmpty() && _listWidget->currentItem())
            addItem(_listWidget->currentItem());

        if (targets.isEmpty())
            return;

        QStringList selectedUuids;
        for (auto *item : _listWidget->selectedItems())
            selectedUuids << item->data(0, UuidRole).toString();
        if (selectedUuids.isEmpty() && _listWidget->currentItem())
            selectedUuids << _listWidget->currentItem()->data(0, UuidRole).toString();

        for (auto *connection : targets)
            connection->setFavorite(checked);

        _settingsManager->save();
        rebuildTree(selectedUuids);
    }

    void ConnectionsDialog::updateFavoriteAction()
    {
        if (!_favoriteAction)
            return;

        QTreeWidgetItem *item = _listWidget->currentItem();

        if (auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(item)) {
            _favoriteAction->setEnabled(true);
            _favoriteAction->setChecked(connectionItem->connection()->favorite());
            return;
        }

        if (isGroupItem(item)) {
            QList<ConnectionSettings *> connections =
                connectionsInGroupSubtree(item->data(0, UuidRole).toString());

            bool all = !connections.isEmpty();
            for (auto *connection : connections) {
                if (!connection->favorite()) {
                    all = false;
                    break;
                }
            }

            _favoriteAction->setEnabled(!connections.isEmpty());
            _favoriteAction->setChecked(all);
            return;
        }

        _favoriteAction->setEnabled(false);
        _favoriteAction->setChecked(false);
    }

    QList<ConnectionSettings *> ConnectionsDialog::connectionsInGroupSubtree(const QString &groupUuid) const
    {
        QList<ConnectionSettings *> result;
        QSet<QString> visited;

        std::function<void(const QString &)> collect = [&](const QString &uuid) {
            if (visited.contains(uuid))
                return;
            visited.insert(uuid);

            for (auto *connection : _settingsManager->connections()) {
                if (connection->groupUuid() == uuid)
                    result.append(connection);
            }
            for (auto const &group : SettingsManager::groups()) {
                if (group.parentUuid() == uuid)
                    collect(group.uuid());
            }
        };

        collect(groupUuid);
        return result;
    }

    void ConnectionsDialog::remove()
    {
        QTreeWidgetItem *currentItem = _listWidget->currentItem();
        if (!currentItem)
            return;

        if (isGroupItem(currentItem)) {
            QString const uuid = currentItem->data(0, UuidRole).toString();
            ConnectionGroup *group = SettingsManager::findGroup(uuid);
            if (!group)
                return;

            int const connections = connectionCountInSubtree(uuid);
            int const groups = groupCountInSubtree(uuid);
            QString const parentUuid = group->parentUuid();
            ConnectionGroup *parent = SettingsManager::findGroup(parentUuid);
            QString const destination = parent ? QString("\"%1\"").arg(parent->name()) : tr("the root");

            QString message = tr("Are you sure you want to remove the group \"%1\"?").arg(group->name());
            if (connections > 0 || groups > 0) {
                message += tr("\n\n%1 connection(s) and %2 group(s) will be moved to %3.")
                    .arg(connections).arg(groups).arg(destination);
            }

            int const answer = QMessageBox::question(this, tr("Connections"), message,
                QMessageBox::Yes, QMessageBox::No, QMessageBox::NoButton);
            if (answer != QMessageBox::Yes)
                return;

            SettingsManager::removeGroup(uuid);
            _settingsManager->save();
            pruneExpandedGroups();
            saveExpandedGroups();
            rebuildTree(QStringList() << parentUuid);
            return;
        }

        auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(currentItem);
        if (!connectionItem)
            return;

        ConnectionSettings *connSettings = connectionItem->connection();

        QString const question { "Are you sure you want to delete \"%1\" connection?" };
        int const answer = QMessageBox::question(this,
            "Connections",
            question.arg(QtUtils::toQString(connSettings->getReadableName())),
            QMessageBox::Yes, QMessageBox::No, QMessageBox::NoButton);

        if (answer != QMessageBox::Yes)
            return;

        QString const groupUuid = connSettings->groupUuid();
        _settingsManager->removeConnection(connSettings);
        _settingsManager->save();
        rebuildTree(groupUuid.isEmpty() ? QStringList() : (QStringList() << groupUuid));
    }

    void ConnectionsDialog::exportConnections()
    {
        ExportConnectionsDialog dialog(this);
        dialog.exec();
    }

    void ConnectionsDialog::restoreConnections()
    {
        ImportConnectionsDialog dialog(this);
        if (dialog.exec() == QDialog::Accepted && dialog.applied()) {
            _settingsManager->save();
            refreshList();
        }
    }

    void ConnectionsDialog::refreshList()
    {
        rebuildTree();
    }

    void ConnectionsDialog::clone()
    {
        QTreeWidgetItem *currentItem = _listWidget->currentItem();
        auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(currentItem);
        if (!connectionItem)
            return;

        ConnectionSettings *source = connectionItem->connection();
        ConnectionSettings *connection = source->clone();
        connection->setUuid(QUuid::createUuid().toString());
        connection->setConnectionName("Copy of " + connection->connectionName());
        connection->replicaSetSettings()->setCachedSetName("");
        connection->setGroupUuid(source->groupUuid());
        connection->setOrder(nextOrder(source->groupUuid()));

        ConnectionDialog editDialog(connection, this);
        if (editDialog.exec() != QDialog::Accepted) {
            delete connection;
            return;
        }

        QString const uuid = connection->uuid();
        _settingsManager->addConnection(connection);
        _settingsManager->save();
        rebuildTree(QStringList() << uuid);
    }

    void ConnectionsDialog::itemDoubleClicked(QTreeWidgetItem *item, int)
    {
        if (isGroupItem(item)) {
            item->setExpanded(!item->isExpanded());
            return;
        }

        accept();
    }

    void ConnectionsDialog::currentItemChanged(QTreeWidgetItem *, QTreeWidgetItem *)
    {
        updateConnectState();
        updateFavoriteAction();
    }

    void ConnectionsDialog::updateConnectState()
    {
        if (_connectButton)
            _connectButton->setEnabled(isConnectionItem(_listWidget->currentItem()));
    }

    void ConnectionsDialog::applyFilter()
    {
        QString const text = _filterEdit->text().trimmed();
        if (text.isEmpty()) {
            setSubtreeHidden(_listWidget->invisibleRootItem(), false);
            return;
        }

        filterItem(_listWidget->invisibleRootItem(), text);
    }

    bool ConnectionsDialog::filterItem(QTreeWidgetItem *item, const QString &text)
    {
        if (isConnectionItem(item)) {
            bool const match = connectionMatches(static_cast<ConnectionListWidgetItem*>(item), text);
            item->setHidden(!match);
            return match;
        }

        if (isGroupItem(item)) {
            bool const nameMatch = item->data(0, NameRole).toString().contains(text, Qt::CaseInsensitive);
            bool anyChild = false;
            for (int i = 0; i < item->childCount(); ++i)
                anyChild = filterItem(item->child(i), text) || anyChild;

            bool const visible = nameMatch || anyChild;
            item->setHidden(!visible);
            if (visible) {
                item->setExpanded(true);
                if (nameMatch)
                    setSubtreeHidden(item, false);
            }
            return visible;
        }

        bool any = false;
        for (int i = 0; i < item->childCount(); ++i)
            any = filterItem(item->child(i), text) || any;
        return any;
    }

    bool ConnectionsDialog::connectionMatches(ConnectionListWidgetItem *item, const QString &text) const
    {
        for (int column = 0; column < 4; ++column) {
            if (item->text(column).contains(text, Qt::CaseInsensitive))
                return true;
        }
        return false;
    }

    void ConnectionsDialog::setSubtreeHidden(QTreeWidgetItem *item, bool hidden)
    {
        item->setHidden(hidden);
        for (int i = 0; i < item->childCount(); ++i)
            setSubtreeHidden(item->child(i), hidden);
    }

    void ConnectionsDialog::handleDrop(const QStringList &sources, const QString &targetUuid,
                                       bool targetIsGroup, int position)
    {
        if (sources.isEmpty())
            return;

        QList<SiblingNode> moving;
        for (auto const &encoded : sources) {
            if (encoded.size() < 3)
                continue;
            SiblingNode node;
            node.isGroup = encoded.startsWith("g:");
            node.uuid = encoded.mid(2);
            if (!node.uuid.isEmpty())
                moving.append(node);
        }
        if (moving.isEmpty())
            return;

        bool const dropOnItem = (position == ConnectionsTreeWidget::DropOnItem);

        // Resolve the parent that will receive the nodes.
        QString destinationParent;
        if (targetUuid.isEmpty()) {
            destinationParent.clear();
        }
        else if (targetIsGroup) {
            ConnectionGroup *targetGroup = SettingsManager::findGroup(targetUuid);
            if (!targetGroup)
                return;
            destinationParent = dropOnItem ? targetGroup->uuid() : targetGroup->parentUuid();
        }
        else {
            ConnectionSettings *targetConnection = _settingsManager->getConnectionSettingsByUuid(targetUuid);
            if (!targetConnection)
                return;
            destinationParent = targetConnection->groupUuid();
        }

        // Never move a group into itself or a descendant.
        for (auto const &node : moving) {
            if (node.isGroup && (destinationParent == node.uuid ||
                SettingsManager::isGroupDescendant(destinationParent, node.uuid)))
                return;
        }

        // A selected group inside another selected group moves with its parent.
        QList<SiblingNode> effective;
        for (auto const &node : moving) {
            if (!node.isGroup) {
                effective.append(node);
                continue;
            }

            bool covered = false;
            for (auto const &other : moving) {
                if (other.isGroup && other.uuid != node.uuid &&
                    SettingsManager::isGroupDescendant(node.uuid, other.uuid)) {
                    covered = true;
                    break;
                }
            }
            if (!covered)
                effective.append(node);
        }

        // Destination siblings without the moved nodes.
        QList<SiblingNode> siblings = siblingsOf(destinationParent);
        for (int i = 0; i < siblings.size();) {
            bool removed = false;
            for (auto const &node : effective) {
                if (siblings.at(i).uuid == node.uuid && siblings.at(i).isGroup == node.isGroup) {
                    siblings.removeAt(i);
                    removed = true;
                    break;
                }
            }
            if (!removed)
                ++i;
        }

        // Insertion index. Dropping on a group means "inside"; dropping on a
        // connection means "after it"; above/below means the sibling position.
        int index = siblings.size();
        if (dropOnItem && !targetIsGroup && !targetUuid.isEmpty()) {
            for (int i = 0; i < siblings.size(); ++i) {
                if (siblings.at(i).uuid == targetUuid && !siblings.at(i).isGroup) {
                    index = i + 1;
                    break;
                }
            }
        }
        else if (!dropOnItem && !targetUuid.isEmpty()) {
            for (int i = 0; i < siblings.size(); ++i) {
                if (siblings.at(i).uuid == targetUuid && siblings.at(i).isGroup == targetIsGroup) {
                    index = (position == ConnectionsTreeWidget::DropAbove) ? i : i + 1;
                    break;
                }
            }
        }

        // Keep the order of the selection.
        for (int i = 0; i < effective.size(); ++i)
            siblings.insert(index + i, effective.at(i));

        for (auto const &node : effective) {
            if (node.isGroup) {
                SettingsManager::moveGroup(node.uuid, destinationParent, 0);
            }
            else if (ConnectionSettings *connection = _settingsManager->getConnectionSettingsByUuid(node.uuid)) {
                connection->setGroupUuid(destinationParent);
            }
        }

        // One single order for connections and groups at this level.
        for (int i = 0; i < siblings.size(); ++i) {
            if (siblings.at(i).isGroup) {
                SettingsManager::setGroupOrder(siblings.at(i).uuid, i);
            }
            else if (ConnectionSettings *connection = _settingsManager->getConnectionSettingsByUuid(siblings.at(i).uuid)) {
                connection->setOrder(i);
            }
        }

        _settingsManager->save();

        QStringList selected;
        for (auto const &node : moving)
            selected << node.uuid;

        rebuildTree(selected);
    }

    void ConnectionsDialog::keyPressEvent(QKeyEvent *event)
    {
        if (event->key() == Qt::Key_E && (event->modifiers() & Qt::ControlModifier)) {
            edit();
            return;
        }

        if (event->key() == Qt::Key_F && (event->modifiers() & Qt::ControlModifier)) {
            _filterEdit->setFocus();
            _filterEdit->selectAll();
            return;
        }

        if (event->key() == Qt::Key_F2) {
            renameCurrent();
            return;
        }

        if (event->key() == Qt::Key_Escape && !_filterEdit->text().isEmpty()) {
            _filterEdit->clear();
            _listWidget->setFocus();
            return;
        }

        if (event->key() == Qt::Key_W && (event->modifiers() & Qt::ControlModifier)) {
            close();
            return;
        }

        // Shift + Return also accepts connection (this shortcut is handled
        // to support DEBUG level logging)
        if (event->key() == Qt::Key_Return && (event->modifiers() & Qt::ShiftModifier)) {
            accept();
            return;
        }

        QDialog::keyPressEvent(event);
    }

    void ConnectionsDialog::rebuildTree(const QStringList &selectUuids)
    {
        _updatingTree = true;

        bool const explicitSelection = !selectUuids.isEmpty();
        QStringList targetUuids = selectUuids;
        if (targetUuids.isEmpty()) {
            for (auto *item : _listWidget->selectedItems())
                targetUuids << item->data(0, UuidRole).toString();
        }

        QSet<QString> expanded = _expandedGroups;
        for (int i = 0; i < _listWidget->topLevelItemCount(); ++i)
            collectExpandedGroups(_listWidget->topLevelItem(i), &expanded);

        _listWidget->clear();

        QHash<QString, GroupListWidgetItem *> groupItems;
        for (auto const &group : SettingsManager::groups())
            groupItems.insert(group.uuid(), new GroupListWidgetItem(group));

        auto addChild = [this](QTreeWidgetItem *parent, QTreeWidgetItem *child) {
            if (parent == _listWidget->invisibleRootItem())
                _listWidget->addTopLevelItem(child);
            else
                parent->addChild(child);
        };

        QHash<QString, ConnectionSettings *> connectionByUuid;
        for (auto *connection : _settingsManager->connections())
            connectionByUuid.insert(connection->uuid(), connection);

        QSet<QString> visited;
        std::function<void(QTreeWidgetItem *, const QString &)> populate =
            [this, &groupItems, &connectionByUuid, &visited, &populate, &addChild](QTreeWidgetItem *parent, const QString &groupUuid) {
                if (!groupUuid.isEmpty()) {
                    if (visited.contains(groupUuid))
                        return;
                    visited.insert(groupUuid);
                }

                for (auto const &node : siblingsOf(groupUuid)) {
                    if (!node.isGroup) {
                        if (auto *connection = connectionByUuid.value(node.uuid))
                            addChild(parent, new ConnectionListWidgetItem(connection));
                        continue;
                    }

                    auto *item = groupItems.value(node.uuid);
                    if (!item || item->treeWidget())
                        continue;
                    addChild(parent, item);
                    populate(item, node.uuid);
                }
            };

        populate(_listWidget->invisibleRootItem(), QString());

        // Safety: a group whose parent chain is broken still has to be visible.
        for (auto it = groupItems.begin(); it != groupItems.end(); ++it) {
            GroupListWidgetItem *item = it.value();
            if (!item->treeWidget()) {
                _listWidget->addTopLevelItem(item);
                populate(item, it.key());
            }

            int const count = connectionCountInSubtree(it.key());
            QString text = item->group().name();
            if (count > 0)
                text += QString(" (%1)").arg(count);
            item->setText(0, text);
        }

        // Restore expansion state.
        for (auto it = groupItems.begin(); it != groupItems.end(); ++it) {
            if (expanded.contains(it.key()))
                it.value()->setExpanded(true);
        }

        QList<QTreeWidgetItem *> toSelect;
        bool expandedChanged = false;
        for (auto const &uuid : targetUuids) {
            if (QTreeWidgetItem *item = findItemByUuid(_listWidget->invisibleRootItem(), uuid)) {
                // Reveal the node the user just moved/selected.
                for (QTreeWidgetItem *parent = item->parent(); parent; parent = parent->parent()) {
                    parent->setExpanded(true);
                    if (explicitSelection && isGroupItem(parent)) {
                        QString const parentUuid = parent->data(0, UuidRole).toString();
                        if (!parentUuid.isEmpty() && !_expandedGroups.contains(parentUuid)) {
                            _expandedGroups.insert(parentUuid);
                            expandedChanged = true;
                        }
                    }
                }
                toSelect.append(item);
            }
        }

        if (toSelect.isEmpty()) {
            QString lastConnectionUuid;
            for (auto *connection : _settingsManager->connections())
                lastConnectionUuid = connection->uuid();
            if (!lastConnectionUuid.isEmpty()) {
                if (QTreeWidgetItem *item = findItemByUuid(_listWidget->invisibleRootItem(), lastConnectionUuid))
                    toSelect.append(item);
            }
        }

        if (!toSelect.isEmpty()) {
            _listWidget->setCurrentItem(toSelect.first());
            for (auto *item : toSelect)
                item->setSelected(true);
            _listWidget->scrollToItem(toSelect.first());
        }

        updateConnectState();
        updateFavoriteAction();
        applyFilter();
        _updatingTree = false;

        if (expandedChanged)
            saveExpandedGroups();
    }

    QString ConnectionsDialog::targetGroupUuid() const
    {
        QTreeWidgetItem *currentItem = _listWidget->currentItem();
        if (isGroupItem(currentItem))
            return currentItem->data(0, UuidRole).toString();

        auto *connectionItem = dynamic_cast<ConnectionListWidgetItem*>(currentItem);
        return connectionItem ? connectionItem->connection()->groupUuid() : QString();
    }

    QList<ConnectionsDialog::SiblingNode> ConnectionsDialog::siblingsOf(const QString &parentUuid) const
    {
        QList<SiblingNode> nodes;

        int index = 0;
        for (auto *connection : _settingsManager->connections()) {
            QString const groupUuid = connection->groupUuid();
            bool const inParent = parentUuid.isEmpty()
                ? (groupUuid.isEmpty() || !SettingsManager::findGroup(groupUuid))
                : (groupUuid == parentUuid);
            if (inParent)
                nodes.append({false, connection->uuid(), connection->order(), index});
            ++index;
        }

        index = 0;
        for (auto const &group : SettingsManager::groups()) {
            bool const inParent = parentUuid.isEmpty()
                ? (group.parentUuid().isEmpty() || !SettingsManager::findGroup(group.parentUuid()))
                : (group.parentUuid() == parentUuid);
            if (inParent)
                nodes.append({true, group.uuid(), group.order(), index});
            ++index;
        }

        std::stable_sort(nodes.begin(), nodes.end(), [](const SiblingNode &a, const SiblingNode &b) {
            if (a.order != b.order)
                return a.order < b.order;
            // Legacy data: keep the original order, connections before groups.
            if (a.isGroup != b.isGroup)
                return !a.isGroup;
            return a.index < b.index;
        });
        return nodes;
    }

    int ConnectionsDialog::nextOrder(const QString &parentUuid) const
    {
        int maxOrder = -1;
        for (auto const &node : siblingsOf(parentUuid))
            maxOrder = std::max(maxOrder, node.order);
        return maxOrder + 1;
    }

    int ConnectionsDialog::connectionCountInSubtree(const QString &groupUuid) const
    {
        QSet<QString> visited;
        std::function<int(const QString &)> count = [this, &visited, &count](const QString &uuid) -> int {
            if (visited.contains(uuid))
                return 0;
            visited.insert(uuid);

            int total = 0;
            for (auto *connection : _settingsManager->connections()) {
                if (connection->groupUuid() == uuid)
                    ++total;
            }
            for (auto const &group : SettingsManager::groups()) {
                if (group.parentUuid() == uuid)
                    total += count(group.uuid());
            }
            return total;
        };
        return count(groupUuid);
    }

    int ConnectionsDialog::groupCountInSubtree(const QString &groupUuid) const
    {
        QSet<QString> visited;
        std::function<int(const QString &)> count = [this, &visited, &count](const QString &uuid) -> int {
            if (visited.contains(uuid))
                return 0;
            visited.insert(uuid);

            int total = 0;
            for (auto const &group : SettingsManager::groups()) {
                if (group.parentUuid() == uuid) {
                    ++total;
                    total += count(group.uuid());
                }
            }
            return total;
        };
        return count(groupUuid);
    }

    void ConnectionsDialog::collectExpandedGroups(QTreeWidgetItem *item, QSet<QString> *expanded) const
    {
        if (isGroupItem(item) && item->isExpanded())
            expanded->insert(item->data(0, UuidRole).toString());

        for (int i = 0; i < item->childCount(); ++i)
            collectExpandedGroups(item->child(i), expanded);
    }

    QTreeWidgetItem *ConnectionsDialog::findItemByUuid(QTreeWidgetItem *item, const QString &uuid) const
    {
        if (item->data(0, UuidRole).toString() == uuid)
            return item;

        for (int i = 0; i < item->childCount(); ++i) {
            if (QTreeWidgetItem *found = findItemByUuid(item->child(i), uuid))
                return found;
        }
        return nullptr;
    }

    ConnectionsTreeWidget::ConnectionsTreeWidget()
    {
        setDragDropMode(QAbstractItemView::InternalMove);
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        setDragEnabled(true);
        setAcceptDrops(true);
    }

    void ConnectionsTreeWidget::dropEvent(QDropEvent *event)
    {
        QList<QTreeWidgetItem *> selected = selectedItems();
        if (selected.isEmpty() && currentItem())
            selected.append(currentItem());

        // Drop in visual order, so several moved nodes keep their relative order.
        std::stable_sort(selected.begin(), selected.end(),
            [this](QTreeWidgetItem *a, QTreeWidgetItem *b) {
                QRect const ra = visualItemRect(a);
                QRect const rb = visualItemRect(b);
                if (ra.top() != rb.top())
                    return ra.top() < rb.top();
                return ra.left() < rb.left();
            });

        QStringList sources;
        for (auto *item : selected) {
            if (isConnectionItem(item))
                sources << QStringLiteral("c:") + item->data(0, UuidRole).toString();
            else if (isGroupItem(item))
                sources << QStringLiteral("g:") + item->data(0, UuidRole).toString();
        }

        QTreeWidgetItem *target = itemAt(event->pos());
        int position = DropOnViewport;
        switch (dropIndicatorPosition()) {
        case QAbstractItemView::OnItem:    position = DropOnItem; break;
        case QAbstractItemView::AboveItem: position = DropAbove; break;
        case QAbstractItemView::BelowItem: position = DropBelow; break;
        default:                           position = DropOnViewport; break;
        }

        if (sources.isEmpty()) {
            event->ignore();
            return;
        }

        QString const targetUuid = target ? target->data(0, UuidRole).toString() : QString();
        bool const targetIsGroup = isGroupItem(target);

        // Queued: the dialog must not rebuild the tree while Qt is still inside
        // the drop event.
        emit dropRequested(sources, targetUuid, targetIsGroup, position);
        event->acceptProposedAction();
    }
}
