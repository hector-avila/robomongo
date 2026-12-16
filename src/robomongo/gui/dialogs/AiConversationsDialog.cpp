#include "robomongo/gui/dialogs/AiConversationsDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "robomongo/core/Core.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/core/ai/AiConversation.h"

namespace Robomongo
{
    AiConversationsDialog::AiConversationsDialog(ai::ConversationStore *store,
                                                 const QString &database,
                                                 const QString &collection,
                                                 QWidget *parent)
        : QDialog(parent),
        _store(store),
        _database(database),
        _collection(collection),
        _showAllCheckBox(nullptr),
        _tree(nullptr),
        _loadButton(nullptr),
        _deleteButton(nullptr)
    {
        setWindowTitle(tr("Saved AI conversations"));
        resize(760, 460);

        auto *layout = new QVBoxLayout(this);

        QString const scope = collection.isEmpty()
            ? tr("database %1").arg(database)
            : tr("collection %1.%2").arg(database, collection);

        auto *intro = new QLabel(tr(
            "Conversations are stored per database/collection, so one saved on one "
            "environment can be reused on the same %1 of another environment.").arg(scope),
            this);
        intro->setWordWrap(true);
        layout->addWidget(intro);

        _showAllCheckBox = new QCheckBox(tr("Show conversations of all collections"), this);
        layout->addWidget(_showAllCheckBox);

        _tree = new QTreeWidget(this);
        _tree->setRootIsDecorated(false);
        _tree->setAlternatingRowColors(true);
        _tree->setSelectionMode(QAbstractItemView::SingleSelection);
        _tree->setHeaderLabels({tr("Name"), tr("Collection"), tr("Saved from"), tr("Messages"),
                                tr("Updated")});
        _tree->header()->setStretchLastSection(false);
        _tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        layout->addWidget(_tree, 1);

        auto *buttons = new QHBoxLayout();
        _loadButton = new QPushButton(tr("Load"), this);
        _loadButton->setDefault(true);
        buttons->addWidget(_loadButton);
        _deleteButton = new QPushButton(tr("Delete"), this);
        buttons->addWidget(_deleteButton);
        buttons->addStretch();

        auto *closeButton = new QPushButton(tr("Close"), this);
        buttons->addWidget(closeButton);
        layout->addLayout(buttons);

        VERIFY(connect(_showAllCheckBox, SIGNAL(toggled(bool)), this, SLOT(ui_reload())));
        VERIFY(connect(_loadButton, SIGNAL(clicked()), this, SLOT(ui_loadSelected())));
        VERIFY(connect(_deleteButton, SIGNAL(clicked()), this, SLOT(ui_deleteSelected())));
        VERIFY(connect(_tree, SIGNAL(itemDoubleClicked(QTreeWidgetItem *, int)), this, SLOT(ui_loadSelected())));
        VERIFY(connect(_tree, SIGNAL(itemSelectionChanged()), this, SLOT(ui_selectionChanged())));
        VERIFY(connect(closeButton, SIGNAL(clicked()), this, SLOT(reject())));

        ui_reload();
    }

    void AiConversationsDialog::ui_reload()
    {
        _tree->clear();

        bool const all = _showAllCheckBox->isChecked();
        auto const conversations = _store->list(all ? QString() : _database,
                                                all ? QString() : _collection);

        for (auto const &info : conversations) {
            auto *item = new QTreeWidgetItem(_tree);
            item->setText(0, info.name);
            item->setText(1, info.namespaceName());
            item->setText(2, info.serverAddress);
            item->setText(3, QString::number(info.messageCount));
            item->setText(4, info.updatedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm")));
            item->setData(0, Qt::UserRole, info.filePath);
        }

        if (_tree->topLevelItemCount() > 0) {
            _tree->setCurrentItem(_tree->topLevelItem(0));
            _loadButton->setEnabled(true);
            _deleteButton->setEnabled(true);
        } else {
            _loadButton->setEnabled(false);
            _deleteButton->setEnabled(false);
        }
    }

    QString AiConversationsDialog::currentFilePath() const
    {
        QTreeWidgetItem *item = _tree->currentItem();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    }

    void AiConversationsDialog::ui_selectionChanged()
    {
        bool const hasSelection = !currentFilePath().isEmpty();
        _loadButton->setEnabled(hasSelection);
        _deleteButton->setEnabled(hasSelection);
    }

    void AiConversationsDialog::ui_loadSelected()
    {
        QString const filePath = currentFilePath();
        if (filePath.isEmpty())
            return;

        _selectedFilePath = filePath;
        accept();
    }

    void AiConversationsDialog::ui_deleteSelected()
    {
        QString const filePath = currentFilePath();
        if (filePath.isEmpty())
            return;

        QTreeWidgetItem *item = _tree->currentItem();
        QString const name = item ? item->text(0) : filePath;

        if (QMessageBox::question(this, tr("Delete conversation"),
                tr("Delete the saved conversation \"%1\"?").arg(name),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }

        QString error;
        if (!_store->remove(filePath, &error))
            QMessageBox::warning(this, tr("Delete conversation"), error);

        ui_reload();
    }
}
