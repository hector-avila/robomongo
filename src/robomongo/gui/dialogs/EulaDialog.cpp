#include "robomongo/gui/dialogs/EulaDialog.h"

#include <QApplication>
#include <QDesktopWidget>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "robomongo/core/utils/QtUtils.h"

namespace Robomongo
{
    const QSize EulaDialog::minimumSize(700, 500);

    EulaDialog::EulaDialog(QWidget *parent)
        : QWizard(parent),
        _agreeButton(nullptr),
        _notAgreeButton(nullptr)
    {
        setWindowTitle(tr("License agreement"));

        auto *page = new QWizardPage(this);

        auto *textBrowser = new QTextBrowser(page);
        textBrowser->setOpenExternalLinks(true);
        textBrowser->setOpenLinks(true);
        QFile file(":gnu_gpl3_license.html");
        if (file.open(QFile::ReadOnly | QFile::Text))
            textBrowser->setText(file.readAll());

        _agreeButton = new QRadioButton(tr("I agree"), page);
        VERIFY(connect(_agreeButton, SIGNAL(clicked()), this, SLOT(on_agreeButton_clicked())));

        _notAgreeButton = new QRadioButton(tr("I don't agree"), page);
        _notAgreeButton->setChecked(true);
        VERIFY(connect(_notAgreeButton, SIGNAL(clicked()), this, SLOT(on_notAgreeButton_clicked())));

        auto *radioButtonsLay = new QHBoxLayout;
        radioButtonsLay->setAlignment(Qt::AlignHCenter);
        radioButtonsLay->setSpacing(30);
        radioButtonsLay->addWidget(_agreeButton);
        radioButtonsLay->addWidget(_notAgreeButton);

        auto *hline = new QFrame(page);
        hline->setFrameShape(QFrame::HLine);
        hline->setFrameShadow(QFrame::Sunken);

        auto *layout = new QVBoxLayout(page);
        layout->addWidget(new QLabel(tr("<h3>End-User License Agreement</h3>"), page));
        layout->addWidget(textBrowser, 1);
        layout->addLayout(radioButtonsLay, Qt::AlignCenter);
        layout->addWidget(hline);

        page->setLayout(layout);
        addPage(page);

        setButtonText(QWizard::CustomButton1, tr("Finish"));
        VERIFY(connect(button(QWizard::CustomButton1), SIGNAL(clicked()), this, SLOT(accept())));

        setButtonLayout(QList<WizardButton>{ QWizard::Stretch, QWizard::CustomButton1,
                                             QWizard::CancelButton });

        button(QWizard::CustomButton1)->setDisabled(true);
        setWizardStyle(QWizard::ModernStyle);

        QSettings const settings("3T", "Robomongo");
        if (settings.contains("EulaDialog/size")) {
            restoreWindowSettings();
        } else {
            auto const desktop = QApplication::desktop();
            auto const &mainScreenSize = desktop->availableGeometry(desktop->primaryScreen()).size();
            resize(mainScreenSize.width() * 0.5, mainScreenSize.height() * 0.6);
        }
    }

    void EulaDialog::accept()
    {
        saveWindowSettings();
        QDialog::accept();
    }

    void EulaDialog::reject()
    {
        saveWindowSettings();
        QDialog::reject();
    }

    void EulaDialog::closeEvent(QCloseEvent *event)
    {
        saveWindowSettings();
        QWidget::closeEvent(event);
    }

    void EulaDialog::on_agreeButton_clicked()
    {
        button(QWizard::CustomButton1)->setEnabled(true);
    }

    void EulaDialog::on_notAgreeButton_clicked()
    {
        button(QWizard::CustomButton1)->setDisabled(true);
    }

    void EulaDialog::saveWindowSettings() const
    {
        QSettings settings("3T", "Robomongo");
        settings.setValue("EulaDialog/size", size());
    }

    void EulaDialog::restoreWindowSettings()
    {
        QSettings settings("3T", "Robomongo");
        resize(settings.value("EulaDialog/size").toSize());
    }
}
