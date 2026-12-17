#include <QApplication>
#include <QDir>
#include <QTimer>
#include <QDesktopWidget>
#include <QIcon>

#include <locale.h>

// Header "mongo/util/net/sock" is needed for mongo::enableIPv6()
// Header "mongo/platform/basic" is required by "sock.h" under Windows
#include <mongo/platform/basic.h>
#include <mongo/util/net/socket_utils.h>
#include <mongo/base/initializer.h>
#include <mongo/util/net/ssl_options.h>
#include <mongo/db/service_context.h>
#include <mongo/transport/transport_layer_asio.h>
#include <mongo/shell/shell_options.h>
#include <mongo/db/storage/storage_engine_init.h>

#include "robomongo/core/AppRegistry.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/utils/Logger.h"       
#include "robomongo/gui/MainWindow.h"
#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/settings/SettingsManager.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"
#include "robomongo/gui/dialogs/MasterPasswordDialog.h"
#include "robomongo/gui/AppStyle.h"
#include "robomongo/gui/dialogs/EulaDialog.h"
#include "robomongo/ssh/ssh.h"
#include "robomongo/utils/RoboCrypt.h"       

int main(int argc, char *argv[], char** envp)
{
    if (rbm_ssh_init()) 
        return 1;

    // Please check, do we really need envp for other OSes?
#ifdef Q_OS_WIN
    envp = NULL;
#endif

    // Support for IPv6 is disabled by default. Enable it.
    mongo::enableIPv6(true);

    // Perform SSL-enabled mongo initialization
    mongo::sslGlobalParams.sslMode.store(mongo::SSLParams::SSLMode_allowSSL);

    // Cross Platform High DPI support - Qt 5.7
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

    // Initialization routine for MongoDB shell
    mongo::runGlobalInitializersOrDie(argc, argv, envp);
    mongo::setGlobalServiceContext(mongo::ServiceContext::make());
    // Todo from mongo repo: This should use a TransportLayerManager or TransportLayerFactory
    auto serviceContext = mongo::getGlobalServiceContext();
    mongo::transport::TransportLayerASIO::Options opts;
    // When true, it breaks connection to localhost, github #1757
    opts.enableIPv6 = mongo::shellGlobalParams.enableIPv6;
    opts.mode = mongo::transport::TransportLayerASIO::Options::kEgress;
    serviceContext->setTransportLayer(
        std::make_unique<mongo::transport::TransportLayerASIO>(opts, nullptr)
    );
    auto tlPtr = serviceContext->getTransportLayer();
    uassertStatusOK(tlPtr->setup());
    uassertStatusOK(tlPtr->start());    

    // Initialize Qt application
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/robomongo/icons/robomongo_icon.png"));

    // --- EULA: it must be the very first screen -----------------------------
    //
    // With an encrypted catalog the accepted versions live inside the vault, so
    // that case is checked after unlocking (see below).
    bool const encrypted = Robomongo::SettingsPaths::hasVault();
    bool eulaAcceptedNow = false;

    if (!encrypted
        && !Robomongo::SettingsPaths::peekAcceptedEulaVersions().contains(PROJECT_VERSION)) {
        Robomongo::EulaDialog eulaDialog;
        if (QDialog::Rejected == eulaDialog.exec()) {
            rbm_ssh_cleanup();
            return 1;
        }
        eulaAcceptedNow = true;
    }

    // --- Data directory: ~/.robomongo, importing ~/.3T on first run ----------
    Robomongo::SettingsPaths::MigrationResult migration;
    if (!QDir(Robomongo::SettingsPaths::home()).exists()) {
        Robomongo::SettingsPaths::LegacyData const legacy =
            Robomongo::SettingsPaths::detectLegacy();

        bool importRequested = false;
        if (legacy.found) {
            QString const question = QObject::tr(
                "robomongo found data from a previous version:\n\n"
                "    %1\n\n"
                "%2 connections and %3 saved AI conversations.\n\n"
                "Import it into %4?\n"
                "The previous data is kept untouched.")
                .arg(legacy.directory)
                .arg(legacy.connectionsApprox)
                .arg(legacy.conversations)
                .arg(Robomongo::SettingsPaths::home());

            importRequested = QMessageBox::question(nullptr,
                QObject::tr("Import previous data"), question,
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes;
        }

        QString error;
        if (importRequested) {
            migration = Robomongo::SettingsPaths::importLegacy(legacy);
            if (!migration.error.isEmpty())
                QMessageBox::warning(nullptr, QStringLiteral(PROJECT_NAME_TITLE),
                    QObject::tr("The import failed: %1").arg(migration.error));
        } else {
            Robomongo::SettingsPaths::ensureHome(&error);
        }
    }

    // The credential obfuscation key lives next to the new catalog.
    Robomongo::RoboCrypt::setKeyFilePath(Robomongo::SettingsPaths::keyFile());

    // --- Master password: unlock before anything reads the settings ----------
    if (encrypted) {
        QByteArray key;
        QByteArray salt;
        QByteArray plaintext;

        if (!Robomongo::MasterPasswordDialog::unlockVault(nullptr, &key, &salt, &plaintext))
            return 0;   // the user cancelled: nothing is loaded or written

        Robomongo::VaultSession::instance().setUnlockedKey(key, salt);
        Robomongo::VaultSession::instance().setSettingsPlaintext(plaintext);
        Robomongo::vault::Vault::cleanse(key);
    }

    // On Unix/Linux Qt is configured to use the system locale settings by default.
    // This can cause a conflict when using POSIX functions, for instance, when
    // converting between data types such as floats and strings, since the notation
    // may differ between locales. To get around this problem, call the POSIX
    // function setlocale(LC_NUMERIC, "C") right after initializing QApplication or
    // QCoreApplication to reset the locale that is used for number formatting to "C"-locale.
    // (http://doc.qt.io/qt-5/qcoreapplication.html#locale-settings)
    setlocale(LC_NUMERIC, "C");

#ifdef Q_OS_MAC
    app.setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    // --- The catalog is in place (imported or existing): load the settings ---
    auto const& settings { Robomongo::AppRegistry::instance().settingsManager() };

    // Persist the acceptance (with a vault it is checked only now, after unlock).
    if (eulaAcceptedNow
        || (encrypted && !settings->acceptedEulaVersions().contains(PROJECT_VERSION))) {
        if (!eulaAcceptedNow) {
            Robomongo::EulaDialog eulaDialog;
            if (QDialog::Rejected == eulaDialog.exec()) {
                rbm_ssh_cleanup();
                return 1;
            }
        }
        settings->addAcceptedEulaVersion(PROJECT_VERSION);
        settings->save();
    }

    // Init GUI style
    Robomongo::AppStyleUtils::initStyle();

    // To be set true at normal program exit
    settings->setProgramExitedNormally(false);
    settings->save();

    // Application main window
    Robomongo::MainWindow mainWindow;
    mainWindow.show();

    // Always start maximized. Some window managers ignore showMaximized() when
    // it is called before the event loop starts, so request it once running.
    QTimer::singleShot(50, &mainWindow, [&mainWindow]() { mainWindow.showMaximized(); });

    // --- Recommend a master password (once) after importing / on first run ---
    if (!encrypted && !settings->masterPasswordPromptSkipped()) {
        QString details;
        if (migration.migrated) {
            details = QObject::tr("Imported %1 connections and %2 saved AI conversations.")
                .arg(migration.connectionsApprox)
                .arg(migration.conversations);
        }

        QByteArray key;
        QByteArray salt;
        int autoLock = 0;

        if (Robomongo::MasterPasswordDialog::promptCreate(&mainWindow,
                migration.migrated ? migration.sourceDirectory : QString(),
                details, &key, &salt, &autoLock)) {
            settings->setAutoLockMinutes(autoLock);

            QString error;
            if (!settings->enableMasterPassword(key, salt, &error)) {
                QMessageBox::warning(&mainWindow, QObject::tr("Master password"),
                    QObject::tr("The data could not be encrypted: %1").arg(error));
            } else {
                mainWindow.startAutoLockTimer();
            }
            Robomongo::vault::Vault::cleanse(key);
        } else {
            settings->setMasterPasswordPromptSkipped(true);
            settings->save();
        }
    }

    if (encrypted)
        mainWindow.startAutoLockTimer();

    // Only now, with the EULA/import/master-password steps done, let the user
    // pick a connection.
    mainWindow.openStartupConnections();

    for(auto const& msgAndSeverity : Robomongo::RoboCrypt::roboCryptLogs())
        Robomongo::LOG_MSG(msgAndSeverity.first, msgAndSeverity.second);

    int rc = app.exec();
    rbm_ssh_cleanup();
    return rc;
}
