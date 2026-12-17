#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QLineEdit;
QT_END_NAMESPACE

namespace Robomongo
{
    class MainWindow;

    /**
     * @brief Visual lock screen.
     *
     * It covers the main window and asks for the master password again, but it
     * deliberately does NOT close connections or clear cached data: active
     * servers and open queries stay exactly as they were (see
     * docs/ENCRYPTION.md for the security implications of a visual lock).
     */
    class LockOverlay : public QWidget
    {
        Q_OBJECT

    public:
        explicit LockOverlay(MainWindow *parent);

        /** Covers the main window and takes the keyboard focus. */
        void activate();

    Q_SIGNALS:
        /** Emitted when the master password was verified. */
        void unlocked();

    protected:
        void keyPressEvent(QKeyEvent *event) override;
        bool eventFilter(QObject *target, QEvent *event) override;

    private Q_SLOTS:
        void tryUnlock();

    private:
        MainWindow *_mainWindow;
        QLabel *_errorLabel;
        QLineEdit *_passwordEdit;
    };
}
