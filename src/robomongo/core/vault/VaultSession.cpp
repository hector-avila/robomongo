#include "robomongo/core/vault/VaultSession.h"

#include "robomongo/core/vault/Vault.h"

namespace Robomongo
{
    namespace
    {
        const QByteArray ConversationsInfo = QByteArrayLiteral("robomongo/conversations/v1");
    }

    VaultSession &VaultSession::instance()
    {
        static VaultSession session;
        return session;
    }

    void VaultSession::setUnlockedKey(const QByteArray &key, const QByteArray &salt)
    {
        vault::Vault::cleanse(_key);
        _conversationKey.clear();

        if (key.size() == vault::Vault::KeyLength) {
            _key = key;
            _salt = salt;
        }
    }

    QByteArray VaultSession::conversationKey()
    {
        if (!isUnlocked())
            return QByteArray();

        if (_conversationKey.isEmpty())
            _conversationKey = vault::Vault::hkdfSha256(_key, ConversationsInfo);

        return _conversationKey;
    }

    void VaultSession::setSettingsPlaintext(const QByteArray &json)
    {
        _settingsPlaintext = json;
    }

    void VaultSession::forget()
    {
        vault::Vault::cleanse(_key);
        vault::Vault::cleanse(_conversationKey);
        _salt.clear();
        _settingsPlaintext.clear();
    }
}
