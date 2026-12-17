#pragma once

#include <QByteArray>
#include <QString>

namespace Robomongo
{
    /**
     * @brief Process wide session for the encrypted catalog.
     *
     * The master key is kept in memory only while the application runs. The
     * plaintext of the catalog is handed to SettingsManager at unlock time and
     * never written to disk unencrypted once a master password is configured.
     *
     * Note: the visual lock does NOT clear this key, because active connections
     * and open queries must keep working (see docs/ENCRYPTION.md).
     */
    class VaultSession
    {
    public:
        static VaultSession &instance();

        /** True when a master password is configured and the vault is unlocked. */
        bool isUnlocked() const { return _key.size() == 32; }

        /** Master key (32 bytes). Empty when locked. */
        QByteArray key() const { return _key; }

        /** Subkey for the AI conversations, derived once per unlock. */
        QByteArray conversationKey();

        /** Subkey for the shell startup script (rc.js). */
        QByteArray shellScriptKey();

        void setUnlockedKey(const QByteArray &key, const QByteArray &salt = QByteArray());

        /** scrypt salt that must be stored in the vault header when saving. */
        QByteArray salt() const { return _salt; }

        /** Plaintext catalog obtained when unlocking; consumed by SettingsManager. */
        void setSettingsPlaintext(const QByteArray &json);
        QByteArray settingsPlaintext() const { return _settingsPlaintext; }

        /** Master key used to seal settings again (kept by SettingsManager). */
        void forget();

    private:
        VaultSession() = default;

        QByteArray _key;
        QByteArray _salt;
        QByteArray _conversationKey;
        QByteArray _shellScriptKey;
        QByteArray _settingsPlaintext;
    };
}
