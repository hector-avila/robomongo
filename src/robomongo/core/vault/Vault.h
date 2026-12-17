#pragma once

#include <QByteArray>
#include <QString>

namespace Robomongo
{
    namespace vault
    {
        /**
         * @brief Password based encryption used for the settings vault, the saved
         *        AI conversations and the connection backups.
         *
         * Design (see docs/ENCRYPTION.md):
         *   * key derivation : scrypt (EVP_PBE_scrypt) with a random 16 byte salt
         *   * cipher         : AES-256-GCM with a random 12 byte nonce
         *   * payload        : zlib compressed before encryption
         *   * envelope       : JSON with a plaintext header (KDF parameters, salt,
         *                      nonce, tag) plus the base64 ciphertext
         *
         * The envelope never contains the password nor the derived key.
         */
        class Vault
        {
        public:
            // Envelope identifiers written in the file header.
            static const QString SettingsFormat;
            static const QString ConversationsFormat;
            static const QString BackupFormat;
            static const QString ShellScriptFormat;

            static const QString EnvelopeFormat;
            static constexpr int EnvelopeVersion = 1;

            static constexpr int KeyLength = 32;    // AES-256
            static constexpr int SaltLength = 16;
            static constexpr int NonceLength = 12;
            static constexpr int TagLength = 16;

            // scrypt work factors (128*N*r bytes of memory, ~34 MB).
            static constexpr int DefaultN = 32768;
            static constexpr int DefaultR = 8;
            static constexpr int DefaultP = 1;

            static QByteArray randomBytes(int count);

            /**
             * @brief Derives a 32 byte key from a password with scrypt.
             * @return empty array on failure (see 'error').
             */
            static QByteArray deriveKey(const QString &password,
                                        const QByteArray &salt,
                                        int n = DefaultN,
                                        int r = DefaultR,
                                        int p = DefaultP,
                                        QString *error = nullptr);

            /**
             * @brief Encrypts 'plaintext' with 'key' and returns the envelope JSON.
             * @param salt   KDF salt to store in the header (may be empty for keys
             *               that were not derived with scrypt, e.g. HKDF subkeys).
             * @param format value for the "format" header field.
             */
            static QByteArray seal(const QByteArray &key,
                                   const QByteArray &salt,
                                   const QByteArray &plaintext,
                                   const QString &format,
                                   QString *error = nullptr);

            /**
             * @brief Decrypts an envelope with a password.
             * @return true on success (GCM tag verified).
             */
            static bool open(const QByteArray &envelope,
                             const QString &password,
                             QByteArray *plaintext,
                             QString *format = nullptr,
                             QString *error = nullptr);

            /**
             * @brief Decrypts an envelope with an already derived key.
             */
            static bool openWithKey(const QByteArray &envelope,
                                    const QByteArray &key,
                                    QByteArray *plaintext,
                                    QString *format = nullptr,
                                    QString *error = nullptr);

            /**
             * @brief KDF salt stored in an envelope header (empty if absent).
             */
            static QByteArray kdfSalt(const QByteArray &envelope);

            /**
             * @brief Reads the "format" field of an envelope (empty if invalid).
             */
            static QString envelopeFormat(const QByteArray &envelope);

            /**
             * @brief HKDF-SHA256. Used to derive independent subkeys (one for the
             *        conversations) from the master key, so a leak of one subkey
             *        does not expose the others.
             */
            static QByteArray hkdfSha256(const QByteArray &inputKey,
                                         const QByteArray &info,
                                         int length = KeyLength,
                                         const QByteArray &salt = QByteArray());

            /**
             * @brief Overwrites the buffer with zeros and frees it.
             */
            static void cleanse(QByteArray &data);

            /**
             * @brief Convenience: scrypt + seal.
             */
            static QByteArray sealWithPassword(const QString &password,
                                               const QByteArray &plaintext,
                                               const QString &format,
                                               QString *error = nullptr);
        };
    }
}
