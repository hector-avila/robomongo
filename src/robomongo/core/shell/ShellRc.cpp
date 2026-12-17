#include "robomongo/core/shell/ShellRc.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>

#include "robomongo/core/settings/SettingsPaths.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"

namespace Robomongo
{
    namespace
    {
        bool writeFile(const QString &path, const QByteArray &data, QString *error)
        {
            QDir().mkpath(QFileInfo(path).absolutePath());

            QFile file(path);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                if (error)
                    *error = QObject::tr("Could not write %1").arg(path);
                return false;
            }

            file.write(data);
            file.close();
            return true;
        }

        QByteArray readFile(const QString &path, QString *error)
        {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                if (error)
                    *error = QObject::tr("Could not read %1").arg(path);
                return QByteArray();
            }

            return file.readAll();
        }
    }

    QString ShellRc::fileName()
    {
        return QStringLiteral("rc.js");
    }

    QString ShellRc::plainPath()
    {
        return SettingsPaths::home() + QLatin1Char('/') + fileName();
    }

    QString ShellRc::encryptedPath()
    {
        return plainPath() + QStringLiteral(".enc");
    }

    QString ShellRc::legacyPath()
    {
        return QDir::homePath() + QStringLiteral("/.robomongorc.js");
    }

    QString ShellRc::mongorcPath()
    {
        return QDir::homePath() + QStringLiteral("/.mongorc.js");
    }

    namespace
    {
        bool hasCode(const QByteArray &content)
        {
            for (auto const &line : content.split('\n')) {
                QByteArray const trimmed = line.trimmed();
                if (trimmed.isEmpty() || trimmed.startsWith("//") || trimmed.startsWith("#!"))
                    continue;
                return true;
            }
            return false;
        }

        QByteArray stripShebangAndBom(const QByteArray &content)
        {
            QByteArray cleaned = content;
            if (cleaned.startsWith("\xEF\xBB\xBF"))
                cleaned.remove(0, 3);
            if (cleaned.startsWith("#!")) {
                int const newline = cleaned.indexOf('\n');
                cleaned = newline < 0 ? QByteArray() : cleaned.mid(newline + 1);
            }
            return cleaned;
        }
    }

    QList<ShellRc::LegacyFile> ShellRc::legacyFiles()
    {
        QList<LegacyFile> found;

        for (auto const &path : { mongorcPath(), legacyPath() }) {
            QFileInfo const info(path);
            if (!info.isFile())
                continue;

            LegacyFile file;
            file.path = path;
            file.name = info.fileName();
            file.bytes = static_cast<int>(info.size());

            QFile handle(path);
            if (handle.open(QIODevice::ReadOnly)) {
                QByteArray const content = handle.readAll();
                file.lines = content.count('\n') + (content.endsWith('\n') ? 0 : 1);
                file.empty = !hasCode(content);
            }

            found.append(file);
        }

        return found;
    }

    QByteArray ShellRc::combineForImport(const QStringList &paths, const QByteArray &current)
    {
        QByteArray result = current;
        QList<QByteArray> seen;

        if (!current.trimmed().isEmpty())
            seen.append(current.trimmed());

        for (auto const &path : paths) {
            QFileInfo const info(path);
            if (!info.isFile())
                continue;

            QFile handle(path);
            if (!handle.open(QIODevice::ReadOnly))
                continue;

            QByteArray const raw = stripShebangAndBom(handle.readAll());
            QByteArray const body = raw.trimmed();
            if (body.isEmpty() || !hasCode(raw))
                continue;   // empty or comments only

            // Already present (a previous import, or the file is a copy of this
            // one) -> do not append it twice.
            if (result.contains(body) || seen.contains(body))
                continue;
            seen.append(body);

            if (!result.isEmpty()) {
                if (!result.endsWith('\n'))
                    result += '\n';
                result += '\n';
            }

            result += "// ===== Imported from " + info.absoluteFilePath().toUtf8()
                + " (" + QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + ") =====\n";
            result += body + '\n';
        }

        return result;
    }

    void ShellRc::hardenExisting()
    {
        for (auto const &path : { plainPath(), encryptedPath() }) {
            if (QFileInfo(path).isFile())
                SettingsPaths::hardenFile(path);
        }
    }

    bool ShellRc::isEncrypted()
    {
        return QFileInfo(encryptedPath()).isFile();
    }

    bool ShellRc::exists()
    {
        return isEncrypted() || QFileInfo(plainPath()).isFile();
    }

    QByteArray ShellRc::read(QString *error)
    {
        if (isEncrypted()) {
            if (!VaultSession::instance().isUnlocked()) {
                if (error)
                    *error = QObject::tr("The shell startup script is encrypted: unlock "
                                         "robomongo to load it.");
                return QByteArray();
            }

            QByteArray const envelope = readFile(encryptedPath(), error);
            if (envelope.isEmpty())
                return QByteArray();

            QByteArray plaintext;
            QString cryptoError;
            if (!vault::Vault::openWithKey(envelope, VaultSession::instance().shellScriptKey(),
                                           &plaintext, nullptr, &cryptoError)) {
                if (error)
                    *error = QObject::tr("The shell startup script could not be decrypted "
                                         "(it may have been modified): %1").arg(cryptoError);
                return QByteArray();
            }

            return plaintext;
        }

        if (QFileInfo(plainPath()).isFile())
            return readFile(plainPath(), error);

        // The legacy files are never executed: they are only sources for an
        // explicit import (see legacyFiles()/combineForImport()).
        return QByteArray();
    }

    bool ShellRc::write(const QByteArray &content, QString *error)
    {
        if (content.trimmed().isEmpty())
            return remove(error);

        if (VaultSession::instance().isUnlocked()) {
            QString cryptoError;
            QByteArray const envelope = vault::Vault::seal(
                VaultSession::instance().shellScriptKey(), QByteArray(),
                content, vault::Vault::ShellScriptFormat, &cryptoError);

            if (envelope.isEmpty()) {
                if (error)
                    *error = QObject::tr("Could not encrypt the shell startup script: %1")
                        .arg(cryptoError);
                return false;
            }

            if (!writeFile(encryptedPath(), envelope, error))
                return false;

            SettingsPaths::hardenFile(encryptedPath());

            // The plain text copy must not remain.
            QFile::remove(plainPath());
            return true;
        }

        if (!writeFile(plainPath(), content, error))
            return false;

        SettingsPaths::hardenFile(plainPath());

        QFile::remove(encryptedPath());
        return true;
    }

    bool ShellRc::remove(QString *error)
    {
        QFile plain(plainPath());
        if (plain.exists() && !plain.remove()) {
            if (error)
                *error = QObject::tr("Could not remove %1").arg(plainPath());
            return false;
        }

        QFile encrypted(encryptedPath());
        if (encrypted.exists() && !encrypted.remove()) {
            if (error)
                *error = QObject::tr("Could not remove %1").arg(encryptedPath());
            return false;
        }

        return true;
    }

    void ShellRc::syncWithVault()
    {
        if (VaultSession::instance().isUnlocked()) {
            // Master password set: encrypt a plain script if it exists.
            if (QFileInfo(plainPath()).isFile()) {
                QByteArray const content = readFile(plainPath(), nullptr);
                if (!content.isEmpty())
                    write(content, nullptr);
            }
            return;
        }

        // No master password: keep the script readable.
        if (isEncrypted())
            return;   // cannot decrypt without the master password; leave as is
    }
}
