#pragma once

#include <QWizard>

QT_BEGIN_NAMESPACE
class QRadioButton;
QT_END_NAMESPACE

namespace Robomongo
{
    /**
     * @brief End-User License Agreement.
     *
     * A single page: the license text plus the accept/decline choice. There is no
     * contact form and no data is sent anywhere.
     */
    class EulaDialog : public QWizard
    {
        Q_OBJECT

    public:
        static const QSize minimumSize;

        explicit EulaDialog(QWidget *parent = nullptr);

    public Q_SLOTS:
        void accept() override;
        void reject() override;

    protected:
        void closeEvent(QCloseEvent *event) override;

    private Q_SLOTS:
        void on_agreeButton_clicked();
        void on_notAgreeButton_clicked();

    private:
        void saveWindowSettings() const;
        void restoreWindowSettings();

        QRadioButton *_agreeButton;
        QRadioButton *_notAgreeButton;
    };
}
