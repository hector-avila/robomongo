#include "robomongo/core/mongodb/modern/ModernConnectionUri.h"

#include <cctype>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/CredentialSettings.h"
#include "robomongo/core/settings/ReplicaSetSettings.h"
#include "robomongo/core/settings/SslSettings.h"

namespace
{
    std::string urlEncode(const std::string &value)
    {
        std::ostringstream encoded;
        encoded << std::uppercase << std::hex;

        for (unsigned char ch : value) {
            if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
                encoded << ch;
                continue;
            }

            encoded << '%' << std::setw(2) << std::setfill('0') << static_cast<int>(ch);
        }

        return encoded.str();
    }
}

namespace Robomongo
{
    std::string modernDirectUri(const ConnectionSettings &settings)
    {
        std::ostringstream uri;
        uri << "mongodb://";

        const auto *credential = settings.hasEnabledPrimaryCredential()
            ? settings.primaryCredential() : nullptr;

        if (credential) {
            uri << urlEncode(credential->userName()) << ':'
                << urlEncode(credential->userPassword()) << '@';
        }

        // Host list: replica set members when known, otherwise the single host.
        bool wroteHost = false;
        if (settings.isReplicaSet() && settings.replicaSetSettings()) {
            for (auto const &member : settings.replicaSetSettings()->members()) {
                if (member.empty())
                    continue;

                if (wroteHost)
                    uri << ',';
                uri << member;
                wroteHost = true;
            }
        }

        if (!wroteHost)
            uri << settings.serverHost() << ':' << settings.serverPort();

        std::vector<std::string> options;

        if (credential)
            options.push_back("authSource=" + urlEncode(credential->databaseName()));

        // TLS/SSL. The modern driver needs these in the URI; the legacy client
        // configured SSL through its own options.
        SslSettings *const ssl = settings.sslSettings();
        if (ssl && ssl->sslEnabled()) {
            options.push_back("tls=true");

            if (!ssl->caFile().empty())
                options.push_back("tlsCAFile=" + urlEncode(ssl->caFile()));

            if (ssl->usePemFile() && !ssl->pemKeyFile().empty())
                options.push_back("tlsCertificateKeyFile=" + urlEncode(ssl->pemKeyFile()));

            if (!ssl->pemPassPhrase().empty())
                options.push_back("tlsCertificateKeyFilePassword=" + urlEncode(ssl->pemPassPhrase()));

            if (ssl->allowInvalidCertificates())
                options.push_back("tlsAllowInvalidCertificates=true");

            if (ssl->allowInvalidHostnames())
                options.push_back("tlsAllowInvalidHostnames=true");
        }

        if (settings.isReplicaSet() && settings.replicaSetSettings()) {
            ReplicaSetSettings *const replicaSet = settings.replicaSetSettings();
            std::string const setName = !replicaSet->setNameUserEntered().empty()
                ? replicaSet->setNameUserEntered() : replicaSet->cachedSetName();

            if (!setName.empty())
                options.push_back("replicaSet=" + urlEncode(setName));
        }

        if (!options.empty()) {
            uri << "/?";
            for (std::size_t i = 0; i < options.size(); ++i) {
                if (i)
                    uri << '&';
                uri << options[i];
            }
        }

        return uri.str();
    }
}
