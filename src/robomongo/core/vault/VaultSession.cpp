#include "robomongo/core/vault/VaultSession.h"

#include "robomongo/core/vault/Vault.h"

namespace Robomongo
{
    namespace
    {
        const QByteArray ConversationsInfo = QByteArrayLiteral("robomongo/conversations/v1");
        const QByteArray ShellScriptInfo = QByteArrayLiteral("robomongo/shellrc/v1");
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
        _shellScriptKey.clear();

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

    QByteArray VaultSession::shellScriptKey()
    {
        if (!isUnlocked())
            return QByteArray();

        if (_shellScriptKey.isEmpty())
            _shellScriptKey = vault::Vault::hkdfSha256(_key, ShellScriptInfo);

        return _shellScriptKey;
    }

    void VaultSession::setSettingsPlaintext(const QByteArray &json)
    {
        _settingsPlaintext = json;
    }

    void VaultSession::forget()
    {
        vault::Vault::cleanse(_key);
        vault::Vault::cleanse(_conversationKey);
        vault::Vault::cleanse(_shellScriptKey);
        _salt.clear();
        _settingsPlaintext.clear();
    }
}
