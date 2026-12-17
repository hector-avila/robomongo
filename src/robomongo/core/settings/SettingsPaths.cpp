#include "robomongo/core/settings/SettingsPaths.h"

#include <QDir>
#include <QJsonArray>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace Robomongo
{
    namespace
    {
        const QString HomeDirName = QStringLiteral(".robomongo");
        const QString VaultFileName = QStringLiteral("robo3t.vault");
        const QString JsonFileName = QStringLiteral("robo3t.json");
        const QString KeyFileName = QStringLiteral("robo3t.key");

        /**
         * @brief Sort key for legacy version directories ("2.0.0" > "1.4.4").
         */
        QList<int> versionParts(const QString &name)
        {
            QList<int> parts;
            for (auto const &piece : name.split(QLatin1Char('.')))
                parts.append(piece.toInt());
            return parts;
        }

        bool versionGreaterThan(const QString &left, const QString &right)
        {
            QList<int> a = versionParts(left);
            QList<int> b = versionParts(right);
            while (a.size() < b.size()) a.append(0);
            while (b.size() < a.size()) b.append(0);
            return a > b;
        }

        /**
         * @brief Finds the newest usable legacy catalog, read only.
         */
        QString findLegacyCatalog(QString *versionOut)
        {
            QDir const root(SettingsPaths::legacyRoot());
            if (!root.exists())
                return QString();

            QStringList dirNames;
            for (auto const &entry : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (QFileInfo(root.filePath(entry) + QLatin1Char('/') + JsonFileName).isFile())
                    dirNames << entry;
            }

            std::sort(dirNames.begin(), dirNames.end(), versionGreaterThan);

            for (auto const &name : dirNames) {
                QString const file = root.filePath(name + QLatin1Char('/') + JsonFileName);

                // Only accept a well formed catalog so a corrupt directory does
                // not shadow a good one.
                QFile handle(file);
                if (!handle.open(QIODevice::ReadOnly))
                    continue;

                QJsonParseError parseError;
                QJsonDocument const document = QJsonDocument::fromJson(handle.readAll(), &parseError);
                if (parseError.error != QJsonParseError::NoError || !document.isObject())
                    continue;

                if (versionOut)
                    *versionOut = name;
                return file;
            }

            return QString();
        }

        bool copyFile(const QString &from, const QString &to, QString *error)
        {
            QFile source(from);
            if (!source.open(QIODevice::ReadOnly)) {
                if (error)
                    *error = QStringLiteral("Could not read %1").arg(from);
                return false;
            }

            QFile target(to);
            if (!target.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                if (error)
                    *error = QStringLiteral("Could not write %1").arg(to);
                return false;
            }

            target.write(source.readAll());
            target.close();
            return true;
        }

        int countFiles(const QString &directory, const QStringList &filters)
        {
            QDirIterator it(directory, filters, QDir::Files);
            int count = 0;
            while (it.hasNext()) {
                it.next();
                ++count;
            }
            return count;
        }
    }

    QString SettingsPaths::home()
    {
        return QDir::homePath() + QLatin1Char('/') + HomeDirName;
    }

    QString SettingsPaths::vaultFile()
    {
        return home() + QLatin1Char('/') + VaultFileName;
    }

    QString SettingsPaths::jsonFile()
    {
        return home() + QLatin1Char('/') + JsonFileName;
    }

    QString SettingsPaths::keyFile()
    {
        return home() + QLatin1Char('/') + KeyFileName;
    }

    QString SettingsPaths::conversationsDir()
    {
        return home() + QStringLiteral("/conversations");
    }

    QString SettingsPaths::cacheDir()
    {
        return home() + QStringLiteral("/cache");
    }

    QString SettingsPaths::legacyRoot()
    {
        return QDir::homePath() + QStringLiteral("/.3T/robo-3t");
    }

    QString SettingsPaths::legacyKeyFile()
    {
        return legacyRoot() + QLatin1Char('/') + KeyFileName;
    }

    bool SettingsPaths::hasVault()
    {
        return QFileInfo(vaultFile()).isFile() && QFileInfo(vaultFile()).size() > 0;
    }

    void SettingsPaths::hardenFile(const QString &path)
    {
#ifndef Q_OS_WIN
        // Owner read/write only: the vault, the key and the shell script are
        // sensitive. Windows relies on the user profile ACLs instead.
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
#else
        Q_UNUSED(path);
#endif
    }

    bool SettingsPaths::ensureHome(QString *error)
    {
        bool ok = QDir().mkpath(home());

#ifndef Q_OS_WIN
        // 0700: nobody else can list or read the data directory.
        QFile::setPermissions(home(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
#endif

        ok = QDir().mkpath(conversationsDir()) && ok;
        ok = QDir().mkpath(cacheDir()) && ok;

        if (!ok && error)
            *error = QStringLiteral("Could not create %1").arg(home());

        // Tighten the permissions of already existing sensitive files.
        for (auto const &path : { vaultFile(), jsonFile(), keyFile() }) {
            if (QFileInfo(path).isFile())
                hardenFile(path);
        }

        return ok;
    }

    QStringList SettingsPaths::peekAcceptedEulaVersions()
    {
        // The vault is encrypted: only the unlock step can read its content.
        if (hasVault())
            return QStringList();

        QString catalogPath = jsonFile();
        if (!QFileInfo(catalogPath).isFile()) {
            // First run: what the app is going to import decides.
            QString version;
            catalogPath = findLegacyCatalog(&version);
        }

        if (catalogPath.isEmpty() || !QFileInfo(catalogPath).isFile())
            return QStringList();

        QFile handle(catalogPath);
        if (!handle.open(QIODevice::ReadOnly))
            return QStringList();

        QJsonParseError parseError;
        QJsonDocument const document = QJsonDocument::fromJson(handle.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject())
            return QStringList();

        QStringList accepted;
        for (auto const &value : document.object()
                 .value(QStringLiteral("acceptedEulaVersions")).toArray()) {
            if (value.isString())
                accepted.append(value.toString());
        }
        return accepted;
    }

    SettingsPaths::LegacyData SettingsPaths::detectLegacy()
    {
        LegacyData legacy;

        QString version;
        QString const catalog = findLegacyCatalog(&version);
        if (catalog.isEmpty())
            return legacy;

        legacy.found = true;
        legacy.version = version;
        legacy.directory = legacyRoot() + QLatin1Char('/') + version;
        legacy.hasKeyFile = QFileInfo(legacyKeyFile()).isFile();

        // Counts are only used for the informational prompt.
        QFile handle(catalog);
        if (handle.open(QIODevice::ReadOnly)) {
            QJsonDocument const document = QJsonDocument::fromJson(handle.readAll());
            legacy.connectionsApprox = document.object().value(QStringLiteral("connections"))
                .toArray().size();
        }

        QString const conversations = legacy.directory + QStringLiteral("/conversations");
        if (QDir(conversations).exists())
            legacy.conversations = countFiles(conversations, QStringList() << QStringLiteral("*.json"));

        return legacy;
    }

    SettingsPaths::MigrationResult SettingsPaths::importLegacy(const LegacyData &legacy)
    {
        MigrationResult result;

        if (!legacy.found) {
            result.error = QStringLiteral("No legacy data to import.");
            return result;
        }

        if (!ensureHome(&result.error))
            return result;

        QString const legacyCatalog = legacy.directory + QLatin1Char('/') + JsonFileName;

        QString error;
        if (!copyFile(legacyCatalog, jsonFile(), &error)) {
            result.error = error;
            return result;
        }

        result.migrated = true;
        result.sourceDirectory = legacy.directory;

        // The AI conversations live next to the catalog.
        QString const legacyConversations = legacy.directory + QStringLiteral("/conversations");
        if (QDir(legacyConversations).exists()) {
            QDirIterator it(legacyConversations, QStringList() << QStringLiteral("*.json"), QDir::Files);
            while (it.hasNext()) {
                QString const source = it.next();
                copyFile(source, conversationsDir() + QLatin1Char('/') + QFileInfo(source).fileName(),
                         &error);
            }
            result.conversations = countFiles(conversationsDir(),
                                              QStringList() << QStringLiteral("*.json"));
        }

        // Cache is disposable, but copying it keeps the autocompletion warm.
        QString const legacyCache = legacy.directory + QStringLiteral("/cache");
        if (QDir(legacyCache).exists()) {
            QDirIterator it(legacyCache, QDir::Files);
            while (it.hasNext()) {
                QString const source = it.next();
                copyFile(source, cacheDir() + QLatin1Char('/') + QFileInfo(source).fileName(), &error);
            }
        }

        // The credential key file is copied (never moved) so passwords stored by
        // the previous version keep decrypting.
        if (legacy.hasKeyFile && !QFileInfo(keyFile()).isFile()) {
            if (copyFile(legacyKeyFile(), keyFile(), &error))
                result.legacyKeyCopied = true;
        }

        result.connectionsApprox = legacy.connectionsApprox;
        return result;
    }
}
