#include "robomongo/core/vault/Vault.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QJsonParseError>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

#include <cstring>

namespace Robomongo
{
    namespace vault
    {
        const QString Vault::SettingsFormat = QStringLiteral("robomongo-vault");
        const QString Vault::ConversationsFormat = QStringLiteral("robomongo-conversation");
        const QString Vault::BackupFormat = QStringLiteral("robomongo-backup");
        const QString Vault::ShellScriptFormat = QStringLiteral("robomongo-shellscript");
        const QString Vault::EnvelopeFormat = QStringLiteral("robomongo-crypto-envelope");

        namespace
        {
            QByteArray toBase64(const QByteArray &data)
            {
                return data.toBase64();
            }

            QByteArray fromBase64(const QJsonValue &value)
            {
                return QByteArray::fromBase64(value.toString().toLatin1());
            }

            QString opensslError()
            {
                // errno style message is enough for the UI; details go to stderr.
                return QStringLiteral("OpenSSL operation failed");
            }
        }

        QByteArray Vault::randomBytes(int count)
        {
            if (count <= 0)
                return QByteArray();

            QByteArray buffer(count, 0);
            if (RAND_bytes(reinterpret_cast<unsigned char *>(buffer.data()), count) != 1)
                return QByteArray();

            return buffer;
        }

        QByteArray Vault::deriveKey(const QString &password,
                                    const QByteArray &salt,
                                    int n, int r, int p,
                                    QString *error)
        {
            if (password.isEmpty()) {
                if (error)
                    *error = QObject::tr("The password is empty.");
                return QByteArray();
            }

            if (salt.size() < SaltLength) {
                if (error)
                    *error = QObject::tr("Invalid salt in the vault header.");
                return QByteArray();
            }

            QByteArray const utf8 = password.toUtf8();
            QByteArray key(KeyLength, 0);

            // scrypt needs 128*N*r bytes; give it headroom.
            std::uint64_t const maxmem = (std::uint64_t(128) * n * r * 2) + (1024 * 1024);

            int const rc = EVP_PBE_scrypt(utf8.constData(), static_cast<size_t>(utf8.size()),
                reinterpret_cast<const unsigned char *>(salt.constData()),
                static_cast<size_t>(salt.size()),
                static_cast<std::uint64_t>(n), static_cast<std::uint64_t>(r),
                static_cast<std::uint64_t>(p), maxmem,
                reinterpret_cast<unsigned char *>(key.data()),
                static_cast<size_t>(KeyLength));

            if (rc != 1) {
                if (error)
                    *error = opensslError();
                cleanse(key);
                return QByteArray();
            }

            return key;
        }

        QByteArray Vault::hkdfSha256(const QByteArray &inputKey,
                                     const QByteArray &info,
                                     int length,
                                     const QByteArray &salt)
        {
            if (inputKey.isEmpty() || length <= 0)
                return QByteArray();

            QByteArray const actualSalt = salt.isEmpty()
                ? QByteArray(KeyLength, 0) : salt;

            // HKDF-Extract: PRK = HMAC-SHA256(salt, IKM)
            unsigned char prk[EVP_MAX_MD_SIZE];
            unsigned int prkLength = 0;
            if (!HMAC(EVP_sha256(),
                      actualSalt.constData(), actualSalt.size(),
                      reinterpret_cast<const unsigned char *>(inputKey.constData()),
                      static_cast<size_t>(inputKey.size()),
                      prk, &prkLength)) {
                return QByteArray();
            }

            // HKDF-Expand
            QByteArray output;
            QByteArray previous;
            unsigned char counter = 1;
            while (output.size() < length) {
                QByteArray data = previous;
                data += info;
                data.append(static_cast<char>(counter));

                unsigned char block[EVP_MAX_MD_SIZE];
                unsigned int blockLength = 0;
                if (!HMAC(EVP_sha256(), prk, prkLength,
                          reinterpret_cast<const unsigned char *>(data.constData()),
                          static_cast<size_t>(data.size()),
                          block, &blockLength)) {
                    OPENSSL_cleanse(prk, sizeof(prk));
                    cleanse(output);
                    return QByteArray();
                }

                previous = QByteArray(reinterpret_cast<const char *>(block), static_cast<int>(blockLength));
                output += previous;
                ++counter;
            }

            OPENSSL_cleanse(prk, sizeof(prk));
            return output.left(length);
        }

        QByteArray Vault::seal(const QByteArray &key,
                               const QByteArray &salt,
                               const QByteArray &plaintext,
                               const QString &format,
                               QString *error)
        {
            if (key.size() != KeyLength) {
                if (error)
                    *error = QObject::tr("Invalid encryption key.");
                return QByteArray();
            }

            QByteArray const nonce = randomBytes(NonceLength);
            if (nonce.size() != NonceLength) {
                if (error)
                    *error = QObject::tr("Could not generate a random nonce.");
                return QByteArray();
            }

            QByteArray const compressed = qCompress(plaintext, 6);

            EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
            if (!context) {
                if (error)
                    *error = opensslError();
                return QByteArray();
            }

            QByteArray ciphertext(compressed.size() + EVP_MAX_BLOCK_LENGTH, 0);
            int written = 0;
            int finalWritten = 0;
            bool ok = true;

            ok = ok && EVP_EncryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1;
            ok = ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, NonceLength, nullptr) == 1;
            ok = ok && EVP_EncryptInit_ex(context, nullptr, nullptr,
                    reinterpret_cast<const unsigned char *>(key.constData()),
                    reinterpret_cast<const unsigned char *>(nonce.constData())) == 1;
            ok = ok && EVP_EncryptUpdate(context,
                    reinterpret_cast<unsigned char *>(ciphertext.data()), &written,
                    reinterpret_cast<const unsigned char *>(compressed.constData()),
                    compressed.size()) == 1;
            ok = ok && EVP_EncryptFinal_ex(context,
                    reinterpret_cast<unsigned char *>(ciphertext.data()) + written, &finalWritten) == 1;

            unsigned char tag[TagLength];
            ok = ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_GET_TAG, TagLength, tag) == 1;

            EVP_CIPHER_CTX_free(context);

            if (!ok) {
                if (error)
                    *error = opensslError();
                return QByteArray();
            }

            ciphertext.resize(written + finalWritten);

            QJsonObject kdf;
            kdf.insert(QStringLiteral("name"), QStringLiteral("scrypt"));
            kdf.insert(QStringLiteral("n"), DefaultN);
            kdf.insert(QStringLiteral("r"), DefaultR);
            kdf.insert(QStringLiteral("p"), DefaultP);
            kdf.insert(QStringLiteral("salt"), QString::fromLatin1(toBase64(salt)));

            QJsonObject cipher;
            cipher.insert(QStringLiteral("name"), QStringLiteral("aes-256-gcm"));
            cipher.insert(QStringLiteral("nonce"), QString::fromLatin1(toBase64(nonce)));
            cipher.insert(QStringLiteral("tag"), QString::fromLatin1(
                toBase64(QByteArray(reinterpret_cast<const char *>(tag), TagLength))));

            QJsonObject root;
            root.insert(QStringLiteral("envelope"), EnvelopeFormat);
            root.insert(QStringLiteral("version"), EnvelopeVersion);
            root.insert(QStringLiteral("format"), format);
            root.insert(QStringLiteral("kdf"), kdf);
            root.insert(QStringLiteral("cipher"), cipher);
            root.insert(QStringLiteral("payload"), QString::fromLatin1(toBase64(ciphertext)));

            return QJsonDocument(root).toJson(QJsonDocument::Compact);
        }

        QByteArray Vault::sealWithPassword(const QString &password,
                                           const QByteArray &plaintext,
                                           const QString &format,
                                           QString *error)
        {
            QByteArray const salt = randomBytes(SaltLength);
            if (salt.size() != SaltLength) {
                if (error)
                    *error = QObject::tr("Could not generate a random salt.");
                return QByteArray();
            }

            QByteArray key = deriveKey(password, salt, DefaultN, DefaultR, DefaultP, error);
            if (key.isEmpty())
                return QByteArray();

            QByteArray const envelope = seal(key, salt, plaintext, format, error);
            cleanse(key);
            return envelope;
        }

        bool Vault::openWithKey(const QByteArray &envelope,
                                const QByteArray &key,
                                QByteArray *plaintext,
                                QString *format,
                                QString *error)
        {
            if (key.size() != KeyLength) {
                if (error)
                    *error = QObject::tr("Invalid encryption key.");
                return false;
            }

            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(envelope, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                if (error)
                    *error = QObject::tr("The file is not a valid vault.");
                return false;
            }

            QJsonObject const root = document.object();
            if (root.value(QStringLiteral("envelope")).toString() != EnvelopeFormat) {
                if (error)
                    *error = QObject::tr("Unknown file format.");
                return false;
            }

            QJsonObject const cipher = root.value(QStringLiteral("cipher")).toObject();
            QByteArray const nonce = fromBase64(cipher.value(QStringLiteral("nonce")));
            QByteArray const tag = fromBase64(cipher.value(QStringLiteral("tag")));
            QByteArray const ciphertext = fromBase64(root.value(QStringLiteral("payload")));

            if (nonce.size() != NonceLength || tag.size() != TagLength || ciphertext.isEmpty()) {
                if (error)
                    *error = QObject::tr("The vault header is incomplete.");
                return false;
            }

            EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
            if (!context) {
                if (error)
                    *error = opensslError();
                return false;
            }

            QByteArray compressed(ciphertext.size() + EVP_MAX_BLOCK_LENGTH, 0);
            int written = 0;
            int finalWritten = 0;
            bool ok = true;

            ok = ok && EVP_DecryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1;
            ok = ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, NonceLength, nullptr) == 1;
            ok = ok && EVP_DecryptInit_ex(context, nullptr, nullptr,
                    reinterpret_cast<const unsigned char *>(key.constData()),
                    reinterpret_cast<const unsigned char *>(nonce.constData())) == 1;
            ok = ok && EVP_DecryptUpdate(context,
                    reinterpret_cast<unsigned char *>(compressed.data()), &written,
                    reinterpret_cast<const unsigned char *>(ciphertext.constData()),
                    ciphertext.size()) == 1;
            ok = ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_TAG, TagLength,
                    const_cast<char *>(tag.constData())) == 1;

            int const finalResult = ok ? EVP_DecryptFinal_ex(context,
                    reinterpret_cast<unsigned char *>(compressed.data()) + written, &finalWritten) : 0;

            EVP_CIPHER_CTX_free(context);

            if (!ok || finalResult != 1) {
                if (error)
                    *error = QObject::tr("Wrong password or the file was modified.");
                return false;
            }

            compressed.resize(written + finalWritten);
            QByteArray const decompressed = qUncompress(compressed);
            if (decompressed.isEmpty()) {
                if (error)
                    *error = QObject::tr("The vault payload is corrupted.");
                return false;
            }

            if (plaintext)
                *plaintext = decompressed;

            if (format)
                *format = root.value(QStringLiteral("format")).toString();

            return true;
        }

        bool Vault::open(const QByteArray &envelope,
                         const QString &password,
                         QByteArray *plaintext,
                         QString *format,
                         QString *error)
        {
            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(envelope, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                if (error)
                    *error = QObject::tr("The file is not a valid vault.");
                return false;
            }

            QJsonObject const kdf = document.object().value(QStringLiteral("kdf")).toObject();
            QByteArray const salt = fromBase64(kdf.value(QStringLiteral("salt")));
            int const n = kdf.value(QStringLiteral("n")).toInt(DefaultN);
            int const r = kdf.value(QStringLiteral("r")).toInt(DefaultR);
            int const p = kdf.value(QStringLiteral("p")).toInt(DefaultP);

            if (salt.isEmpty() || n <= 0 || r <= 0 || p <= 0) {
                if (error)
                    *error = QObject::tr("The vault header is invalid.");
                return false;
            }

            QByteArray key = deriveKey(password, salt, n, r, p, error);
            if (key.isEmpty())
                return false;

            bool const result = openWithKey(envelope, key, plaintext, format, error);
            cleanse(key);
            return result;
        }

        QByteArray Vault::kdfSalt(const QByteArray &envelope)
        {
            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(envelope, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject())
                return QByteArray();

            return fromBase64(document.object()
                .value(QStringLiteral("kdf")).toObject()
                .value(QStringLiteral("salt")));
        }

        QString Vault::envelopeFormat(const QByteArray &envelope)
        {
            QJsonParseError parseError;
            QJsonDocument const document = QJsonDocument::fromJson(envelope, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject())
                return QString();

            return document.object().value(QStringLiteral("format")).toString();
        }

        void Vault::cleanse(QByteArray &data)
        {
            if (data.isEmpty())
                return;

            OPENSSL_cleanse(data.data(), static_cast<size_t>(data.size()));
            data.clear();
        }
    }
}
