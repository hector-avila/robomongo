#include "robomongo/gui/LockOverlay.h"

#include <QApplication>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/gui/MainWindow.h"

namespace Robomongo
{
    LockOverlay::LockOverlay(MainWindow *parent)
        : QWidget(parent),
        _mainWindow(parent),
        _errorLabel(nullptr),
        _passwordEdit(nullptr)
    {
        setObjectName(QStringLiteral("lockOverlay"));
        setAutoFillBackground(true);

        // Opaque, theme independent background: whatever is behind must not be
        // readable while locked.
        QPalette lockedPalette = palette();
        lockedPalette.setColor(QPalette::Window, QColor(24, 26, 28));
        lockedPalette.setColor(QPalette::WindowText, QColor(220, 222, 225));
        setPalette(lockedPalette);

        auto *layout = new QVBoxLayout(this);
        layout->addStretch();

        auto *card = new QFrame(this);
        card->setStyleSheet(QStringLiteral(
            "QFrame { background: #2b2f33; border-radius: 8px; }"
            "QLabel { color: #e8eaed; }"));

        auto *cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(28, 24, 28, 24);
        cardLayout->setSpacing(10);

        auto *title = new QLabel(tr("robomongo is locked"), card);
        QFont titleFont = title->font();
        titleFont.setPointSize(titleFont.pointSize() + 4);
        titleFont.setBold(true);
        title->setFont(titleFont);
        cardLayout->addWidget(title);

        auto *hint = new QLabel(
            tr("Your connections and open queries are still there.\n"
               "Enter the master password to continue."), card);
        hint->setWordWrap(true);
        cardLayout->addWidget(hint);

        _passwordEdit = new QLineEdit(card);
        _passwordEdit->setEchoMode(QLineEdit::Password);
        _passwordEdit->setPlaceholderText(tr("Master password"));
        cardLayout->addWidget(_passwordEdit);

        _errorLabel = new QLabel(card);
        _errorLabel->setStyleSheet(QStringLiteral("color: #ff8a80;"));
        _errorLabel->hide();
        cardLayout->addWidget(_errorLabel);

        auto *button = new QPushButton(tr("Unlock"), card);
        button->setDefault(true);
        cardLayout->addWidget(button);

        VERIFY(connect(button, SIGNAL(clicked()), this, SLOT(tryUnlock())));
        VERIFY(connect(_passwordEdit, SIGNAL(returnPressed()), this, SLOT(tryUnlock())));

        layout->addWidget(card, 0, Qt::AlignHCenter);
        layout->addStretch();

        card->setMinimumWidth(420);

        qApp->installEventFilter(this);
        hide();
    }

    void LockOverlay::activate()
    {
        setGeometry(_mainWindow->rect());
        raise();
        show();
        _passwordEdit->clear();
        _errorLabel->hide();
        setFocus();
        _passwordEdit->setFocus(Qt::OtherFocusReason);

        // Make sure a screenshot of the previous screen is not kept as-is in
        // tools that cache window contents.
        _mainWindow->repaint();
    }

    bool LockOverlay::eventFilter(QObject *target, QEvent *event)
    {
        // Swallow input aimed at the rest of the window while locked.
        if (isVisible() && event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                // Escape must not dismiss the lock screen.
                return true;
            }
        }

        return QWidget::eventFilter(target, event);
    }

    void LockOverlay::keyPressEvent(QKeyEvent *event)
    {
        if (event->key() == Qt::Key_Escape)
            return;

        QWidget::keyPressEvent(event);
    }

    void LockOverlay::tryUnlock()
    {
        QByteArray const salt = VaultSession::instance().salt();
        QString error;
        QByteArray candidate = vault::Vault::deriveKey(_passwordEdit->text(), salt,
                                                       vault::Vault::DefaultN,
                                                       vault::Vault::DefaultR,
                                                       vault::Vault::DefaultP,
                                                       &error);

        bool const ok = !candidate.isEmpty() && candidate == VaultSession::instance().key();
        vault::Vault::cleanse(candidate);

        if (!ok) {
            _errorLabel->setText(tr("Wrong password."));
            _errorLabel->show();
            _passwordEdit->clear();
            _passwordEdit->setFocus();
            return;
        }

        _passwordEdit->clear();
        hide();
        Q_EMIT unlocked();
    }
}
